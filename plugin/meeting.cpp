#include "meeting.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <mutex>

#include "luzlink/nat.h"
#include "natives.h"

namespace luzlink {

namespace {

std::atomic<bool> g_stopWorkers{false};

const char* const kDefaultStun = "stun.cloudflare.com:3478,stun.l.google.com:19302";
// S1.11: the public BitTorrent DHT's well-known entry points (BEP 5). Only a lookup starts there.
const char* const kDefaultDht = "router.bittorrent.com:6881,dht.transmissionbt.com:6881,router.utorrent.com:6881,"
                                "dht.libtorrent.org:25401";

std::string narrowAscii(const wchar_t* w) {
    std::string s;
    for (; *w; w++) s += *w < 128 ? static_cast<char>(*w) : '?';
    return s;
}

std::string iniText(const std::wstring& ini, const wchar_t* key) {
    wchar_t b[256] = {};
    GetPrivateProfileStringW(L"net", key, L"", b, 256, ini.c_str());
    return narrowAscii(b);
}

void iniBool(const std::wstring& ini, const wchar_t* key, bool on) {
    WritePrivateProfileStringW(L"net", key, on ? L"1" : L"0", ini.c_str());
}

std::vector<std::string> split(const std::string& list) {
    std::vector<std::string> out;
    std::string one;
    for (const char c : list + ",") {
        if (c != ',' && c != ' ' && c != ';') {
            one += c;
        } else if (!one.empty()) {
            out.push_back(one);
            one.clear();
        }
    }
    return out;
}

std::wstring keyPath(const std::wstring& dir) { return dir + L"\\identity.key"; }

// The host's key as it lies on disk: protected by Windows for this user (DPAPI).
bool loadKey(const std::wstring& dir, crypto::KeyPair& key) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, keyPath(dir).c_str(), L"rb") || !f) return false;
    uint8_t buf[2048];
    const size_t n = std::fread(buf, 1, sizeof(buf), f);
    std::fclose(f);
    crypto::Bytes plain = crypto::unprotect(crypto::Bytes(buf, buf + n));
    const bool ok = key.importPrivate(plain);
    if (!plain.empty()) SecureZeroMemory(plain.data(), plain.size());
    return ok;
}

void saveKey(const std::wstring& dir, const crypto::KeyPair& key) {
    crypto::Bytes plain = key.exportPrivate();
    const crypto::Bytes sealed = crypto::protect(plain);
    if (!plain.empty()) SecureZeroMemory(plain.data(), plain.size());
    FILE* f = nullptr;
    if (sealed.empty() || _wfopen_s(&f, keyPath(dir).c_str(), L"wb") || !f) return;
    std::fwrite(sealed.data(), 1, sealed.size(), f);
    std::fclose(f);
}

}  // namespace

// What a worker thread is asked and what it found. Shared, so either side may go away first.
struct Meeting::Job {
    std::mutex m;
    // Asked (set before the thread starts).
    std::vector<std::string> stun;
    std::vector<std::string> dht;  // S1.11
    std::string relay;
    bool map = false;
    uint16_t port = 0;
    PortMapOptions options;
    PortMapping release;  // only take this mapping back
    // Found (under m).
    bool abandoned = false, releaseIfAbandoned = false;
    bool resolved = false, resolvedTaken = false;
    std::vector<Addr> stunAddrs;
    std::vector<Addr> dhtAddrs;
    Addr relayAddr = 0;
    bool mapDone = false, mapTaken = false;
    PortMapping mapping;
};

struct Meeting::Worker {
    std::shared_ptr<Job> job;
    HMODULE self = nullptr;

