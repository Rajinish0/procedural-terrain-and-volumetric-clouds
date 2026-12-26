#include <gtest/gtest.h>
#include <algorithm>
#include "sea_life.h"

namespace {
    const float WATER = 5.0f, DT = 1.0f / 60.0f;
    float deepSea(glm::vec2){ return 34.0f; }
    // land where x is less than 0
    float coast(glm::vec2 p){ return glm::clamp(p.x * 0.5f, -10.0f, 34.0f); }

    float lengthOf(const SeaLife::Animal& a){
        float sum = 0.0f;
        for (int i = 1; i < SeaLife::SPINE; ++i) sum += glm::distance(a.spine[i - 1], a.spine[i]);
        return sum;
    }
}

TEST(SeaLifeTest, WhaleBreathesAndDivesWithItsTailUp){
    for (unsigned int seed = 1; seed < 9; ++seed){
        SeaLife sea(WATER, deepSea, seed);
        ASSERT_TRUE(sea.callWhale({0.0f, 0.0f}, {0.0f, -1.0f}, false));
        int blows = 0;
        float tail = -100.0f, nose = -100.0f, seconds = 0.0f, longest = 0.0f, shortest = 100.0f;
        std::vector<glm::vec3> before;
        float jump = 0.0f;
        for (; seconds < 90.0f; seconds += DT){
            sea.update(DT, {0.0f, WATER, 0.0f}, {0.0f, 0.0f}, true, {});
            SeaLife::Sound s;
            while (sea.hear(s)) blows += s.kind == SeaLife::Sound::BLOW;
            const SeaLife::Animal* whale = nullptr;
            for (const auto& a : sea.getAnimals()) if (a.kind == SeaLife::WHALE) whale = &a;
            if (!whale) break;
            nose = std::max(nose, whale->spine[0].y - WATER);
            tail = std::max(tail, whale->spine[SeaLife::SPINE - 1].y - WATER);
            longest = std::max(longest, lengthOf(*whale));
            shortest = std::min(shortest, lengthOf(*whale));
            for (size_t i = 0; i < before.size(); ++i){
                const float moved = glm::distance(before[i], whale->spine[i]);
                if (moved > 0.35f && jump <= 0.35f) std::printf("  jerk of %.2f at %.2f s, point %d, nose at %.2f\n", moved, seconds, (int)i, whale->spine[0].y - WATER);
                jump = std::max(jump, moved);
            }
            before.assign(whale->spine, whale->spine + SeaLife::SPINE);
        }
        EXPECT_GE(blows, 2);
        EXPECT_LT(seconds, 60.0f) << "it doesn't dive";
        EXPECT_GT(tail, 1.5f);
        EXPECT_LT(tail, 6.0f);
        EXPECT_LT(nose, 1.0f);
        EXPECT_GT(shortest, SeaLife::WHALE_LENGTH * 0.90f);
        EXPECT_LT(longest, SeaLife::WHALE_LENGTH * 1.25f);
        EXPECT_LT(jump, 0.35f) << "it moves by jerks";
    }
}

TEST(SeaLifeTest, WhaleJumpsOutOfTheWater){
    SeaLife sea(WATER, deepSea, 3);
    ASSERT_TRUE(sea.callWhale({0.0f, 0.0f}, {0.0f, -1.0f}, true));
    float nose = -100.0f, jerk = 0.0f;
    size_t drops = 0;
    glm::vec3 before(0.0f);
    for (int i = 0; i < 6 * 60; ++i){
        sea.update(DT, {0.0f, WATER, 0.0f}, {0.0f, 0.0f}, true, {});
        ASSERT_FALSE(sea.getAnimals().empty());
        const glm::vec3 middle = sea.getAnimals()[0].spine[5];
        if (i) jerk = std::max(jerk, glm::distance(before, middle));
        before = middle;
        nose = std::max(nose, sea.getAnimals()[0].spine[0].y - WATER);
        drops = std::max(drops, sea.getDrops().size());
    }
    EXPECT_GT(nose, 5.0f);
    EXPECT_LT(jerk, 0.35f);
    EXPECT_GT(drops, 300u);
    EXPECT_LE(drops, (size_t)SeaLife::MAX_DROPS);
}

