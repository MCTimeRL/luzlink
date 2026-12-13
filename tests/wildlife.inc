#include "luzlink/entities.h"
#include "luzlink/population.h"

static void testWildlife() {
    // 1. Description sanitization for S3.8 wildlife: animal flags preserved on Thing::Ped, human outfits stripped,
    // animal flags rejected on non-peds.
    {
        Description gator{};
        gator.kind = Thing::Ped;
        gator.model = 0xAABBCCDD11223344ull;
        gator.flags = kDescAnimal | kDescDangerousAnimal | kDescLargeAnimal;
        gator.outfitHash = 0x12345678u;
        gator.kits.push_back(OutfitKit{0x1111u, 0, 0, 0});
        sanitizeDescription(gator);
        CHECK((gator.flags & kDescAnimal) != 0);
        CHECK((gator.flags & kDescDangerousAnimal) != 0);
        CHECK((gator.flags & kDescLargeAnimal) != 0);
        CHECK((gator.flags & kDescHasPedKits) == 0);
        CHECK(gator.outfitHash == 0 && gator.kits.empty());

        // Wire round-trip preserves animal flags & alerted/on-fire pedFlags.
        EntityFrame f{};
        f.id = 1;
        f.timeMs = 5000;
        f.pos = {12.f, 34.f, 2.f};
        f.vel = {2.5f, 0.f, 1.2f};  // e.g. airborne bird or charging gator
        f.pedFlags = kPedFlagCombat | kPedFlagAnimalAlerted | kPedFlagOnFire;
        auto pkt = entityPacket(EntityMessage{Life::Create, 1, gator, f}, true);
        EntityMessage dec{};
        CHECK(readEntity(pkt, true, dec));
        CHECK((dec.desc.flags & (kDescAnimal | kDescDangerousAnimal | kDescLargeAnimal)) ==
              (kDescAnimal | kDescDangerousAnimal | kDescLargeAnimal));
        CHECK((dec.frame.pedFlags & kPedFlagAnimalAlerted) != 0);
        CHECK((dec.frame.pedFlags & kPedFlagOnFire) != 0);

        // Reject invalid flag combinations on wire: animal flags on Vehicle, Dangerous without Animal, Animal + Kits.
        auto badVeh = pkt;
        // kind byte is right after Msg::Event(1) + Ev::Entity(1) + Life(1) + id(2) + epoch(4) = index 9
        badVeh[9] = static_cast<uint8_t>(Thing::Vehicle);
        EntityMessage badOut{};
        CHECK(!readEntity(badVeh, true, badOut));

        auto badNoBase = pkt;
        // desc.flags is at index 9 + 1(kind) + 8(model) + 2(col) + 2(var) = 22
        badNoBase[22] = kDescDangerousAnimal;  // missing kDescAnimal
        CHECK(!readEntity(badNoBase, true, badOut));
    }

    // 2. S3.8 wildlife counts in EntityStats & PopulationStats, shared equally without separate cap in S3.3 ambient.
    {
        EntitySync host(true);
        Description gator{};
        gator.kind = Thing::Ped;
        gator.model = 0x1001001001001001ull;
        gator.flags = kDescAnimal | kDescDangerousAnimal | kDescLargeAnimal;

        Description bird{};
        bird.kind = Thing::Ped;
        bird.model = 0x2002002002002002ull;
        bird.flags = kDescAnimal;

        Description human{};
        human.kind = Thing::Ped;
        human.model = 0x3003003003003003ull;

        EntityFrame f{};
        f.pos = {10.f, 10.f, 5.f};
        CHECK(host.add(gator, f, EntityPriority::Interacted) != 0);
        CHECK(host.add(bird, f, EntityPriority::Ambient) != 0);
        CHECK(host.add(human, f, EntityPriority::Ambient) != 0);

        const EntityStats est = host.stats();
        CHECK(est.peds == 3 && est.animals == 2 && est.ambient == 2);

        // S3.3 selectAmbientCandidates treats animals equally alongside regular pedestrians (no artificial sub-cap).
        std::vector<AmbientCandidate> cands;
        for (int i = 0; i < 6; ++i) {
            AmbientCandidate ac{};
            ac.kind = Thing::Ped;
            ac.pos = {static_cast<float>(5 + i * 2), 0.f, 0.f};
            ac.moving = true;
            ac.animal = true;
            ac.dangerousAnimal = (i < 2);
            cands.push_back(ac);
        }
        auto picks = PopulationController::selectAmbientCandidates(cands, {0.f, 0.f, 0.f}, {5.f, 0.f, 0.f}, 0, 6, 115.f);
        CHECK(picks.size() == 6);

        // OV-07 safety: guest ambient cleanup must never delete indoor scenario peds (shopkeepers).
        GuestCleanupCandidate shopkeeper{};
        shopkeeper.kind = Thing::Ped;
        shopkeeper.distM = 12.f;
        shopkeeper.popType = 5;  // scenario ped
        shopkeeper.indoorScenario = true;
        CHECK(!PopulationController::canCleanGuestAmbient(shopkeeper, 110.f));
        shopkeeper.indoorScenario = false;
        CHECK(PopulationController::canCleanGuestAmbient(shopkeeper, 110.f));
    }
}
