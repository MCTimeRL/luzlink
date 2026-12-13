#pragma once
#include "luzlink/crypto.h"
#include <filesystem>

namespace luzlink {
using StoryBytes = crypto::Bytes;
constexpr size_t kStoryLimit = 4 * 1024 * 1024, kStoryChunk = 8192;
// Only a committed SARC slot, never the player profile or a network-supplied path.
StoryBytes readStorySlot(const std::filesystem::path &root);
bool validStorySlot(const StoryBytes &bytes);
// S8.1*: validated container parts unpacked strictly from an integrity-checked StoryBytes blob.
struct StorySlotParts {
    std::string slotName;  // guaranteed "SARCdddd"
    StoryBytes manifest;
    StoryBytes data;
    StoryBytes header;
    crypto::Hash sha256{};
};
bool unpackStorySlot(const StoryBytes &bytes, StorySlotParts &out);
enum class StoryPhase : uint8_t { Idle, Offered, Sending, Receiving, Ready, Failed };
struct StoryView {
    StoryPhase phase{};
    uint32_t done = 0, total = 0;
    bool switching = false;
};
class StorySession {
  public:
    void start(bool host);
    bool offer(StoryBytes bytes, uint32_t now);
    bool accept(uint32_t now);
    bool receive(const StoryBytes &data, uint32_t now);
    StoryBytes next(uint32_t now, bool congestion);
    void observe(bool switching, uint32_t now);
    StoryView view() const { return {phase_, offset_, size_, local_ || remote_}; }
    const StoryBytes *guestSlot() const { return !host_ && phase_ == StoryPhase::Ready ? &slot_ : nullptr; }

  private:
    bool host_ = false, local_ = false, remote_ = false, sent_ = false, waiting_ = false;
    uint32_t edge_ = 0, peerEdge_ = 0, pulse_ = 0, seen_ = 0, quiet_ = 0;
    StoryPhase phase_{};
    uint32_t size_ = 0, offset_ = 0, progress_ = 0;
    crypto::Hash hash_{};
    StoryBytes slot_, pending_;
    void fail();
};
} // namespace luzlink
