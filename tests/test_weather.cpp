#include <gtest/gtest.h>
#include "weather.h"
#include "lighting.h"

static float sea(glm::vec2){ return 5.0f; }

static void run(Weather& w, float seconds){
    for (int i = 0; i < (int)(seconds * 30.0f); ++i) w.update(1.0f / 30.0f, {0.0f, 0.0f}, {1.0f, 0.0f}, 80.0f, sea);
}

TEST(WeatherTest, StaysDryWhenItDoesNotChange) {
    Weather w(1);
    w.changing = false;
    run(w, 900.0f);
    EXPECT_FLOAT_EQ(w.getStorm(), 0.0f);
    EXPECT_FLOAT_EQ(w.getFlash(), 0.0f);
}

TEST(WeatherTest, ShowersComeAndGo) {
    Weather w(2);
    bool rained = false, dryAgain = false;
    for (int i = 0; i < 700; ++i){
        run(w, 1.0f);
        rained = rained || w.getRain() > 0.2f;
        dryAgain = dryAgain || (rained && w.getStorm() <= 0.0f);
    }
    EXPECT_TRUE(rained);
    EXPECT_TRUE(dryAgain);
}

TEST(WeatherTest, FirstItGetsDarkThenItRains) {
    Weather w(3);
    w.changing = false;
    w.toggle();
    run(w, 4.0f);
    EXPECT_GT(w.getStorm(), 0.2f);
    EXPECT_FLOAT_EQ(w.getRain(), 0.0f);
    run(w, 14.0f);
    EXPECT_FLOAT_EQ(w.getRain(), Weather::USUAL);
    w.toggle();
    run(w, 25.0f);
    EXPECT_FLOAT_EQ(w.getStorm(), 0.0f);
}

TEST(WeatherTest, SliderWorksAtOnce) {
    Weather w(6);
    for (float rain : {0.2f, 0.9f, 0.5f, 0.0f}){
        w.set(rain);
        run(w, 3.0f);
        EXPECT_NEAR(w.getRain(), rain, 0.01f);
    }
}

TEST(WeatherTest, DriesSlowly) {
    Weather w(7);
    w.changing = false;
    w.set(1.0f);
    run(w, 10.0f);
    EXPECT_FLOAT_EQ(w.getWetness(), 1.0f);
    w.set(0.0f);
    run(w, 20.0f);
    EXPECT_GT(w.getWetness(), 0.5f);
    run(w, 80.0f);
    EXPECT_FLOAT_EQ(w.getWetness(), 0.0f);
}

TEST(WeatherTest, LightningButNotInADrizzle) {
    Weather light(4), strong(4), off(4);
    for (Weather* w : {&light, &strong, &off}) w->changing = false;
    light.wanted = 0.15f;
    strong.wanted = off.wanted = Weather::USUAL;
    off.lightning = false;
    int flashes[3] = {}, i = 0;
    for (Weather* w : {&light, &strong, &off}){
        for (int k = 0; k < 120 * 30; ++k){
            w->update(1.0f / 30.0f, {0.0f, 0.0f}, {1.0f, 0.0f}, 80.0f, sea);
            flashes[i] += w->getFlash() > 0.0f;
            EXPECT_LE(w->getFlash(), 1.0f);
        }
        ++i;
    }
    EXPECT_EQ(flashes[0], 0);
    EXPECT_GT(flashes[1], 0);
    EXPECT_EQ(flashes[2], 0);
}

TEST(WeatherTest, ThunderComesLaterAndOnce) {
    Weather w(5);
    w.changing = false;
    w.strike({0.0f, 0.0f}, {1.0f, 0.0f}, 80.0f, sea, true);
    const glm::vec3 p = w.getStrikePos();
    const float delay = glm::length(glm::vec2(p.x, p.z)) / Weather::SOUND_SPEED;
    Weather::Thunder thunder;
    run(w, delay - 0.2f);
    EXPECT_FALSE(w.hear(thunder));
    run(w, 0.4f);
    EXPECT_TRUE(w.hear(thunder));
    EXPECT_GT(thunder.volume, 0.3f);
    EXPECT_FALSE(w.hear(thunder));
}

TEST(WeatherTest, BoltReachesTheGround) {
    for (unsigned int seed = 0; seed < 50; ++seed){
        Weather w(seed);
        w.strike({100.0f, 50.0f}, {0.0f, 1.0f}, 80.0f, sea, true);
        const std::vector<Weather::Segment>& bolt = w.getBolt();
        ASSERT_LE((int)bolt.size(), Weather::MAX_SEGMENTS);
        EXPECT_EQ(glm::vec3(bolt[0].a), w.getStrikePos());
        EXPECT_NEAR(bolt[15].b.y, 5.0f, 0.01f);
        w.strike({100.0f, 50.0f}, {0.0f, 1.0f}, 80.0f, sea, false);
        EXPECT_TRUE(w.getBolt().empty());
    }
}

TEST(WeatherTest, StormIsDarkerAndChangesNothingWithoutIt) {
    Lighting before = Lighting::at(glm::radians(90.0f)), dry = before, wet = before;
    dry.addStorm(0.0f, 0.0f);
    wet.addStorm(1.0f, 1.0f);
    EXPECT_NEAR(dry.skyHorizon.g, before.skyHorizon.g, 1e-6f);
    EXPECT_NEAR(dry.sunColor.g, before.sunColor.g, 1e-6f);
    EXPECT_LT(wet.skyHorizon.g, before.skyHorizon.g);
    EXPECT_LT(wet.sunColor.g, before.sunColor.g * 0.2f);
}

TEST(WeatherTest, ItOnlyRainsBelowTheClouds) {
    const float bottom = 160.0f, top = 240.0f;
    EXPECT_FLOAT_EQ(Weather::rainAt(20.0f, bottom), 1.0f);
    EXPECT_FLOAT_EQ(Weather::rainAt(bottom + 15.0f, bottom), 0.0f);
    EXPECT_FLOAT_EQ(Weather::aboveClouds(bottom, bottom, top), 0.0f);
    EXPECT_FLOAT_EQ(Weather::aboveClouds(top, bottom, top), 1.0f);

    // above them the sun shines as if there was no storm, but the clouds and the waves still know about it
    const Lighting before = Lighting::at(glm::radians(90.0f));
    Lighting above = before;
    above.addStorm(1.0f, 0.0f, 1.0f);
    EXPECT_NEAR(above.skyHorizon.g, before.skyHorizon.g, 1e-6f);
    EXPECT_NEAR(above.sunColor.g, before.sunColor.g, 1e-6f);
    EXPECT_FLOAT_EQ(above.storm, 1.0f);
}
