#include <gtest/gtest.h>
#include <cstring>
#include "villages.h"
#include "endless_terrain.h"

static const float WATER = 5.0f;

static const std::vector<Village>& someVillages() {
    static const std::vector<Village> villages = [] {
        std::vector<Village> v;
        for (int x = -4; x < 4; ++x)
            for (int y = -4; y < 4; ++y)
                v.push_back(Village::generate({x, y}, WATER));
        return v;
    }();
    return villages;
}

TEST(VillageTest, ThereAreSomeButNotEverywhere) {
    int villages = 0, lighthouses = 0, churches = 0, piers = 0;
    for (const Village& v : someVillages()) {
        villages += v.exists;
        lighthouses += v.hasLighthouse;
        churches += !v.buildings[Village::TOWER].empty();
        piers += !v.buildings[Village::PIER].empty();
        if (v.exists) {
            EXPECT_GE(v.buildings[Village::HOUSE].size(), 6u);
        }
    }
    EXPECT_GT(villages, 20);
    EXPECT_LT(villages, 60);
    EXPECT_GT(lighthouses, villages / 2);
    EXPECT_GT(churches, villages / 4);
    EXPECT_GT(piers, villages / 2);
}

TEST(VillageTest, IsTheSameEveryTime) {
    for (glm::ivec2 cell : {glm::ivec2(-4, -4), glm::ivec2(0, 0), glm::ivec2(1, -2), glm::ivec2(3, 1)}) {
        const Village a = Village::generate(cell, WATER), b = Village::generate(cell, WATER);
        ASSERT_EQ(a.exists, b.exists);
        ASSERT_EQ(a.ground, b.ground);
        for (int t = 0; t < Village::TYPES; ++t) {
            ASSERT_EQ(a.buildings[t].size(), b.buildings[t].size());
            for (size_t i = 0; i < a.buildings[t].size(); ++i)
                ASSERT_EQ(std::memcmp(&a.buildings[t][i], &b.buildings[t][i], sizeof(Village::Building)), 0);
        }
    }
}

TEST(VillageTest, HousesStandOnTheGround) {
    for (const Village& v : someVillages()) {
        for (int type : {Village::HOUSE, Village::TOWER, Village::LIGHTHOUSE}) {
            for (const auto& b : v.buildings[type]) {
                const bool boathouse = type == Village::HOUSE && b.windows < 0.5f;
                const glm::vec2 right(std::cos(b.yaw), -std::sin(b.yaw)), front(std::sin(b.yaw), std::cos(b.yaw));
                for (float x : {-0.5f, 0.0f, 0.5f}) {
                    for (float z : {-0.5f, 0.0f, 0.5f}) {
                        const glm::vec2 p = glm::vec2(b.position.x, b.position.z) + right * x * b.size.x + front * z * b.size.z;
                        const float ground = Village::height(p);
                        ASSERT_LT(ground, b.position.y + (boathouse ? 2.0f : 1.6f)); // not buried
                        if (!boathouse) {
                            ASSERT_GT(ground, b.position.y - 3.2f); // the foundation reaches the ground
                        }
                    }
                }
                ASSERT_GT(b.position.y, WATER);
            }
        }
    }
}

TEST(VillageTest, BoatsFloatAndEverythingIsInside) {
    for (const Village& v : someVillages()) {
        for (const auto& b : v.buildings[Village::BOAT])
            ASSERT_LT(Village::height({b.position.x, b.position.z}), WATER - 0.4f);
        for (const auto& list : v.buildings) {
            for (const auto& b : list) {
                ASSERT_LT(std::fabs(b.position.x - v.center.x), Village::EXTENT);
                ASSERT_LT(std::fabs(b.position.z - v.center.z), Village::EXTENT);
            }
        }
    }
}

TEST(VillageTest, HousesDoNotOverlap) {
    for (const Village& v : someVillages()) {
        const auto& h = v.buildings[Village::HOUSE];
        for (size_t i = 0; i < h.size(); ++i)
            for (size_t j = i + 1; j < h.size(); ++j)
                ASSERT_GT(glm::distance(h[i].position, h[j].position), 0.5f * (h[i].size.z + h[j].size.z));
    }
}

TEST(VillageTest, UsesTheHeightOfTheDrawnTerrain) {
    const glm::vec2 center(480.0f, -960.0f);
    const float unit = SCALE / chunkSize;
    auto chunk = generateChunkData(SIZE, center);
    for (int i = 0; i < SIZE; i += 30) {
        for (int j = 0; j < SIZE; j += 30) {
            glm::vec2 cell((float)j / chunkSize - 0.5f, 0.5f - (float)i / chunkSize);
            float h = chunk.heights_and_normals[i * SIZE + j].x * REngine::MAX_TERRAIN_HEIGHT;
            ASSERT_NEAR(Village::height((center + cell * (float)chunkSize) * unit), h, 0.1f);
        }
    }
}

// no OpenGL is needed until something is drawn
TEST(VillageTest, LighthousesShineAndPackagesHaveATarget) {
    Villages villages(WATER);
    for (int i = 0; i < 2000; ++i) {
        villages.update(glm::vec3(0.0f, 40.0f, 0.0f));
        if (!villages.busy()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    ASSERT_FALSE(villages.busy());
    glm::vec3 target;
    for (unsigned int random : {0u, 7u, 12345u}) {
        ASSERT_TRUE(villages.findTarget({0.0f, 0.0f}, 220.0f, 700.0f, random, target));
        const float distance = glm::length(glm::vec2(target.x, target.z));
        EXPECT_GT(distance, 220.0f);
        EXPECT_LT(distance, 700.0f);
    }
    EXPECT_FALSE(villages.findTarget({0.0f, 0.0f}, 1.0f, 2.0f, 0u, target));

    Lighting day = Lighting::at(glm::half_pi<float>()), night = Lighting::at(-glm::half_pi<float>());
    villages.addLights(day);
    villages.addLights(night);
    EXPECT_EQ(day.beaconStrength[0], 0.0f);
    EXPECT_GT(night.beaconStrength[0], 0.0f);
}

// One or two beams at night, not a disco
TEST(VillageTest, OnlyAFewLighthousesTurn) {
    std::vector<glm::vec2> turning;
    int lighthouses = 0;
    for (int x = -10; x < 10; ++x) {
        for (int y = -10; y < 10; ++y) {
            const Village v = Village::generate({x, y}, WATER, true);
            EXPECT_TRUE(v.hasLighthouse || !v.turning);
            lighthouses += v.hasLighthouse;
            if (v.turning) turning.push_back({v.lamp.x, v.lamp.z});
        }
    }
    EXPECT_GT(turning.size(), 10u);
    EXPECT_LT(turning.size() * 6, (size_t)lighthouses);
    int places = 0, seen = 0, most = 0;
    for (float x = -1900.0f; x <= 1900.0f; x += 100.0f) {
        for (float y = -1900.0f; y <= 1900.0f; y += 100.0f) {
            int near = 0;
            for (glm::vec2 p : turning) near += glm::distance(p, {x, y}) < Village::BEAM_REACH;
            seen += near;
            most = std::max(most, near);
            ++places;
        }
    }
    printf("%d of %d turn, %.2f in reach, never more than %d\n", (int)turning.size(), lighthouses, (float)seen / places, most);
    EXPECT_LT(seen, 2 * places);
    EXPECT_LE(most, Lighting::BEACONS); // so none of them switches on or off suddenly
}