    static void run(Job& j) {
        if (j.release.ok()) {
            unmapPort(j.release, 1500);
            return;
        }
        std::vector<Addr> stun;
        for (const std::string& s : j.stun) {
            if (g_stopWorkers) return;
            const Addr a = resolveTarget(s, 3478);
            if (a && !isAddr6(a) && stun.size() < 3) stun.push_back(a);
        }
        const Addr relay = j.relay.empty() || g_stopWorkers ? 0 : resolveTarget(j.relay, 27400);
        std::vector<Addr> dht;
        for (const std::string& s : j.dht) {
            if (g_stopWorkers) return;
            const Addr a = resolveTarget(s, 6881);
            if (a && !isAddr6(a) && dht.size() < 6) dht.push_back(a);
        }
        {
            std::lock_guard<std::mutex> l(j.m);
            j.stunAddrs = stun;
            j.dhtAddrs = dht;
            j.relayAddr = relay;
            j.resolved = true;
        }
        if (!j.map || g_stopWorkers) return;
        const PortMapping m = mapPort(j.options, j.port, kMappingLeaseSec, &g_stopWorkers);
        bool undo = false;
        {
            std::lock_guard<std::mutex> l(j.m);
            j.mapping = m;
            j.mapDone = true;
            undo = j.abandoned && j.releaseIfAbandoned;
        }
        if (undo && m.ok()) unmapPort(m, 1500);
    }

    static DWORD WINAPI thread(void* p) {
        const HMODULE self = static_cast<Worker*>(p)->self;
        {
            std::unique_ptr<Worker> w(static_cast<Worker*>(p));
            run(*w->job);
        }
        FreeLibraryAndExitThread(self, 0);
    }

    // The thread holds a reference on this module: an unload waits until it is done.
    static void start(const std::shared_ptr<Job>& job) {
        HMODULE self = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&Worker::thread), &self))
            return;
        auto* w = new Worker{job, self};
        if (HANDLE th = CreateThread(nullptr, 0, &Worker::thread, w, 0, nullptr)) {
            CloseHandle(th);
        } else {
            delete w;
            FreeLibrary(self);
        }
    }
};

void Meeting::stopWorkers() { g_stopWorkers = true; }

bool Meeting::dhtNodes(std::vector<Addr>& out) {
    if (!dhtKnown_.empty()) {
        out = dhtKnown_;
        return true;
    }
    if (!dhtJob_) {
        const std::string dht = opt_.dht.empty() || opt_.dht == "auto" ? kDefaultDht : opt_.dht;
        if (dht == "off" || dht == "0") return false;
        dhtJob_ = std::make_shared<Job>();
        dhtJob_->dht = split(dht);
        Worker::start(dhtJob_);
        return false;
    }
    std::lock_guard<std::mutex> l(dhtJob_->m);
    if (!dhtJob_->resolved) return false;
    dhtKnown_ = dhtJob_->dhtAddrs;
    if (dhtKnown_.empty()) dhtJob_.reset();  // no answer (offline?): asked again next time
    out = dhtKnown_;
    return !out.empty();
}

Meeting::~Meeting() = default;

void Meeting::load(const std::wstring& dir, const std::wstring& ini) {
    dir_ = dir;
    ini_ = ini;
    opt_.lan = GetPrivateProfileIntW(L"net", L"lan", 1, ini.c_str()) != 0;
    opt_.upnp = GetPrivateProfileIntW(L"net", L"upnp", 1, ini.c_str()) != 0;
    opt_.ipv6 = GetPrivateProfileIntW(L"net", L"ipv6", 1, ini.c_str()) != 0;
    opt_.stun = iniText(ini, L"stun");
    opt_.relay = iniText(ini, L"relay");
    opt_.dht = iniText(ini, L"dht");
}

void Meeting::setLan(bool on) {
    opt_.lan = on;
    iniBool(ini_, L"lan", on);
    if (!on) lanSock_.close(), lan_.clear();
}

void Meeting::setUpnp(bool on) {
    opt_.upnp = on;
    iniBool(ini_, L"upnp", on);
    if (!on) release();
}

void Meeting::setIpv6(bool on) {
    opt_.ipv6 = on;
    iniBool(ini_, L"ipv6", on);
}

unsigned Meeting::socketFlags(bool hosting) const {
    return (opt_.ipv6 ? Udp::DualStack : 0u) | (hosting && opt_.lan ? Udp::Broadcast : 0u);
}

void Meeting::fillLocal(uint16_t port, bool dualStack) { conn_.setLocal(localCodeAddrs(port, dualStack && opt_.ipv6)); }

