// LuzLink plugin: messages into the Luz feed (LuzHook's journal, luz/src/ui/feed.h), shown like every Luz message.
#pragma once
#include <string>

namespace luzlink {

// TONE: 0 info, 1 success, 2 warning, 3 error. POPUP: shown on screen too, not only kept in the journal.
void notify(const std::string& utf8, int tone, bool popup);

}  // namespace luzlink
