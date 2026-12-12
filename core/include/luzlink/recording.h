// LuzLink core: ghost recordings. A recording is the stream of messages one player would have sent (wire.h), with
// the local time each was taken, so a ride or a walk can be played back on a puppet later, without a second player.
//
// File: "LZLG", u16 version (1), u16 0, then per message: u32 local time, u16 length, the message bytes.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace luzlink {

struct Recorded {
    uint32_t localMs;
    std::vector<uint8_t> message;
};

struct Recording {
    std::vector<Recorded> messages;
    uint32_t durationMs() const {
        return messages.size() < 2 ? 0 : messages.back().localMs - messages.front().localMs;
    }
};

std::vector<uint8_t> serialize(const Recording& r);
// False on a wrong header, a cut-off file or a message the wire format does not know.
bool deserialize(const uint8_t* data, size_t size, Recording& out);

bool saveRecording(const std::wstring& path, const Recording& r);
bool loadRecording(const std::wstring& path, Recording& out);

}  // namespace luzlink