void Meeting::startWorker(bool resolve, bool map, uint16_t port) {
    auto job = std::make_shared<Job>();
    if (resolve) {
        const std::string stun = opt_.stun.empty() || opt_.stun == "auto" ? kDefaultStun : opt_.stun;
        if (stun != "off" && stun != "0") job->stun = split(stun);
        if (conn_.role() == Connector::Role::Host) job->relay = opt_.relay;
        const std::string dht = opt_.dht.empty() || opt_.dht == "auto" ? kDefaultDht : opt_.dht;
        if (dht != "off" && dht != "0") job->dht = split(dht);
    }
    job->map = map;
    job->port = port;
    job->options.upnp = job->options.natpmp = true;
    job->releaseIfAbandoned = true;
    job_ = job;
    Worker::start(job);
}

void Meeting::host(Link& link, uint16_t port, bool keepKey, bool dualStack, const Beacon& about, uint32_t now) {
    end();
    if (mapping_.ok() && (mapping_.internalPort != port || !opt_.upnp)) release();
    auto key = std::make_shared<crypto::KeyPair>();
    if (!keepKey || !loadKey(dir_, *key)) {
        if (!key->generate()) {
            logLine("LuzLink: connect: no key could be made: no invite code");
            link.setIdentity(nullptr);
            return;
        }
        saveKey(dir_, *key);
    }
    link.setIdentity(key);
    const Fingerprint fp = fingerprintOf(key->publicKey().data(), crypto::kPublicKeySize);
    port_ = port;
    conn_.startHost(fp, port, now);
    fillLocal(port, dualStack);
    if (opt_.lan) {
        Beacon b = about;
        b.fp = fp;
        b.port = port;
        conn_.setBeacon(b, broadcastAddresses(), kBeaconPort);
    }
    router_ = opt_.upnp ? "asking the router" : "off ([net] upnp=0)";
    if (opt_.upnp) conn_.expectMapping();
    renewAt_ = now + kMappingLeaseSec * 500;  // halfway through the lease
    startWorker(true, opt_.upnp, port);
}

void Meeting::guest(const Fingerprint& fp, Addr relay, uint16_t port, bool dualStack, uint32_t now) {
    end();
    port_ = port;
    conn_.startGuest(fp, port, now);
    fillLocal(port, dualStack);
    if (relay) conn_.setRelay(relay);
    router_.clear();
    startWorker(true, false, port);
}

void Meeting::hostRoom(const RoomKey& key, uint32_t now) {
    room_.startHost(key, port_, now);
    // The job of host() resolves the DHT's routers too; if it is done already, ask again.
    if (job_) {
        std::lock_guard<std::mutex> l(job_->m);
        if (job_->resolvedTaken && !job_->dhtAddrs.empty()) room_.setBootstrap(job_->dhtAddrs, now);
    }
}

void Meeting::seekRoom(const RoomKey& key, uint16_t port, bool dualStack, uint32_t now) {
    end();
    port_ = port;
    dualStack_ = dualStack;
    conn_.startGuest(Fingerprint{}, port, now);  // STUN only: our own public address, never probed
    fillLocal(port, dualStack);
    room_.startGuest(key, port, now);
    // A host in this network answers on its game port (27315 and the nine after it, as host() takes them).
    std::vector<Addr> lan;
    if (opt_.lan)
        for (const uint32_t b : broadcastAddresses())
            for (uint16_t p = kDefaultPort; p < kDefaultPort + 10 && lan.size() < 40; p++) lan.push_back(makeAddr(b, p));
    room_.setLanTargets(std::move(lan));
    router_.clear();
    startWorker(true, false, port);
}

bool Meeting::roomFound(std::string& invite, Addr& from) const {
    if (room_.role() != RoomFinder::Role::Guest || !room_.found()) return false;
    invite = room_.foundInvite();
    from = room_.foundFrom();
    return true;
}

void Meeting::roomJoined(const Fingerprint& fp, Addr relay, uint32_t now) {
    conn_.startGuest(fp, port_, now);
    fillLocal(port_, dualStack_);
    if (!stunAddrs_.empty()) conn_.setStunServers(stunAddrs_, now);
    if (relay) conn_.setRelay(relay);
}

