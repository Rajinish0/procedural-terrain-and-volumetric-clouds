#include <gtest/gtest.h>
#include <cstring>
#include "trees.h"

static const float WATER = 5.0f;

struct PlantedCell {
    glm::ivec2 cell;
    Village village;
    Forest forest;
};

static const std::vector<PlantedCell>& someForests() {
    static const std::vector<PlantedCell> forests = [] {
        std::vector<PlantedCell> v;
        for (int x = -2; x < 3; ++x) {
            for (int y = -2; y < 3; ++y) {
                const Village village = Village::generate({x, y}, WATER);
                v.push_back({{x, y}, village, Forest::plant({x, y}, WATER, village)});
            }
        }
        return v;
    }();
    return forests;
}

TEST(ForestTest, HasBothKindsButNotTooMany) {
    int all = 0, count[Forest::KINDS] = {};
    for (const auto& f : someForests()) {
        EXPECT_LT(f.forest.trees.size(), 4000u); // the frame rate
        all += (int)f.forest.trees.size();
        for (const auto& tile : f.forest.tiles)
            for (int k = 0; k < Forest::KINDS; ++k) count[k] += tile.count[k];
    }
    EXPECT_GT(all, 25 * 200);
    EXPECT_EQ(all, count[Forest::SPRUCE] + count[Forest::BIRCH]);
    EXPECT_GT(count[Forest::SPRUCE], all / 5);
    EXPECT_GT(count[Forest::BIRCH], all / 5);
}

TEST(ForestTest, IsTheSameEveryTime) {
    const auto& f = someForests()[7];
    const Forest again = Forest::plant(f.cell, WATER, f.village);
    ASSERT_EQ(again.trees.size(), f.forest.trees.size());
    ASSERT_FALSE(again.trees.empty());
    EXPECT_EQ(std::memcmp(again.trees.data(), f.forest.trees.data(), again.trees.size() * sizeof(Forest::Tree)), 0);
}

TEST(ForestTest, TreesStandOnDryGround) {
    for (const auto& f : someForests()) {
        for (const auto& t : f.forest.trees) {
            const float ground = Village::height({t.position.x, t.position.z});
            ASSERT_GT(ground, WATER + 1.5f);
            ASSERT_LE(t.position.y, ground);       // not in the air
            ASSERT_GT(t.position.y, ground - 0.5f); // not buried
            ASSERT_GT(t.height, 1.0f);
            ASSERT_LT(t.height, 12.0f);
        }
    }
}

TEST(ForestTest, NoTreesInHousesOrOnPaths) {
    int villages = 0;
    for (const auto& f : someForests()) {
        if (!f.village.exists) continue;
        ++villages;
        for (const auto& t : f.forest.trees) {
            const glm::vec2 p(t.position.x, t.position.z);
            for (int type : {Village::HOUSE, Village::TOWER, Village::LIGHTHOUSE})
                for (const auto& b : f.village.buildings[type])
                    ASSERT_GT(glm::distance(p, glm::vec2(b.position.x, b.position.z)), 0.5f * std::max(b.size.x, b.size.z) + 2.0f);
            const glm::vec2 uv = (p - glm::vec2(f.village.center.x, f.village.center.z)) / (2.0f * Village::EXTENT) + 0.5f;
            if (uv.x < 0 || uv.y < 0 || uv.x >= 1 || uv.y >= 1) continue;
            const glm::ivec2 texel(uv * (float)Village::GROUND_SIZE);
            ASSERT_LT(f.village.ground[texel.y * Village::GROUND_SIZE + texel.x].b, 60);
        }
    }
    EXPECT_GT(villages, 3);
}

TEST(ForestTest, OpenForestHasRoomForAHorse) {
    size_t all = 0, left = 0;
    for (const auto& f : someForests()) {
        std::vector<glm::vec2> open;
        for (const auto& tile : f.forest.tiles) {
            for (int k = 0; k < Forest::KINDS; ++k) {
                ASSERT_LE(tile.open[k], tile.count[k]);
                for (int i = 0; i < tile.open[k]; ++i) {
                    const auto& t = f.forest.trees[tile.first[k] + i];
                    open.push_back({t.position.x, t.position.z});
                }
            }
        }
        for (size_t i = 0; i < open.size(); ++i)
            for (size_t j = 0; j < i; ++j) ASSERT_GE(glm::distance(open[i], open[j]), Forest::ROOM - 0.01f);
        all += f.forest.trees.size();
        left += open.size();
    }
    std::cout << left << " of " << all << " trees" << std::endl;
    EXPECT_LT(left, all / 2);
    EXPECT_GT(left, all / 20); // but it is still a forest
}

TEST(ForestTest, TilesContainTheirTrees) {
    for (const auto& f : someForests()) {
        const glm::vec2 lo = glm::vec2(f.cell) * Village::CELL, hi = lo + Village::CELL;
        size_t next = 0;
        for (const auto& tile : f.forest.tiles) {
            for (int k = 0; k < Forest::KINDS; ++k) {
                ASSERT_EQ((size_t)tile.first[k], next);
                for (int i = 0; i < tile.count[k]; ++i, ++next) {
                    const auto& t = f.forest.trees[next];
                    for (int axis = 0; axis < 3; ++axis) {
                        ASSERT_GE(t.position[axis], tile.lo[axis]);
                        ASSERT_LE(t.position[axis], tile.hi[axis]);
                    }
                    ASSERT_LE(t.position.y + t.height, tile.hi.y + 0.001f);
                    ASSERT_GE(t.position.x, lo.x);
                    ASSERT_LE(t.position.z, hi.y);
                }
            }
        }
        ASSERT_EQ(next, f.forest.trees.size());
    }
}
