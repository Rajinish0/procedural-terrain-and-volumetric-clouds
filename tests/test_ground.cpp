#include <gtest/gtest.h>
#include <cstring>
#include "endless_terrain.h"
#include "grass.h"
#include "ground.h"
#include "rocks.h"

static const float WATER = 5.0f;

TEST(GroundTest, PicturesAreBalancedAndRepeatWithoutASeam) {
    const int N = Ground::SIZE;
    for (int layer = 0; layer < Ground::LAYERS; ++layer) {
        const auto p = Ground::paint(layer);
        ASSERT_EQ(p.size(), (size_t)N * N);
        double bright = 0.0, slope = 0.0, seam = 0.0, inside = 0.0;
        for (int y = 0; y < N; ++y) {
            for (int x = 0; x < N; ++x) {
                const auto& t = p[y * N + x];
                bright += t.r;
                slope += t.b + t.a;
            }
            // the last column has to fit to the first one like any other two
            seam += std::abs(p[y * N].r - p[y * N + N - 1].r) + std::abs(p[y].r - p[(N - 1) * N + y].r);
            inside += std::abs(p[y * N + 200].r - p[y * N + 199].r) + std::abs(p[200 * N + y].r - p[199 * N + y].r);
        }
        // the shaders multiply with twice the brightness, that must not change how bright the ground is
        EXPECT_NEAR(bright / (N * N), 127.5, 5.0) << layer;
        EXPECT_NEAR(slope / (2.0 * N * N), 127.5, 3.0) << layer;
        EXPECT_LT(seam, inside * 1.6) << layer;
    }
}

struct ScatteredCell {
    glm::ivec2 cell;
    Village village;
    Boulders boulders;
};

static const std::vector<ScatteredCell>& someBoulders() {
    static const std::vector<ScatteredCell> cells = [] {
        std::vector<ScatteredCell> v;
        for (int x = -2; x < 2; ++x)
            for (int y = -2; y < 2; ++y) {
                const Village village = Village::generate({x, y}, WATER);
                v.push_back({{x, y}, village, Boulders::scatter({x, y}, WATER, village)});
            }
        return v;
    }();
    return cells;
}

TEST(BouldersTest, ThereAreSomeButNotTooMany) {
    size_t all = 0;
    for (const auto& c : someBoulders()) {
        EXPECT_LT(c.boulders.rocks.size(), 2500u); // the frame rate
        all += c.boulders.rocks.size();
    }
    EXPECT_GT(all, someBoulders().size() * 30);
}

TEST(BouldersTest, AreTheSameEveryTime) {
    const auto& c = someBoulders()[5];
    const Boulders again = Boulders::scatter(c.cell, WATER, c.village);
    ASSERT_EQ(again.rocks.size(), c.boulders.rocks.size());
    ASSERT_FALSE(again.rocks.empty());
    EXPECT_EQ(std::memcmp(again.rocks.data(), c.boulders.rocks.data(), again.rocks.size() * sizeof(Boulders::Rock)), 0);
}

TEST(BouldersTest, LieOnTheGroundAndOutOfTheWay) {
    for (const auto& c : someBoulders()) {
        for (const auto& r : c.boulders.rocks) {
            const glm::vec2 p(r.position.x, r.position.z);
            const float ground = Village::height(p);
            ASSERT_LT(std::fabs(r.position.y - ground), r.size * 0.5f);
            ASSERT_GT(ground, WATER - Boat::DRAFT); // a boat can't get there anyway
            ASSERT_GT(c.village.toHouse(p), r.size);
            ASSERT_FALSE(c.village.isPath(p));
            ASSERT_LT(r.size, 3.1f);
        }
    }
}

TEST(BouldersTest, TilesHoldTheBigOnesFirst) {
    for (const auto& c : someBoulders()) {
        int next = 0;
        for (const auto& tile : c.boulders.tiles) {
            ASSERT_EQ(tile.first, next);
            next += tile.count;
            for (int i = tile.first; i < next; ++i) {
                const auto& r = c.boulders.rocks[i];
                if (i > tile.first) ASSERT_LE(r.size, c.boulders.rocks[i - 1].size);
                ASSERT_TRUE(glm::all(glm::lessThanEqual(tile.lo, r.position)) && glm::all(glm::greaterThanEqual(tile.hi, r.position)));
            }
        }
        ASSERT_EQ(next, (int)c.boulders.rocks.size());
    }
}

TEST(BouldersTest, ModelsAreClosedAndLookOutwards) {
    for (int shape = 0; shape < Rocks::SHAPES; ++shape) {
        size_t last = 0;
        for (int detail = 1; detail <= Rocks::DETAILS; ++detail) {
            const auto mesh = Boulders::build(shape, detail);
            EXPECT_EQ(mesh.size(), (size_t)24 << (2 * detail));
            EXPECT_GT(mesh.size(), last);
            last = mesh.size();
            glm::vec3 area(0.0f);
            for (size_t i = 0; i < mesh.size(); i += 3) {
                area += glm::cross(mesh[i + 1].position - mesh[i].position, mesh[i + 2].position - mesh[i].position);
                for (int k = 0; k < 3; ++k) {
                    const auto& v = mesh[i + k];
                    ASSERT_GT(glm::dot(v.normal, glm::normalize(v.position)), 0.2f);
                    ASSERT_GT(glm::length(v.position), 0.3f);
                    ASSERT_LT(glm::length(v.position), 1.45f);
                }
            }
            EXPECT_LT(glm::length(area), 1e-3f); // of a closed surface it is zero
        }
    }
}

TEST(GrassTest, GetsThinnerWithTheDistance) {
    EXPECT_FLOAT_EQ(Grass::left(0.0f), 1.0f);
    for (float d = 0.0f; d < Grass::RADIUS; d += 1.0f) EXPECT_GE(Grass::left(d), Grass::left(d + 1.0f));
    EXPECT_GT(Grass::left(Grass::RADIUS), 0.1f);
    // the grass follows the finest mesh of the terrain, on a coarser one it would float
    EXPECT_GT(LOD_DISTANCES[0], Grass::RADIUS);
}