void Meeting::end() {
    if (job_) {
        std::lock_guard<std::mutex> l(job_->m);
        job_->abandoned = true;
        job_->releaseIfAbandoned = false;  // release() decides; a new host() reuses the mapping
        if (job_->mapDone && job_->mapping.ok()) mapping_ = job_->mapping;
    }
    job_.reset();
    conn_.stop();
    room_.stop();
    stunAddrs_.clear();
    relayAddr_ = 0;
    mapped_ = false;
    readyNoted_ = pairedNoted_ = false;
    stunSeen_ = punchesSeen_ = 0;
    info_ = MeetInfo{};
}

void Meeting::release() {
    if (job_) {
        std::lock_guard<std::mutex> l(job_->m);
        if (job_->mapDone && job_->mapping.ok()) mapping_ = job_->mapping;
        job_->abandoned = true;
        job_->releaseIfAbandoned = true;  // still asking: it takes its own mapping back
        job_->mapTaken = true;
    }
    if (!mapping_.ok()) return;
    auto job = std::make_shared<Job>();
    job->release = mapping_;
    mapping_ = PortMapping{};
    Worker::start(job);
}

void Meeting::forgetKey() { DeleteFileW(keyPath(dir_).c_str()); }

void Meeting::takeResults(uint32_t now, TrafficLog& log) {
    if (!job_) return;
    std::lock_guard<std::mutex> l(job_->m);
    if (job_->resolved && !job_->resolvedTaken) {
        job_->resolvedTaken = true;
        if (!job_->stun.empty() && job_->stunAddrs.empty())
            log.note(now, "connect: no STUN server resolved (offline?): the code has no public address");
        if (!job_->stunAddrs.empty()) conn_.setStunServers(job_->stunAddrs, now);
        stunAddrs_ = job_->stunAddrs;
        if (!job_->dhtAddrs.empty()) {
            room_.setBootstrap(job_->dhtAddrs, now);
            if (room_.role() != RoomFinder::Role::Off) log.note(now, "room: the DHT routers answer by name");
        } else if (!job_->dht.empty() && room_.role() != RoomFinder::Role::Off) {
            log.note(now, "room: no DHT router resolved (offline?): only the LAN is searched");
        }
        if (job_->relayAddr) {
            relayAddr_ = job_->relayAddr;
            conn_.setRelay(job_->relayAddr);
            log.note(now, "connect: relay " + addrText(job_->relayAddr));
        } else if (!job_->relay.empty()) {
            log.note(now, "connect: relay " + job_->relay + " does not resolve");
        }
    }
    if (job_->mapDone && !job_->mapTaken) {
        job_->mapTaken = true;
        const PortMapping& m = job_->mapping;
        router_ = m.note;
        const bool behind = m.ok() && m.externalIp && (isPrivateV4(m.externalIp) || isSharedV4(m.externalIp));
        if (behind) router_ += " (the router itself is behind another one: " + nat::ipv4Text(m.externalIp) + ")";
        if (m.ok()) mapping_ = m;
        mapped_ = m.ok() && !behind;
        if (mapped_) conn_.setMapping(m.externalIp, m.externalPort);
        else conn_.mappingDone();
        log.note(now, "connect: router: " + router_);
        logLine(("LuzLink: connect: " + router_).c_str());
    }
}

bool Meeting::onPacket(Addr from, const std::vector<uint8_t>& data, uint32_t now, Link& link, TrafficLog& log) {
    if (!data.empty() && room_.onPacket(from, data.data(), data.size(), now)) {  // S1.11
        log.onMeet(false, data.size());
        return true;
    }
    if (data.empty() || !conn_.onPacket(from, data.data(), data.size(), now, link)) return false;
    log.onMeet(false, data.size());
    const Connector::Info i = conn_.info();
    if (!stunSeen_ && i.stunAnswered) {
        stunSeen_ = i.stunAnswered;
        log.note(now, "connect: STUN sees us as " + addrText(i.stunMapped));
    }
    if (i.punchesIn > punchesSeen_) {
        if (!punchesSeen_) log.note(now, "connect: the host's punch arrived from " + addrText(from));
        punchesSeen_ = i.punchesIn;
    }
    return true;
}

