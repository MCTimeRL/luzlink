#include "story_fixture.h"
#include <fstream>
static void testStory() {
    namespace fs = std::filesystem;
    const auto sample = storyFixture();
    CHECK(validStorySlot(sample));
    auto dir = fs::temp_directory_path() /
               ("luzlink-story-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (fs::create_directory(dir)) {
        auto path = dir / "test" / "00000000-0000-0000-0000-00007952987a" / "SARC0001~f3a9b5e1a0576e49" / "v1";
        fs::create_directories(path);
        Reader reader(sample.data(), sample.size());
        for (auto file : {"manifest", "0", "1"}) {
            auto n = reader.u32();
            std::ofstream(path / file, std::ios::binary).write(reinterpret_cast<const char *>(reader.view(n)), n);
        }
        CHECK(readStorySlot(dir) == sample);
        std::ofstream(path / "blobs", std::ios::binary).write("\x01\0\0\0", 4);
        CHECK(readStorySlot(dir).empty());
        std::ofstream(path / "blobs", std::ios::binary).write("\x02\0\0\0", 4);
        CHECK(readStorySlot(dir) == sample);
        fs::remove(path / "1");
        CHECK(readStorySlot(dir).empty());
        fs::remove_all(dir);
    } else
        CHECK(false);
    StorySession host, guest;
    host.start(true);
    guest.start(false);
    CHECK(!guest.offer(sample, 1) && !guest.accept(1));
    CHECK(!host.offer({}, 1) && host.offer(sample, 1));
    auto offer = host.next(2, false);
    for (size_t n = 0; n < offer.size(); ++n)
        CHECK(!guest.receive(StoryBytes(offer.begin(), offer.begin() + n), 2));
    auto bad = offer;
    std::fill(bad.end() - 4, bad.end(), uint8_t{255});
    CHECK(!guest.receive(bad, 2) && !host.receive(offer, 2));
    CHECK(guest.receive(offer, 2) && !guest.receive(offer, 3));
    CHECK(host.next(4, false).empty() && !guest.guestSlot());
    CHECK(guest.accept(5) && host.receive(guest.next(6, false), 6));
    CHECK(host.next(7, true).empty());
    auto first = host.next(8, false);
    bad = first;
    bad[35] = 1;
    CHECK(!guest.receive(bad, 9));
    bad = first;
    bad.pop_back();
    CHECK(!guest.receive(bad, 9));
    CHECK(guest.receive(first, 10) && !guest.receive(first, 11));
    for (int i = 0; i < 80 && !guest.guestSlot(); ++i)
        CHECK(guest.receive(host.next(12 + i, false), 12 + i));
    CHECK(guest.guestSlot() && *guest.guestSlot() == sample);
    CHECK(host.receive(guest.next(100, false), 101) && host.view().phase == StoryPhase::Ready);
    CHECK(!host.guestSlot());
    host.start(true);
    guest.start(false);
    CHECK(!guest.guestSlot());
    CHECK(host.offer(storyFixture(100), 1) && guest.receive(host.next(2, false), 2));
    CHECK(guest.accept(3) && host.receive(guest.next(4, false), 4));
    bad = host.next(5, false);
    bad.back() ^= 1;
    CHECK(!guest.receive(bad, 6) && guest.view().phase == StoryPhase::Failed && !guest.guestSlot());
    CHECK(host.receive(guest.next(7, false), 7) && host.view().phase == StoryPhase::Failed);
    host.start(true);
    guest.start(false);
    host.observe(true, 1);
    auto begin = host.next(1, false);
    CHECK(guest.receive(begin, 1) && guest.view().switching && !guest.receive(begin, 2));
    host.observe(false, 10);
    host.observe(false, 509);
    CHECK(host.view().switching);
    host.observe(false, 510);
    auto end = host.next(510, false);
    CHECK(guest.receive(end, 511) && !guest.view().switching && !guest.receive(begin, 512));
    guest.start(false);
    CHECK(guest.receive(begin, 0xfffffff0u));
    guest.next(5100, true);
    CHECK(!guest.view().switching);
    host.start(true);
    CHECK(host.offer(sample, 1));
    host.next(120002, false);
    CHECK(host.view().phase == StoryPhase::Failed);
    for (int i = 0; i < 512; ++i) {
        StoryBytes junk(i + 2, uint8_t(i));
        junk[0] = uint8_t(Msg::Event);
        junk[1] = uint8_t(i % 2 ? Ev::Cutscene : Ev::SaveTransfer);
        CHECK(!guest.receive(junk, 3));
    }
}
