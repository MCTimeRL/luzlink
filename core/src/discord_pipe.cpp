// LuzLink core (S13.1): native Win32 Named Pipe transport for Discord IPC (\\.\pipe\discord-ipc-0..9).
#include "luzlink/discord_pipe.h"

#include <windows.h>

#include <algorithm>

namespace luzlink {

namespace {

HANDLE tryOpenPipe(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h != INVALID_HANDLE_VALUE) return h;
    if (GetLastError() == ERROR_PIPE_BUSY) {
        if (WaitNamedPipeW(path.c_str(), 200)) {
            h = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            if (h != INVALID_HANDLE_VALUE) return h;
        }
    }
    return INVALID_HANDLE_VALUE;
}

}  // namespace

DiscordPipe::~DiscordPipe() { close(); }

bool DiscordPipe::connect(const std::wstring& customPipeName, int& outPipeIndex) {
    close();
    outPipeIndex = -1;
    if (!customPipeName.empty()) {
        HANDLE h = tryOpenPipe(customPipeName);
        if (h == INVALID_HANDLE_VALUE) return false;
        handle_ = h;
        outPipeIndex = 99;
        return true;
    }
    for (int i = 0; i < 10; ++i) {
        const std::wstring path = L"\\\\.\\pipe\\discord-ipc-" + std::to_wstring(i);
        HANDLE h = tryOpenPipe(path);
        if (h != INVALID_HANDLE_VALUE) {
            handle_ = h;
            outPipeIndex = i;
            return true;
        }
    }
    return false;
}

void DiscordPipe::close() {
    if (handle_) {
        CloseHandle(static_cast<HANDLE>(handle_));
        handle_ = nullptr;
    }
    rxBuf_.clear();
}

bool DiscordPipe::writeFrame(DiscordOp op, const std::string& json) {
    if (!handle_) return false;
    const std::vector<uint8_t> bytes = encodeDiscordIpcFrame(op, json);
    if (bytes.empty()) return false;
    size_t sent = 0;
    while (sent < bytes.size()) {
        DWORD written = 0;
        const DWORD chunk = static_cast<DWORD>(std::min<size_t>(bytes.size() - sent, 65536u));
        if (!WriteFile(static_cast<HANDLE>(handle_), bytes.data() + sent, chunk, &written, nullptr) || written == 0) {
            close();
            return false;
        }
        sent += static_cast<size_t>(written);
    }
    return true;
}

bool DiscordPipe::readExact(uint8_t* dst, size_t n) {
    if (!handle_) return false;
    size_t got = 0;
    while (got < n) {
        DWORD rd = 0;
        const DWORD want = static_cast<DWORD>(std::min<size_t>(n - got, 65536u));
        if (!ReadFile(static_cast<HANDLE>(handle_), dst + got, want, &rd, nullptr) || rd == 0) {
            return false;
        }
        got += static_cast<size_t>(rd);
    }
    return true;
}

bool DiscordPipe::pollFrame(DiscordOp& outOp, std::string& outJson, bool& outBroken) {
    outBroken = false;
    if (!handle_) {
        outBroken = true;
        return false;
    }

    // Drain any immediately available bytes without blocking the thread (hot-reload safe!).
    DWORD avail = 0;
    if (!PeekNamedPipe(static_cast<HANDLE>(handle_), nullptr, 0, nullptr, &avail, nullptr)) {
        const DWORD err = GetLastError();
        if (err == ERROR_BROKEN_PIPE || err == ERROR_PIPE_NOT_CONNECTED || err == ERROR_INVALID_HANDLE) {
            close();
            outBroken = true;
        }
        return false;
    }
    if (avail > 0) {
        const size_t cap = kDiscordMaxFrameBytes + 16;
        const size_t toRead = std::min<size_t>(avail, cap > rxBuf_.size() ? cap - rxBuf_.size() : 0);
        if (toRead > 0) {
            const size_t oldSz = rxBuf_.size();
            rxBuf_.resize(oldSz + toRead);
            DWORD rd = 0;
            if (!ReadFile(static_cast<HANDLE>(handle_), rxBuf_.data() + oldSz, static_cast<DWORD>(toRead), &rd, nullptr) ||
                rd == 0) {
                close();
                outBroken = true;
                return false;
            }
            rxBuf_.resize(oldSz + static_cast<size_t>(rd));
        }
    }

    if (rxBuf_.size() < 8) return false;

    DiscordOp op = DiscordOp::Frame;
    uint32_t payloadLen = 0;
    if (!peekDiscordIpcHeader(rxBuf_.data(), rxBuf_.size(), op, payloadLen)) {
        // Corrupt header or oversize frame -> drop pipe cleanly.
        close();
        outBroken = true;
        return false;
    }

    size_t consumed = 0;
    if (!decodeDiscordIpcFrame(rxBuf_.data(), rxBuf_.size(), outOp, outJson, consumed)) {
        // Wait for remaining payload bytes on subsequent polls.
        return false;
    }
    rxBuf_.erase(rxBuf_.begin(), rxBuf_.begin() + static_cast<std::ptrdiff_t>(consumed));
    return true;
}

}  // namespace luzlink
