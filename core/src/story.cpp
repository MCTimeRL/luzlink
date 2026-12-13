#include "luzlink/story.h"
#include "luzlink/events.h"
#include <algorithm>
#include <string_view>
#include <fstream>
#include <windows.h>

namespace luzlink {
namespace {
namespace fs = std::filesystem;
bool plain(const fs::path &p, bool dir) {
    auto a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_REPARSE_POINT) &&
           bool(a & FILE_ATTRIBUTE_DIRECTORY) == dir;
}
StoryBytes readFile(const fs::path &p, size_t limit) {
    if (!plain(p, false) || fs::hard_link_count(p) != 1) return {};
    auto n = fs::file_size(p);
    if (!n || n > limit) return {};
    std::ifstream in(p, std::ios::binary);
    StoryBytes b(static_cast<size_t>(n));
    if (!in.read(reinterpret_cast<char *>(b.data()), n) || in.peek() != EOF) return {};
    return b;
}
bool slotName(std::string_view s) {
    return s.size() == 8 && s.substr(0, 4) == "SARC" && s.find_first_not_of("0123456789", 4) == s.npos;
}
bool manifest(const uint8_t *p, size_t n, std::string_view name = {}) {
    Reader r(p, n);
    for (int i = 0; i < 4; ++i) {
        const auto len = r.u32();
        if (!r.ok() || len > 1024 || len > r.left() || (!len && i != 1)) return false;
        const std::string_view field(reinterpret_cast<const char *>(r.view(len)), len);
        if (!i) {
            if (!slotName(field) || (!name.empty() && field != name)) return false;
            name = field;
        } else if (field != (i == 1 ? name : i == 2 ? "Save Game Data" : "Save Game Header"))
            return false;
    }
    return r.ok() && r.atEnd();
}
enum Op : uint8_t { Offer = 1, Accept, Part, Done, Abort };
Writer packet(Op op, const crypto::Hash &hash) {
    Writer w;
    w.u8(uint8_t(Msg::Event));
    w.u8(uint8_t(Ev::SaveTransfer));
    w.u8(op);
    w.put(hash.data(), hash.size());
    return w;
}
} // namespace
StoryBytes readStorySlot(const fs::path &root) {
    try {
        if (!plain(root, true)) return {};
        fs::file_time_type latest = fs::file_time_type::min();
        StoryBytes best;
        fs::path profile;
        for (auto &user : fs::directory_iterator(root)) {
            if (!plain(user.path(), true)) continue;
            auto title = user.path() / "00000000-0000-0000-0000-00007952987a";
            if (!plain(title, true)) continue;
            for (auto &container : fs::directory_iterator(title)) {
                if (!plain(container.path(), true)) continue;
                auto name = container.path().filename().string();
                if (name.size() != 25 || name[8] != '~' || !slotName(name.substr(0, 8)) ||
                    name.find_first_not_of("0123456789abcdef", 9) != name.npos)
                    continue;
                if (!profile.empty() && profile != user.path()) return {};
                profile = user.path();
                for (auto &v : fs::directory_iterator(container)) {
                    auto path = v.path();
                    auto ver = path.filename().string();
                    if (ver.size() < 2 || ver[0] != 'v' || ver.find_first_not_of("0123456789", 1) != ver.npos ||
                        !plain(path, true) || !plain(path / "manifest", false))
                        continue;
                    auto stamp = fs::last_write_time(path / "manifest");
                    if (stamp <= latest) continue;
                    auto m = readFile(path / "manifest", 4096);
                    if (m.empty() || !manifest(m.data(), m.size(), name.substr(0, 8))) continue;
                    if (fs::exists(path / "blobs") && readFile(path / "blobs", 4) != StoryBytes{2, 0, 0, 0}) continue;
                    auto a = readFile(path / "0", kStoryLimit), b = readFile(path / "1", 65536);
                    if (a.empty() || b.empty() || a.size() + b.size() + m.size() + 12 > kStoryLimit ||
                        stamp != fs::last_write_time(path / "manifest") || m != readFile(path / "manifest", 4096))
                        continue;
                    Writer w;
                    for (auto part : {&m, &a, &b}) {
                        w.u32(uint32_t(part->size()));
                        w.put(part->data(), part->size());
                    }
                    best = std::move(w.bytes());
                    latest = stamp;
                }
            }
        }
        return best;
    } catch (const std::exception &) {
        return {};
    }
}
bool validStorySlot(const StoryBytes &bytes) {
    if (bytes.empty() || bytes.size() > kStoryLimit) return false;
    Reader r(bytes.data(), bytes.size());
    for (size_t max : {size_t(4096), kStoryLimit, size_t(65536)}) {
        auto n = r.u32();
        if (!n || n > max || n > r.left()) return false;
        auto p = r.view(n);
        if (max == 4096 && !manifest(p, n)) return false;
    }
    return r.ok() && r.atEnd();
}
bool unpackStorySlot(const StoryBytes &bytes, StorySlotParts &out) {
    out = {};
    if (!validStorySlot(bytes)) return false;
    Reader r(bytes.data(), bytes.size());
    auto readPart = [&](size_t maxLen, StoryBytes &dst) -> bool {
        const auto n = r.u32();
        if (!r.ok() || !n || n > maxLen || n > r.left()) return false;
        const uint8_t *p = r.view(n);
        if (!p) return false;
        dst.assign(p, p + n);
        return true;
    };
    if (!readPart(4096, out.manifest) || !readPart(kStoryLimit, out.data) || !readPart(65536, out.header) ||
        !r.ok() || !r.atEnd()) {
        out = {};
        return false;
    }
    Reader mr(out.manifest.data(), out.manifest.size());
    const uint32_t nameLen = mr.u32();
    const uint8_t *namePtr = (mr.ok() && nameLen == 8 && nameLen <= mr.left()) ? mr.view(nameLen) : nullptr;
    if (!namePtr) {
        out = {};
        return false;
    }
    out.slotName.assign(reinterpret_cast<const char *>(namePtr), nameLen);
    if (!slotName(out.slotName)) {
        out = {};
        return false;
    }
    out.sha256 = crypto::sha256(bytes.data(), bytes.size());
    return true;
}
void StorySession::start(bool host) {
    *this = StorySession{};
    host_ = host;
}
bool StorySession::offer(StoryBytes bytes, uint32_t now) {
    if (!host_ || phase_ != StoryPhase::Idle || !validStorySlot(bytes)) return false;
    hash_ = crypto::sha256(bytes.data(), bytes.size());
    if (hash_ == crypto::Hash{}) return false;
    size_ = uint32_t(bytes.size());
    slot_ = std::move(bytes);
    auto w = packet(Offer, hash_);
    w.u32(size_);
    pending_ = w.bytes();
    phase_ = StoryPhase::Offered;
    progress_ = now;
    return true;
}
bool StorySession::accept(uint32_t now) {
    if (host_ || phase_ != StoryPhase::Offered) return false;
    pending_ = packet(Accept, hash_).bytes();
    phase_ = StoryPhase::Receiving;
    progress_ = now;
    return true;
}
void StorySession::fail() {
    phase_ = StoryPhase::Failed;
    slot_ = {};
    pending_ = packet(Abort, hash_).bytes();
}
bool StorySession::receive(const StoryBytes &data, uint32_t now) {
    if (eventKind(data) == uint8_t(Ev::Cutscene)) {
        // Subtype 0x85 reserved for switch boundaries, not S8.7 scene commands.
        if (data.size() != 8 || data[2] != 0x85 || data[3] > 1) return false;
        Reader r(data.data() + 4, 4);
        const auto seq = r.u32();
        if (!seq || seq <= peerEdge_) return false;
        peerEdge_ = seq;
        remote_ = data[3] != 0;
        seen_ = now;
        return true;
    }
    if (eventKind(data) != uint8_t(Ev::SaveTransfer) || data.size() < 35) return false;
    Reader r(data.data() + 2, data.size() - 2);
    auto op = r.u8();
    crypto::Hash h{};
    if (!r.get(h.data(), h.size()) || h == crypto::Hash{}) return false;
    if (op == Offer) {
        const auto n = r.u32();
        if (host_ || phase_ != StoryPhase::Idle || !r.ok() || !r.atEnd() || n < 76 || n > kStoryLimit) return false;
        hash_ = h;
        size_ = n;
        phase_ = StoryPhase::Offered;
    } else if (h != hash_)
        return false;
    else if (op == Accept && host_ && phase_ == StoryPhase::Offered && r.atEnd())
        phase_ = StoryPhase::Sending;
    else if (op == Part && !host_ && phase_ == StoryPhase::Receiving) {
        const auto pos = r.u32();
        if (!r.ok() || pos != offset_ || r.left() != std::min<size_t>(kStoryChunk, size_ - offset_)) return false;
        auto n = r.left();
        auto p = r.view(n);
        slot_.insert(slot_.end(), p, p + n);
        offset_ += uint32_t(n);
        if (offset_ == size_) {
            if (crypto::sha256(slot_.data(), slot_.size()) != hash_ || !validStorySlot(slot_)) {
                fail();
                return false;
            }
            phase_ = StoryPhase::Ready;
            pending_ = packet(Done, hash_).bytes();
        }
    } else if (op == Done && host_ && phase_ == StoryPhase::Sending && offset_ == size_ && r.atEnd()) {
        phase_ = StoryPhase::Ready;
        slot_ = {};
    } else if (op == Abort && r.atEnd() && phase_ != StoryPhase::Ready && phase_ != StoryPhase::Failed) {
        fail();
        pending_.clear();
    } else
        return false;
    progress_ = now;
    return true;
}
void StorySession::observe(bool switching, uint32_t now) {
    if (switching) {
        local_ = true;
        waiting_ = false;
    } else if (local_) {
        if (!waiting_) {
            quiet_ = now;
            waiting_ = true;
        }
        if (now - quiet_ >= 500) local_ = false;
    }
}
StoryBytes StorySession::next(uint32_t now, bool congestion) {
    if (remote_ && now - seen_ > 5000) remote_ = false;
    if (local_ != sent_ || (local_ && now - pulse_ >= 1000)) {
        Writer w;
        w.u8(uint8_t(Msg::Event));
        w.u8(uint8_t(Ev::Cutscene));
        w.u8(0x85);
        w.u8(local_);
        w.u32(++edge_);
        sent_ = local_;
        pulse_ = now;
        return w.bytes();
    }
    if ((phase_ == StoryPhase::Offered || phase_ == StoryPhase::Sending || phase_ == StoryPhase::Receiving) &&
        now - progress_ > 120000)
        fail();
    if (!pending_.empty()) {
        StoryBytes b;
        b.swap(pending_);
        return b;
    }
    if (phase_ != StoryPhase::Sending || congestion || offset_ >= size_ || local_ || remote_) return {};
    auto w = packet(Part, hash_);
    w.u32(offset_);
    auto n = std::min<size_t>(kStoryChunk, size_ - offset_);
    w.put(slot_.data() + offset_, n);
    offset_ += uint32_t(n);
    progress_ = now;
    return std::move(w.bytes());
}
} // namespace luzlink
