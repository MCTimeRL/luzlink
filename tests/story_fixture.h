#pragma once
#include "luzlink/story.h"
#include "luzlink/wire.h"
namespace luzlink {
inline StoryBytes storyFixture(size_t n = 320000) {
    Writer w;
    w.u32(62);
    for (std::string_view s : {"SARC0001", "SARC0001", "Save Game Data", "Save Game Header"}) {
        w.u32(uint32_t(s.size()));
        w.put(s.data(), s.size());
    }
    w.u32(uint32_t(n));
    w.bytes().insert(w.bytes().end(), n, 0xad);
    w.u32(296);
    w.bytes().insert(w.bytes().end(), 296, 0x71);
    return std::move(w.bytes());
}
} // namespace luzlink
