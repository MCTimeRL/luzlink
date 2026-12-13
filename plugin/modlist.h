// LuzLink plugin: the switched-on mods of this game (mods\Luz and the layer DLLs), name and version from their Luz
// manifests, for the partner to compare (S1.3, docs/handshake.md). Read once when LuzLink loads.
#pragma once
#include <string>
#include <vector>

#include "luzlink/compat.h"

namespace luzlink {

std::vector<ModInfo> installedMods(const std::wstring& home);

}  // namespace luzlink
