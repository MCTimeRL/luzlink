#include "zh.h"

#include <windows.h>

#include <iterator>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace luzlink::zh {

namespace {

#include "zh_table.inc"

bool detect() {
    static const bool zh = [] {
        const LANGID id = GetUserDefaultUILanguage();
        return PRIMARYLANGID(id) == LANG_CHINESE;
    }();
    return zh;
}

const std::unordered_map<std::wstring_view, const wchar_t*>& wideMap() {
    static const auto map = [] {
        std::unordered_map<std::wstring_view, const wchar_t*> m;
        m.reserve(std::size(kZhWide) * 2);
        for (const auto& [en, zh] : kZhWide) m.emplace(en, zh);
        return m;
    }();
    return map;
}

const std::unordered_map<std::string_view, const char*>& u8Map() {
    static const auto map = [] {
        std::unordered_map<std::string_view, const char*> m;
        m.reserve(std::size(kZhU8) * 2);
        for (const auto& [en, zh] : kZhU8) m.emplace(en, zh);
        return m;
    }();
    return map;
}

std::string replaceAll(std::string s, std::string_view from, std::string_view to) {
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::string::npos) {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
    return s;
}

}  // namespace

bool on() { return detect(); }

const wchar_t* wide(const wchar_t* en) {
    if (!en || !on()) return nullptr;
    const auto& m = wideMap();
    const auto it = m.find(std::wstring_view(en));
    return it == m.end() ? nullptr : it->second;
}

std::string text(const std::string& en) {
    if (!on() || en.empty()) return en;
    const auto& m = u8Map();
    if (const auto it = m.find(std::string_view(en)); it != m.end()) return it->second;

    // Messages built from a prefix and a partner name or a number.
    static const std::pair<std::string_view, std::string_view> kPrefix[] = {
        {"Discord: request from ", "Discord：来自 "},
        {"Discord: auto-accepted ", "Discord：已自动接受 "},
        {"Freeroam with ", "自由漫游： "},
        {"Police chase (", "警察追捕（"},
        {"Loot collected: $", "已拾取战利品：$"},
        {"Waypoint · ", "路径点 · "},
        {"you are ", "你是 "},
        {"You are ", "你是 "},
    };
    for (const auto& [pre, zh] : kPrefix) {
        if (en.size() >= pre.size() && en.compare(0, pre.size(), pre) == 0) {
            std::string rest = en.substr(pre.size());
            rest = replaceAll(std::move(rest), "Jason Duval", "杰森·杜瓦尔");
            rest = replaceAll(std::move(rest), "Lucia Caminos", "露西娅·卡米诺斯");
            rest = replaceAll(std::move(rest), " (in co-op you only swap together)", "（联机时只能一起互换）");
            return std::string(zh) + rest;
        }
    }
    static const std::pair<std::string_view, std::string_view> kSuffix[] = {
        {" set the waypoint", " 设置了导航点"},
        {" removed the waypoint", " 移除了导航点"},
        {" marked a destination", " 标记了目的地"},
        {" accepted.", " 已接受。"},
        {" declined.", " 已拒绝。"},
    };
    for (const auto& [suf, zh] : kSuffix) {
        if (en.size() > suf.size() && en.compare(en.size() - suf.size(), suf.size(), suf) == 0) {
            return en.substr(0, en.size() - suf.size()) + std::string(zh);
        }
    }
    return en;
}

}  // namespace luzlink::zh
