#include "luzlink/compat.h"
#include "luzlink/preflight.h"

#include <algorithm>
#include <cstdio>
#include <map>

namespace luzlink {

std::string versionText(uint32_t v) {
    if (!v) return "?";
    char b[24];
    std::snprintf(b, sizeof(b), "%u.%u.%u", v >> 16, (v >> 8) & 0xFF, v & 0xFF);
    return b;
}

Link::Refusal admit(const PeerInfo& host, const PeerInfo& guest) {
    if (guest.protocol != host.protocol) return Link::Refusal::Protocol;
    if (host.build && guest.build && host.build != guest.build) return Link::Refusal::Build;
    // Major and minor carry what LuzLink does (events, rules): both must match. A patch is a fix: it may differ.
    if (host.version && guest.version && (host.version >> 8) != (guest.version >> 8)) return Link::Refusal::Version;
    return Link::Refusal::None;
}

namespace {

Check versions(Check::Kind kind, uint32_t mine, uint32_t theirs, bool minorBlocks) {
    Check c{kind, Fit::Same, versionText(mine), versionText(theirs), {}};
    if (!mine || !theirs) c.fit = Fit::Unknown;
    else if (mine == theirs) c.fit = Fit::Same;
    else if (minorBlocks && (mine >> 8) != (theirs >> 8)) c.fit = Fit::Block;
    else c.fit = Fit::Warn;
    return c;
}

}  // namespace

std::vector<Check> compare(const PeerInfo& me, const PeerInfo& peer, const std::vector<ModInfo>& myMods,
                           const std::vector<ModInfo>& peerMods, bool haveMods, const char* (*leadName)(uint64_t)) {
    std::vector<Check> out;
    Check game{Check::Kind::Game, Fit::Same, std::to_string(me.build), std::to_string(peer.build), {}};
    if (!me.build || !peer.build) game.fit = Fit::Unknown;
    else if (me.build != peer.build) game.fit = Fit::Block;
    out.push_back(game);
    out.push_back(versions(Check::Kind::Link, me.version, peer.version, true));
    out.push_back(versions(Check::Kind::Hook, me.hook, peer.hook, false));

    Check leads{Check::Kind::Leads, Fit::Same, leadName ? leadName(me.model) : "", leadName ? leadName(peer.model) : "",
                {}};
    if (!me.model || !peer.model) leads.fit = Fit::Unknown;
    else if (me.model == peer.model) leads.fit = Fit::Warn;  // two of the same lead: one should switch
    out.push_back(leads);

    Check mods{Check::Kind::Mods, Fit::Same, std::to_string(myMods.size()), std::to_string(peerMods.size()), {}};
    if (!haveMods) {
        mods.fit = Fit::Unknown;
    } else {
        std::map<std::string, std::pair<std::string, std::string>> all;  // name -> mine, theirs ("" missing)
        for (const auto& m : myMods) all[m.name].first = m.version.empty() ? "-" : m.version;
        for (const auto& m : peerMods) all[m.name].second = m.version.empty() ? "-" : m.version;
        for (const auto& [name, v] : all) {
            if (v.first == v.second) continue;
            mods.diff.push_back(name + ": " + (v.first.empty() ? "missing" : v.first) + " / " +
                                (v.second.empty() ? "missing" : v.second));
        }
        if (!mods.diff.empty()) mods.fit = Fit::Warn;
    }
    out.push_back(mods);
    return out;
}

void appendStoryCheck(std::vector<Check>& checks, bool known, bool match, uint64_t myDigest, uint64_t peerDigest,
                      bool guest) {
    auto hex8 = [](uint64_t v) -> std::string {
        if (!v) return "-";
        char b[24];
        std::snprintf(b, sizeof(b), "%08X", static_cast<unsigned>(v & 0xFFFFFFFFu));
        return b;
    };
    Check st{Check::Kind::Story, Fit::Unknown, hex8(myDigest), hex8(peerDigest), {}};
    if (known) {
        if (match) {
            st.fit = Fit::Same;
        } else {
            st.fit = Fit::Warn;
            st.diff.push_back(guest ? "Offer or activate host story save in F4 -> Session (S8.1)"
                                    : "Offer your story save to guest in F4 -> Session (S8.1)");
        }
    }
    checks.push_back(std::move(st));
}

void appendReadinessCheck(std::vector<Check>& checks, uint8_t myCoopFlags, uint8_t peerCoopFlags) {
    const bool haveMine = (myCoopFlags & kCoopFlagPresent) != 0;
    const bool havePeer = (peerCoopFlags & kCoopFlagPresent) != 0;
    Check rd{Check::Kind::Readiness, Fit::Unknown,
             haveMine ? formatCoopFlagsShort(myCoopFlags, false) : "-",
             havePeer ? formatCoopFlagsShort(peerCoopFlags, false) : "-", {}};
    if (haveMine && havePeer) {
        const bool myNatural = (myCoopFlags & kCoopFlagSwitchUnlocked) != 0 &&
                               (myCoopFlags & (kCoopFlagExperimentalUnlock | kCoopFlagRamSwitchFlag)) == 0;
        const bool peerNatural = (peerCoopFlags & kCoopFlagSwitchUnlocked) != 0 &&
                                 (peerCoopFlags & (kCoopFlagExperimentalUnlock | kCoopFlagRamSwitchFlag)) == 0;
        if (myNatural && peerNatural) {
            rd.fit = Fit::Same;
        } else {
            rd.fit = Fit::Warn;
            if (!myNatural)
                rd.diff.push_back("You: Jason/Lucia story switch not naturally unlocked (" + rd.mine + ")");
            if (!peerNatural)
                rd.diff.push_back("Partner: Jason/Lucia story switch not naturally unlocked (" + rd.theirs + ")");
        }
    } else if (haveMine && ((myCoopFlags & kCoopFlagSwitchUnlocked) == 0)) {
        rd.fit = Fit::Warn;
        rd.diff.push_back("You: Jason/Lucia story switch not naturally unlocked (" + rd.mine + ")");
    } else if (havePeer && ((peerCoopFlags & kCoopFlagSwitchUnlocked) == 0)) {
        rd.fit = Fit::Warn;
        rd.diff.push_back("Partner: Jason/Lucia story switch not naturally unlocked (" + rd.theirs + ")");
    }
    checks.push_back(std::move(rd));
}

Fit worst(const std::vector<Check>& checks) {
    Fit w = Fit::Same;
    for (const auto& c : checks)
        if (c.fit == Fit::Block) return Fit::Block;
        else if (c.fit == Fit::Warn) w = Fit::Warn;
    return w;
}

}  // namespace luzlink
