#include <gtest/gtest.h>
#include <set>
#include "mini_map.h"
#include "villages.h"

namespace {
    constexpr float WATER = 5.0f, SQUARE = MiniMap::TILE * MiniMap::TEXEL;
}

TEST(MiniMapTest, ShowsWaterWhereTheTerrainIsBelowIt) {
    int wet = 0, dry = 0;
    for (glm::ivec2 tile : {glm::ivec2(0, -2), glm::ivec2(-3, 1), glm::ivec2(40, 7)}){
        const std::vector<glm::u8vec4> land = MiniMap::survey(tile, WATER);
        ASSERT_EQ(land.size(), (size_t)(MiniMap::TILE * MiniMap::TILE));
        for (int y = 0; y < MiniMap::TILE; y += 3) for (int x = 0; x < MiniMap::TILE; x += 3){
            const glm::vec2 p = (glm::vec2(tile * MiniMap::TILE + glm::ivec2(x, y)) + 0.5f) * MiniMap::TEXEL;
            const float above = Village::height(p, 6) - WATER;
            const glm::u8vec4 m = land[y * MiniMap::TILE + x];
            EXPECT_GT(m.a, 0); // zero is for land that isn't known yet
            if (above > 0.1f){ ++dry; EXPECT_GE(m.r, 128); }
            if (above < -0.1f){ ++wet; EXPECT_LT(m.r, 128); EXPECT_EQ(m.b, 0); }
        }
    }
    EXPECT_GT(wet, 50);
    EXPECT_GT(dry, 50);
}

TEST(MiniMapTest, SquaresFitTogether) {
    // the slope at the border needs the heights of the next square
    const std::vector<glm::u8vec4> a = MiniMap::survey({0, 0}, WATER), b = MiniMap::survey({1, 0}, WATER);
    int worst = 0;
    for (int y = 0; y < MiniMap::TILE; ++y){
        const glm::u8vec4 left = a[y * MiniMap::TILE + MiniMap::TILE - 1], right = b[y * MiniMap::TILE];
        worst = std::max(worst, std::abs((int)left.g - (int)right.g));
    }
    EXPECT_LE(worst, 8); // of 255, within 4 m
}

TEST(MiniMapTest, ThereIsLandAroundThePlayerEverywhere) {
    for (glm::vec2 p : {glm::vec2(0.0f), glm::vec2(153.0f, -385.0f), glm::vec2(-90001.0f, 47123.0f)}){
        std::set<std::pair<int, int>> tiles;
        for (int y = 0; y < MiniMap::TILES; ++y) for (int x = 0; x < MiniMap::TILES; ++x){
            const glm::ivec2 t = MiniMap::tileFor({x, y}, p);
            tiles.insert({t.x, t.y});
            // it repeats, so every square is always at the same place in the texture
            EXPECT_EQ(((t.x % MiniMap::TILES) + MiniMap::TILES) % MiniMap::TILES, x);
            EXPECT_EQ(((t.y % MiniMap::TILES) + MiniMap::TILES) % MiniMap::TILES, y);
        }
        for (int i = 0; i < 32; ++i){
            const float a = i * glm::two_pi<float>() / 32.0f;
            const glm::ivec2 t(glm::floor((p + (MiniMap::FURTHEST - 1.0f) * glm::vec2(std::cos(a), std::sin(a))) / SQUARE));
            EXPECT_TRUE(tiles.count({t.x, t.y})) << p.x << " " << p.y << " " << i;
        }
    }
}

TEST(MiniMapTest, WhatIsAheadIsAtTheTop) {
    MiniMap map(WATER);
    const glm::vec2 p(300.0f, -200.0f);
    map.begin(p, {0.0f, -1.0f}, 330.0f); // to the north
    glm::vec2 m = map.toMap(p + glm::vec2(0.0f, -330.0f));
    EXPECT_NEAR(m.x, 0.0f, 1e-3f);
    EXPECT_NEAR(m.y, -MiniMap::RADIUS, 1e-3f); // downwards is positive
    EXPECT_GT(map.toMap(p + glm::vec2(100.0f, 0.0f)).x, 0.0f); // the east is on the right

    map.begin(p, {3.0f, 0.0f}, 330.0f); // to the east
    m = map.toMap(p + glm::vec2(165.0f, 0.0f));
    EXPECT_NEAR(m.x, 0.0f, 1e-3f);
    EXPECT_NEAR(m.y, -0.5f * MiniMap::RADIUS, 1e-3f);
    EXPECT_LT(map.toMap(p + glm::vec2(0.0f, -100.0f)).x, 0.0f); // and the north on the left
    EXPECT_TRUE(map.isOn(p + glm::vec2(300.0f, 0.0f)));
    EXPECT_FALSE(map.isOn(p + glm::vec2(0.0f, 340.0f)));
}

TEST(MiniMapTest, LooksStraightDownWithoutTrouble) {
    MiniMap map(WATER);
    map.begin(glm::vec2(0.0f), {0.0f, 0.0f}, 200.0f);
    const glm::vec2 m = map.toMap({50.0f, 20.0f});
    EXPECT_TRUE(std::isfinite(m.x) && std::isfinite(m.y));
    EXPECT_GT(glm::length(m), 1.0f);
}
