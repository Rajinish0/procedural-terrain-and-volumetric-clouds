#include <gtest/gtest.h>
#include "buggy.h"
#include <algorithm>
#include <cmath>

namespace {
    constexpr float DT = 1.0f / 60.0f;
    Buggy on(std::function<float(glm::vec2)> ground){
        Buggy car(5.0f, std::move(ground));
        car.place({0.0f, 0.0f}, 0.0f);
        return car;
    }
    void drive(Buggy& car, float seconds, float gas, float wheel, bool handbrake = false){
        for (float t = 0.0f; t < seconds; t += DT){ car.steer(gas, wheel, handbrake); car.update(DT); }
    }
    float level(glm::vec2){ return 10.0f; }
}

TEST(BuggyTest, StandsStillOnItsWheels){
    Buggy car = on(level);
    drive(car, 3.0f, 0.0f, 0.0f);
    EXPECT_EQ(car.getTouching(), 4);
    EXPECT_NEAR(car.getPos().y, 10.65f, 0.12f);
    EXPECT_NEAR(glm::length(car.getVelocity()), 0.0f, 0.05f);
    EXPECT_NEAR(car.getUp().y, 1.0f, 0.01f);
}

TEST(BuggyTest, AcceleratesAndBrakes){
    Buggy car = on(level);
    drive(car, 12.0f, 1.0f, 0.0f);
    EXPECT_GT(car.getSpeed(), 20.0f);
    EXPECT_LT(car.getSpeed(), Buggy::MAX_SPEED + 1.0f);
    EXPECT_NEAR(car.getPos().x, 0.0f, 0.5f);
    EXPECT_LT(car.getPos().z, -100.0f);
    drive(car, 3.5f, -1.0f, 0.0f);
    EXPECT_LT(car.getSpeed(), 1.0f);
}

TEST(BuggyTest, SteersToBothSidesTheSame){
    Buggy right = on(level), left = on(level);
    drive(right, 3.0f, 0.6f, 0.5f);
    drive(left, 3.0f, 0.6f, -0.5f);
    EXPECT_GT(right.getPos().x, 1.0f);
    EXPECT_NEAR(right.getPos().x, -left.getPos().x, 0.3f);
    EXPECT_NEAR(right.getPos().z, left.getPos().z, 0.3f);
}

TEST(BuggyTest, StaysUprightInAFastTurn){
    Buggy car = on(level);
    drive(car, 6.0f, 1.0f, 0.0f);
    float lowest = 1.0f;
    for (int i = 0; i < 300; ++i){ car.steer(1.0f, 1.0f); car.update(DT); lowest = std::min(lowest, car.getUp().y); }
    EXPECT_GT(lowest, 0.85f);
}

TEST(BuggyTest, DoesNotRollDownASlope){
    Buggy car = on([](glm::vec2 p){ return 50.0f + 0.3f * p.y; });
    drive(car, 4.0f, 0.0f, 0.0f);
    EXPECT_LT(glm::length(glm::vec2(car.getPos().x, car.getPos().z)), 1.0f);
}

TEST(BuggyTest, JumpsAndLandsOnItsWheels){
    Buggy car = on([](glm::vec2 p){ return p.y > -60.0f || p.y < -72.0f ? 10.0f : 10.0f + 0.30f * (-60.0f - p.y); });
    bool flew = false;
    for (int i = 0; i < 60 * 10; ++i){ car.steer(car.getPos().z > -90.0f ? 1.0f : 0.0f, 0.0f); car.update(DT); flew |= car.getTouching() == 0; }
    EXPECT_TRUE(flew);
    EXPECT_EQ(car.getTouching(), 4);
    EXPECT_GT(car.getUp().y, 0.95f);
}

TEST(BuggyTest, StopsAtAnObstacle){
    Buggy car = on(level);
    float crash = 0.0f;
    for (int i = 0; i < 60 * 5; ++i){
        car.obstacles = {{{0.0f, -30.0f}, {0.0f, -30.0f}, 0.5f}};
        car.steer(1.0f, 0.0f);
        car.update(DT);
        crash = std::max(crash, car.takeCrash());
        EXPECT_GT(glm::distance(glm::vec2(car.getPos().x, car.getPos().z), glm::vec2(0.0f, -30.0f)), 0.8f);
    }
    EXPECT_GT(crash, 2.5f);
}

TEST(BuggyTest, ComesBackOutOfDeepWater){
    Buggy car = on([](glm::vec2 p){ return p.y < -20.0f ? 1.0f : 8.0f; });
    drive(car, 12.0f, 1.0f, 0.0f);
    drive(car, 5.0f, 0.0f, 0.0f);
    EXPECT_GT(car.getPos().y, 5.0f);
}

TEST(BuggyTest, SnowIsSlippery){
    Buggy dry = on(level), snow = on(level);
    snow.grip = 0.5f;
    for (Buggy* car : {&dry, &snow}){ drive(*car, 5.0f, 1.0f, 0.0f); drive(*car, 1.5f, -1.0f, 0.0f); }
    EXPECT_GT(snow.getSpeed(), dry.getSpeed() + 2.0f);
}

TEST(BuggyTest, TheFrameRateDoesNotMatter){
    Buggy fast = on(level), slow = on(level);
    for (int i = 0; i < 360; ++i){ fast.steer(1.0f, 0.3f); fast.update(1.0f / 120.0f); }
    for (int i = 0; i < 90; ++i){ slow.steer(1.0f, 0.3f); slow.update(1.0f / 30.0f); }
    EXPECT_LT(glm::distance(fast.getPos(), slow.getPos()), 1.0f);
}

TEST(BuggyTest, TheExhaustBangsWhenTheGearChangesAndWithoutGas){
    Buggy car = on(level);
    drive(car, 2.0f, 0.0f, 0.0f);
    EXPECT_FLOAT_EQ(car.takeBang(), 0.0f);
    EXPECT_FLOAT_EQ(car.getFire(), 0.0f);
    int bangs = 0;
    float longest = 0.0f;
    auto listen = [&](float seconds, float gas){
        for (float t = 0.0f; t < seconds; t += DT){ car.steer(gas, 0.0f); car.update(DT); bangs += car.takeBang() > 0.0f; longest = std::max(longest, car.getFire()); }
    };
    listen(10.0f, 1.0f);
    EXPECT_EQ(bangs, 3); // one for every gear
    EXPECT_GT(longest, 0.6f);
    bangs = 0;
    listen(2.0f, 0.0f);
    EXPECT_GE(bangs, 1);
    EXPECT_LE(bangs, 3);
    EXPECT_LT(car.getFire(), 0.01f);
}

TEST(BuggyTest, TheExhaustIsBehindIt){
    Buggy car = on(level);
    const glm::vec3 off = car.getExhaust() - car.getPos();
    EXPECT_GT(off.z, 2.0f); // it looks towards -z
    EXPECT_GT(car.getExhaustWay().z, 0.8f);
}

TEST(BuggyTest, TheGroundIsNotACrash){
    Buggy car = on([](glm::vec2 p){ return p.y > -40.0f ? 10.0f : 7.0f; });
    float crash = 0.0f;
    for (int i = 0; i < 60 * 6; ++i){ car.steer(1.0f, 0.0f); car.update(DT); crash = std::max(crash, car.takeCrash()); }
    EXPECT_FLOAT_EQ(crash, 0.0f);
}
