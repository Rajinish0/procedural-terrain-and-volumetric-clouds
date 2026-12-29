#include <gtest/gtest.h>
#include "mountain_shade.h"
#include <glm/gtc/constants.hpp>

// a ridge from north to south that is 100 units high
static float ridge(glm::vec2 p){ return std::abs(p.x) < 30.0f ? 100.0f : 0.0f; }

TEST(MountainShadeTest, TheShadowSinksBehindTheRidge){
    MountainShade shade(ridge);
    shade.update({0.0f, 0.0f}, glm::normalize(glm::vec3(1.0f, 0.2f, 0.0f))); // the sun is in the east
    EXPECT_NEAR(shade.heightAt({-125.0f, 0.0f}), 100.0f - 0.2f * 100.0f, 6.0f);
    EXPECT_NEAR(shade.heightAt({-325.0f, 0.0f}), 100.0f - 0.2f * 300.0f, 6.0f);
    EXPECT_LT(shade.heightAt({200.0f, 0.0f}), 1.0f); // nothing on the side of the sun
    EXPECT_LT(shade.lightAt({-125.0f, 10.0f, 0.0f}), 0.01f);
    EXPECT_GT(shade.lightAt({-125.0f, 120.0f, 0.0f}), 0.99f);
    EXPECT_GT(shade.lightAt({200.0f, 30.0f, 0.0f}), 0.99f);
}

TEST(MountainShadeTest, WorksFromEveryDirection){
    // a single mountain, the shadow lies on the other side of it
    MountainShade shade([](glm::vec2 p){ return std::max(100.0f - glm::length(p) * 0.8f, 0.0f); });
    for (int k = 0; k < 16; ++k){
        const float a = glm::two_pi<float>() * (k + 0.3f) / 16.0f;
        const glm::vec2 d(std::cos(a), std::sin(a));
        shade.update({0.0f, 0.0f}, glm::normalize(glm::vec3(d.x, 0.15f, d.y)));
        EXPECT_GT(shade.heightAt(-d * 250.0f), 35.0f) << k;
        EXPECT_LT(shade.heightAt(d * 250.0f), 5.0f) << k;
    }
}

TEST(MountainShadeTest, StaysInPlaceWhenTheCameraMoves){
    int asked = 0;
    auto ground = [&](glm::vec2 p){ ++asked; return 50.0f + 40.0f * std::sin(p.x * 0.011f) * std::cos(p.y * 0.017f); };
    MountainShade shade(ground);
    const glm::vec3 sun = glm::normalize(glm::vec3(0.6f, 0.5f, -0.5f));
    shade.update({0.0f, 0.0f}, sun);
    EXPECT_EQ(asked, MountainShade::SIZE * MountainShade::SIZE);
    const float before = shade.heightAt({40.0f, -70.0f});
    shade.update({30.0f, 0.0f}, sun);
    EXPECT_EQ(asked, MountainShade::SIZE * (MountainShade::SIZE + 1)); // only one new column
    EXPECT_NEAR(shade.heightAt({40.0f, -70.0f}), before, 0.1f);
}
