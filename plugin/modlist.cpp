#include "modlist.h"

#include <windows.h>

#include <algorithm>

#include "core/manifest.h"
#include "core/mods.h"

namespace luzlink {

namespace {
std::string utf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}
}  // namespace

std::vector<ModInfo> installedMods(const std::wstring& home) {
    std::vector<ModInfo> out;
    const std::wstring modsDir = home.substr(0, home.find_last_of(L'\\'));
    for (const luz::ModFile& f : luz::scanMods(home, modsDir, L"LuzHook.dll", L"LuzLink.asi")) {
        if (!f.enabled) continue;
        const std::wstring stem = f.stem();
        if (stem == L"LuzLink" || stem == L"LuzHook") continue;  // compared on their own lines
        ModInfo m;
        m.name = utf8(f.stem());
        luz::Manifest man;
        const std::wstring path = luz::manifestPath(f, home);
        if (!path.empty() && luz::readManifest(path, man, nullptr)) {
            if (!man.info.name.empty()) m.name = man.info.name;
            m.version = man.info.version;
        }
        out.push_back(std::move(m));
    }
    std::sort(out.begin(), out.end(), [](const ModInfo& a, const ModInfo& b) { return a.name < b.name; });
    return out;
}

}  // namespace luzlink
