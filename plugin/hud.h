// LuzLink plugin: the small status panel and the name tag over the puppet (LuzHook's overlay; the game has no
// script drawing).
#pragma once
#include "ghost.h"

namespace luzlink::hud {

// Every frame on the script fiber (the overlay takes the frame's draw list at the end of the tick).
void draw(const Ghost::Status& s, bool panel, bool tag);

}  // namespace luzlink::hud
