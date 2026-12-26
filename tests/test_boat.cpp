#include <gtest/gtest.h>
#include "boat.h"
#include "villages.h"
#include "waves.h"

static constexpr float WATER = 5.0f;

// a place with deep water around it, and further on in the direction of -z
static glm::vec2 openWater(float radius, float ahead = 0.0f){
    auto deep = [](glm::vec2 p){ return Village::height(p, 6) < WATER - 2.0f; };
    for (int i = 0; i < 20000; ++i){
        const glm::vec2 p((i % 141) * 23.0f, (i / 141) * 23.0f);
        bool good = deep(p);
        for (float t = 0.0f; t <= ahead && good; t += 5.0f)
            good = deep(p - glm::vec2(-8.0f, t)) && deep(p - glm::vec2(8.0f, t));
        for (float r = 5.0f; r <= radius && good; r += 7.0f)
            for (int k = 0; k < 16 && good; ++k)
                good = deep(p + r * glm::vec2(std::cos(k * 0.3927f), std::sin(k * 0.3927f)));
        if (good) return p;
    }
    ADD_FAILURE() << "no open water";
    return glm::vec2(0.0f);
}

static void sail(Boat& boat, float seconds, float gas, float wheel = 0.0f, float fps = 60.0f){
    for (int i = 0; i < (int)(seconds * fps + 0.5f); ++i){
        boat.steer(gas, wheel);
        boat.update(1.0f / fps, i / fps);
    }
}

TEST(BoatTest, SpeedsUpAndGlides) {
    Boat boat(WATER);
    boat.place(openWater(10.0f, 130.0f), 0.0f);
    const glm::vec3 start = boat.getPos();
    sail(boat, 7.0f, 1.0f);
    EXPECT_GT(boat.getSpeed(), Boat::MAX_SPEED * 0.85f);
    EXPECT_LT(boat.getSpeed(), Boat::MAX_SPEED * 1.02f);
    EXPECT_LT(boat.getPos().z, start.z - 50.0f); // heading 0 looks towards -z
    EXPECT_NEAR(boat.getPos().x, start.x, 0.1f);
    sail(boat, 3.0f, 0.0f);
    EXPECT_GT(boat.getSpeed(), 3.0f);
    EXPECT_LT(boat.getSpeed(), 11.0f);
}

TEST(BoatTest, TurnsToTheSideOfTheWheel) {
    Boat boat(WATER);
    boat.place(openWater(48.0f), 0.0f);
    sail(boat, 3.0f, 1.0f);
    sail(boat, 2.0f, 1.0f, 1.0f);
    EXPECT_GT(boat.getDirection().x, 0.4f); // right
    const float right = glm::normalize(glm::mat3(boat.getMatrix()) * glm::vec3(1.0f, 0.0f, 0.0f)).y;
    EXPECT_LT(right, -0.02f); // leans into the curve
}

TEST(BoatTest, SailsTheSameAtAnyFrameRate) {
    const glm::vec2 p = openWater(40.0f);
    Boat slow(WATER), fast(WATER);
    slow.place(p, 40.0f);
    fast.place(p, 40.0f);
    sail(slow, 3.0f, 1.0f, 0.5f, 20.0f);
    sail(fast, 3.0f, 1.0f, 0.5f, 120.0f);
    EXPECT_LT(glm::distance(slow.getPos(), fast.getPos()), 0.6f);
}

TEST(BoatTest, StopsAtTheShore) {
    // from open water towards many directions, long enough to reach land
    const glm::vec2 start = openWater(30.0f);
    int landed = 0;
    for (int k = 0; k < 12; ++k){
        Boat boat(WATER);
        boat.place(start, k * 30.0f);
        for (int i = 0; i < 40; ++i){
            sail(boat, 1.0f, 1.0f);
            const glm::vec3 p = boat.getPos();
            ASSERT_LT(Village::height({p.x, p.z}), WATER + 0.1f) << "on land, heading " << k * 30;
            ASSERT_TRUE(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
            if (boat.isAground()){ ++landed; break; }
        }
    }
    EXPECT_GT(landed, 3);
}

TEST(BoatTest, CanLeaveTheShoreAgain) {
    const glm::vec2 start = openWater(30.0f);
    for (int k = 0; k < 12; ++k){
        Boat boat(WATER);
        boat.place(start, k * 30.0f);
        for (int i = 0; i < 2400 && !boat.isAground(); ++i) sail(boat, 1.0f / 60.0f, 1.0f);
        if (!boat.isAground()) continue;
        sail(boat, 2.0f, 1.0f);
        const glm::vec3 stuck = boat.getPos();
        // backwards, or forwards when it lies along the shore
        sail(boat, 6.0f, -1.0f);
        const float back = glm::distance(stuck, boat.getPos());
        sail(boat, 8.0f, 1.0f);
        EXPECT_GT(std::max(back, glm::distance(stuck, boat.getPos())), 10.0f) << "heading " << k * 30;
    }
}

TEST(BoatTest, DoesNotSailThroughAPier) {
    Boat boat(WATER);
    const glm::vec2 p = openWater(10.0f, 60.0f);
    boat.place(p, 0.0f);
    boat.obstacles.push_back({p + glm::vec2(-30.0f, -40.0f), p + glm::vec2(30.0f, -40.0f), 0.85f});
    sail(boat, 10.0f, 1.0f);
    EXPECT_GT(boat.getPos().z, p.y - 40.0f);
}

TEST(BoatTest, TurnsAwayFromAnObstacle) {
    Boat boat(WATER);
    const glm::vec2 p = openWater(10.0f, 60.0f);
    boat.place(p, 0.0f);
    boat.obstacles.push_back({p + glm::vec2(-30.0f, -25.0f), p + glm::vec2(30.0f, -25.0f), 0.85f});
    sail(boat, 5.0f, 1.0f); // straight into it
    sail(boat, 4.0f, 1.0f, 1.0f);
    EXPECT_GT(boat.getDirection().x, 0.7f);
}

TEST(BoatTest, FloatsOnTheWaves) {
    Boat boat(WATER);
    boat.place(openWater(10.0f), 0.0f);
    float lowest = 1e9f, highest = -1e9f;
    for (int i = 0; i < 1200; ++i){
        boat.update(1.0f / 60.0f, i / 60.0f);
        lowest = std::min(lowest, boat.getPos().y);
        highest = std::max(highest, boat.getPos().y);
    }
    EXPECT_GT(highest - lowest, 0.03f);
    EXPECT_NEAR(lowest, WATER, 0.4f);
    EXPECT_NEAR(highest, WATER, 0.4f);
}

TEST(WavesTest, StartAgainWithoutAJump) {
    for (float x = 0.0f; x < 100.0f; x += 7.3f)
        EXPECT_NEAR(Waves::height({x, 3.0f}, 0.0f), Waves::height({x, 3.0f}, 1000.0f), 0.002f);
}
