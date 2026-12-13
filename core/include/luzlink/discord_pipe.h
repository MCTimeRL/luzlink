// LuzLink core (S13.1): lightweight native Win32 Named Pipe client for Discord IPC (\\.\pipe\discord-ipc-0..9).
// Zero external Discord SDK DLLs, non-blocking poll via PeekNamedPipe so hot-reload / shutdown never hangs.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "luzlink/discord.h"

namespace luzlink {

class DiscordPipe {
public:
    DiscordPipe() = default;
    ~DiscordPipe();

    DiscordPipe(const DiscordPipe&) = delete;
    DiscordPipe& operator=(const DiscordPipe&) = delete;

    // Connects to customPipeName (if non-empty, e.g. for offline test-discord.py) or probes \\.\pipe\discord-ipc-0..9.
    // Returns true on success and sets outPipeIndex (0..9, or 99 for custom pipe).
    bool connect(const std::wstring& customPipeName, int& outPipeIndex);
    void close();
    bool isOpen() const { return handle_ != nullptr; }

    // Writes one framed Discord IPC packet ([uint32_le op, uint32_le len] + JSON). Returns false on pipe error.
    bool writeFrame(DiscordOp op, const std::string& json);

    // Non-blocking check + read of one complete IPC frame (uses PeekNamedPipe so callers never block indefinitely).
    // Returns true if a complete frame was decoded into outOp/outJson; sets outBroken=true if the pipe closed/errored.
    bool pollFrame(DiscordOp& outOp, std::string& outJson, bool& outBroken);

private:
    bool readExact(uint8_t* dst, size_t n);

    void* handle_ = nullptr;  // Win32 HANDLE (void* keeps <windows.h> out of the header)
    std::vector<uint8_t> rxBuf_;
};

}  // namespace luzlink