void Meeting::tick(Link& link, std::vector<Link::Out>& send, uint32_t now, TrafficLog& log) {
    if (conn_.role() == Connector::Role::Off) return;
    takeResults(now, log);
    const bool hosting = conn_.role() == Connector::Role::Host;
    if (hosting) {
        const Connector::Info i = conn_.info();
        link.setHostPaths(relayAddr_, mapped_);
        if (i.relayPaired && !pairedNoted_) pairedNoted_ = true, log.note(now, "connect: the guest is at the relay");
        if (!readyNoted_ && !conn_.inviteCode(now).empty()) {
            readyNoted_ = true;
            log.note(now, "connect: invite code ready");
        }
        if (opt_.upnp && mapping_.ok() && static_cast<int32_t>(now - renewAt_) >= 0) {
            renewAt_ = now + kMappingLeaseSec * 500;
            startWorker(false, true, port_);
        }
    }
    conn_.tick(now, link.state() == Link::State::Connected);
    for (Link::Out& o : conn_.outbox()) {
        log.onMeet(true, o.data.size());
        send.push_back(std::move(o));
    }
    conn_.outbox().clear();
    if (room_.role() != RoomFinder::Role::Off) {  // S1.11
        if (hosting) room_.setInvite(conn_.inviteCode(now));
        room_.setSelf(conn_.info().stunMapped);
        room_.tick(now, link.state() == Link::State::Connected);
        for (Link::Out& o : room_.outbox()) {
            log.onMeet(true, o.data.size());
            send.push_back(std::move(o));
        }
        room_.outbox().clear();
    }
}

bool Meeting::punch(const std::string& code, uint32_t now) {
    ReturnCode r;
    return decodeReturn(code, r) && conn_.punch(r, now);
}

void Meeting::listen(bool want, uint32_t now) {
    if (!want || !opt_.lan) {
        if (lanSock_.isOpen()) lanSock_.close();
        lan_.clear();
        return;
    }
    if (!lanSock_.isOpen()) {
        if (lanRetryAt_ && static_cast<int32_t>(now - lanRetryAt_) < 0) return;
        lanRetryAt_ = now + 5000;
        if (!lanSock_.open(kBeaconPort, Udp::Shared)) return;
    }
    Addr from = 0;
    std::vector<uint8_t> pkt;
    for (int i = 0; i < 64 && lanSock_.receive(from, pkt); i++)
        lan_.onPacket(from, pkt.data(), pkt.size(), now, Fingerprint{});
    lan_.expire(now);
}

const MeetInfo& Meeting::info(uint32_t now) {
    const Connector::Info i = conn_.info();
    const bool hosting = conn_.role() == Connector::Role::Host;
    info_.code = conn_.inviteCode(now);
    info_.returnCode = conn_.returnCode(now);
    info_.preparing = hosting && info_.code.empty();
    info_.publicAddr = i.stunMapped ? addrText(i.stunMapped) : std::string();
    info_.router = router_;
    info_.mapped = mapping_.ok();
    info_.punching = conn_.punching(now);
    info_.relay = i.relay;
    info_.relaySeen = i.relaySeen;
    info_.relayPaired = i.relayPaired;
    info_.stunSent = i.stunSent;
    info_.stunAnswered = i.stunAnswered;
    info_.punchesSent = i.punchesSent;
    info_.punchesIn = i.punchesIn;
    info_.beaconsSent = i.beaconsSent;
    info_.room = room_.role() != RoomFinder::Role::Off;
    info_.roomHost = room_.role() == RoomFinder::Role::Host;
    info_.roomFound = room_.found();
    info_.roomInfo = room_.info();
    info_.dhtReady = info_.roomInfo.bootstrapped;
    info_.lan.clear();
    for (const LanDirectory::Entry& e : lan_.entries())
        info_.lan.push_back({e.beacon.name, addrText(e.game), e.beacon.model, {}, e.beacon.protocol == kProtocol});
    return info_;
}

}  // namespace luzlink
