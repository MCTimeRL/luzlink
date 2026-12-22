// LuzLink plugin: Simplified Chinese for the co-op card, notifications and prompts.
// The English literals in the source stay the keys; this module maps them to Chinese.
#pragma once

#include <string>

namespace luzlink::zh {

// True while the Windows display language is Chinese. Read once.
bool on();

// Chinese for a wide UI string, or nullptr when the string has no entry.
const wchar_t* wide(const wchar_t* en);

// Chinese for a UTF-8 string (notifications and status lines). Returns the
// input unchanged when there is no entry.
std::string text(const std::string& en);

}  // namespace luzlink::zh
