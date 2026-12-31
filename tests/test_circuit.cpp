#include <gtest/gtest.h>
#include "circuit.h"
#include "homestead.h"
#include "race.h"
#include "track.h"
#include <cmath>

namespace {
    constexpr float WATER = 5.0f;
    glm::vec2 flat(glm::vec3 v){ return {v.x, v.z}; }
    std::shared_ptr<const Circuit> first(){ return Circuit::get({0, 0}, WATER); } // the one near the start of the game
}

TEST(CircuitTest, ThereIsOneNearTheStart){
    const auto c = first();
    ASSERT_TRUE(c->exists());
    EXPECT_GE(c->length, Circuit::SHORTEST);
    EXPECT_LE(c->length, Circuit::LONGEST);
    EXPECT_LT(glm::distance(flat(c->points[0].position), glm::vec2(153.0f, -385.0f)), 700.0f);
}

TEST(CircuitTest, IsAClosedLoopWithEqualSteps){
    const auto c = first();
    const size_t n = c->points.size();
    for (size_t i = 0; i < n; ++i){
        const float step = glm::distance(flat(c->points[i].position), flat(c->points[(i + 1) % n].position));
        EXPECT_GT(step, 0.8f * Circuit::STEP);
        EXPECT_LT(step, 1.2f * Circuit::STEP);
        EXPECT_LE(std::fabs(c->points[i].curve), 1.0f / Circuit::HAIRPIN);
    }
}

TEST(CircuitTest, StaysOnDryLandAwayFromEverythingElse){
    const auto c = first();
    for (const Circuit::Point& p : c->points){
        const glm::vec2 at = flat(p.position);
        EXPECT_GT(p.position.y, WATER + 0.5f);
        EXPECT_NEAR(p.position.y, Village::height(at), 0.05f);
        EXPECT_TRUE(Homestead::isFree(at, Circuit::HALF));
        for (const auto& rails : Stretch::around(glm::ivec2(glm::floor(at / Village::CELL)), 0.0f, WATER)) EXPECT_GT(rails->distanceTo(at), Circuit::HALF + 2.0f);
    }
}

TEST(CircuitTest, FindsThePlaceOnTheTrack){
    const auto c = first();
    const Circuit::Point p = c->at(100.0f);
    const glm::vec2 right(-p.along.y, p.along.x);
    float along, aside;
    EXPECT_NEAR(c->distanceTo(flat(p.position) + right * 3.0f, 40.0f, &along, &aside), 3.0f, 0.2f);
    EXPECT_NEAR(along, 100.0f, 1.0f);
    EXPECT_NEAR(aside, 3.0f, 0.2f);
    EXPECT_NEAR(glm::distance(c->at(-10.0f).position, c->at(c->length - 10.0f).position), 0.0f, 0.05f);
}

TEST(CircuitTest, TheCellsAroundKnowIt){
    const auto c = first();
    const glm::ivec2 cell(glm::floor(flat(c->points[0].position) / Village::CELL));
    EXPECT_EQ(Circuit::around(cell, 5.0f, WATER), c);
}

TEST(CircuitTest, TheMaskIsTheDistanceToTheTrack){
    const auto c = first();
    glm::vec2 corner;
    float size;
    const std::vector<glm::u16> mask = Race::paintMask(*c, corner, size);
    ASSERT_EQ(mask.size(), (size_t)Race::MASK * Race::MASK);
    for (int i = 0; i < Race::MASK * Race::MASK; i += 977){
        const glm::vec2 p = corner + (glm::vec2(i % Race::MASK, i / Race::MASK) + 0.5f) * size / (float)Race::MASK;
        EXPECT_NEAR(mask[i] / 65535.0f * Race::SPREAD, std::min(c->distanceTo(p, 40.0f), Race::SPREAD), 0.25f);
    }
}

TEST(CircuitTest, CurvesAreSlowerAndHeBrakesInTime){
    const auto c = first();
    const std::vector<float> v = Race::measureSpeeds(*c);
    ASSERT_EQ(v.size(), c->points.size());
    for (size_t i = 0; i < v.size(); ++i){
        EXPECT_GT(v[i], 5.0f);
        EXPECT_LT(v[i] * v[i] * std::fabs(c->points[i].curve), 7.5f + 45.0f * std::fabs(c->points[i].curve));
        const float next = v[(i + 1) % v.size()];
        EXPECT_LT((v[i] * v[i] - next * next) / (2.0f * Circuit::STEP), 5.5f);
    }
}