TEST(SeaLifeTest, DolphinsSwimWithTheBoatAndLeap){
    for (unsigned int seed = 1; seed < 9; ++seed){
        SeaLife sea(WATER, deepSea, seed);
        const glm::vec2 velocity(0.0f, -11.0f);
        glm::vec2 boat(0.0f);
        ASSERT_TRUE(sea.callDolphins(boat, velocity, true));
        float highest = -100.0f, closest = 100.0f, together = 0.0f, seconds = 0.0f;
        for (; seconds < 25.0f; seconds += DT){
            boat += velocity * DT;
            sea.update(DT, {boat.x, WATER, boat.y}, velocity, true, {});
            if (seconds < 12.0f) continue;
            for (const auto& a : sea.getAnimals()) if (a.kind == SeaLife::DOLPHIN){
                highest = std::max(highest, a.spine[0].y - WATER);
                const float d = glm::distance(glm::vec2(a.spine[4].x, a.spine[4].z), boat);
                closest = std::min(closest, glm::distance(glm::vec2(a.spine[4].x, a.spine[4].z), glm::vec2(boat.x, glm::clamp(a.spine[4].z, boat.y - 3.8f, boat.y + 3.8f))));
                if (d < 18.0f) together += DT;
            }
        }
        EXPECT_GT(highest, 0.8f);
        EXPECT_LT(highest, 3.5f);
        EXPECT_GT(closest, 1.6f) << "through the hull";
        EXPECT_GT(together, 30.0f) << "they don't keep up";
    }
}

TEST(SeaLifeTest, NobodySwimsOntoTheLand){
    for (unsigned int seed = 1; seed < 9; ++seed){
        SeaLife sea(WATER, coast, seed);
        glm::vec2 boat(45.0f, 0.0f);
        const glm::vec2 velocity(-1.2f, -10.0f); // slowly towards the coast
        EXPECT_FALSE(sea.callWhale({10.0f, 0.0f}, {-1.0f, 0.0f}, false)); // there is only land
        const bool found = sea.callDolphins(boat, velocity, true);
        for (float t = 0.0f; t < 30.0f && found; t += DT){
            boat += velocity * DT;
            sea.update(DT, {boat.x, WATER, boat.y}, velocity, true, {});
            for (const auto& a : sea.getAnimals()) ASSERT_GT(coast({a.spine[0].x, a.spine[0].z}), 0.3f) << "seed " << seed << " after " << t << " s";
        }
    }
}

TEST(SeaLifeTest, TheyComeByThemselves){
    SeaLife sea(WATER, deepSea, 5);
    bool whale = false, dolphin = false;
    size_t most = 0;
    for (float t = 0.0f; t < 200.0f; t += DT){
        sea.update(DT, {0.0f, WATER, -9.0f * t}, {0.0f, -9.0f}, true, {});
        for (const auto& a : sea.getAnimals()) (a.kind == SeaLife::WHALE ? whale : dolphin) = true;
        most = std::max(most, sea.getAnimals().size());
    }
    EXPECT_TRUE(whale);
    EXPECT_TRUE(dolphin);
    EXPECT_LE(most, 7u);
    sea.enabled = false;
    sea.update(DT, {0.0f, WATER, 0.0f}, {0.0f, 0.0f}, true, {});
    EXPECT_TRUE(sea.getAnimals().empty());
}

TEST(SeaLifeTest, JetsThrowALowFanOfWaterToTheirSide){
    SeaLife sea(WATER, deepSea, 5);
    const glm::vec3 velocity(0.0f, 0.0f, -20.0f), out(1.0f, 0.0f, 0.0f);
    glm::vec3 p(0.0f, WATER + 0.03f, 0.0f);
    size_t most = 0;
    for (int i = 0; i < 180; ++i){
        p += velocity * DT;
        sea.spray({p, velocity, out, 1.0f, DT});
        sea.update(DT, p, {0.0f, -20.0f}, true, {});
        most = std::max(most, sea.getDrops().size());
        for (const SeaLife::Drop& d : sea.getDrops()){
            ASSERT_GE(d.position.x, -0.01f);
            ASSERT_LT(d.position.x, 8.0f); // the fastest drop, 7.5 per second, is in the air for about a second
            ASSERT_LT(d.position.y, WATER + 1.5f);
            ASSERT_GT(d.position.z, p.z - 1.0f); // not in front of the plane
        }
    }
    EXPECT_GT(most, 200u);
    EXPECT_LT(most, 900u); // four of them are never as strong as this at the same time
    for (int i = 0; i < 120; ++i) sea.update(DT, p, {0.0f, -20.0f}, true, {});
    EXPECT_TRUE(sea.getDrops().empty());
}
