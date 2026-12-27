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

TEST(WinterTest, SnowInsteadOfRainAndNoLightning) {
    Lighting summer = Lighting::at(glm::radians(90.0f)), winter = Lighting::at(glm::radians(90.0f), 1.0f);
    const float before = winter.skyHorizon.g;
    summer.addStorm(1.0f, 0.8f);
    winter.addStorm(1.0f, 0.8f);
    EXPECT_FLOAT_EQ(summer.rain, 0.8f);
    EXPECT_FLOAT_EQ(summer.snowfall, 0.0f);
    EXPECT_FLOAT_EQ(winter.rain, 0.0f);
    EXPECT_FLOAT_EQ(winter.snowfall, 0.8f);
    EXPECT_GT(winter.skyHorizon.g / before, summer.skyHorizon.g / Lighting::at(glm::radians(90.0f)).skyHorizon.g);

    Weather w(7);
    w.winter = 1.0f;
    w.changing = false;
    w.set(1.0f);
    for (int i = 0; i < 60 * 120; ++i){
        w.update(1.0f / 60.0f, glm::vec2(0.0f), {0.0f, 1.0f}, 80.0f, [](glm::vec2){ return 5.0f; });
        ASSERT_FLOAT_EQ(w.getFlash(), 0.0f);
    }
    EXPECT_FLOAT_EQ(w.getRain(), 1.0f);
    EXPECT_FLOAT_EQ(w.getWetness(), 0.0f);
}

TEST(WinterTest, SnowComesDownFromTheMountains) {
    // in the summer it is where it has always been
    for (float h = 0.0f; h < 90.0f; h += 1.0f) EXPECT_NEAR(Weather::snowCover(h, 0.0f), glm::smoothstep(50.0f, 66.0f, h), 1e-6f);
    EXPECT_FLOAT_EQ(Weather::snowCover(0.0f, 1.0f), 1.0f);
    for (float h : {2.0f, 20.0f, 45.0f}){
        float last = 0.0f;
        for (float winter = 0.0f; winter <= 1.0f; winter += 0.02f){
            const float now = Weather::snowCover(h, winter);
            EXPECT_GE(now, last - 1e-6f);
            EXPECT_GE(Weather::snowCover(h + 5.0f, winter), now);
            last = now;
        }
    }
}

TEST(WinterTest, ComesAndGoesWithTheKey) {
    Weather w(7);
    w.changing = false;
    const auto wait = [&w](float seconds){
        for (float t = 0.0f; t < seconds; t += 0.05f){
            const float before = w.winter;
            w.update(0.05f, {0.0f, 0.0f}, {1.0f, 0.0f}, 100.0f, [](glm::vec2){ return 0.0f; });
            EXPECT_LT(std::fabs(w.winter - before), 0.01f);
        }
    };
    wait(1.0f);
    EXPECT_FLOAT_EQ(w.winter, 0.0f);
    w.toggleWinter();
    wait(Weather::WINTER_TIME + 0.2f);
    EXPECT_FLOAT_EQ(w.winter, 1.0f);
    w.toggleWinter();
    wait(1.0f);
    w.toggleWinter(); // changed the mind on the way
    wait(2.0f);
    EXPECT_FLOAT_EQ(w.winter, 1.0f);
    w.toggleWinter();
    wait(1.0f);
    w.setWinter(0.4f); // the slider wins
    wait(1.0f);
    EXPECT_FLOAT_EQ(w.winter, 0.4f);
}

TEST(WinterTest, TheSunStaysLowInTheSameDirection) {
    Lighting last = Lighting::at(0.0f, 1.0f);
    for (int i = 0; i <= 720; ++i){
        const float phase = glm::radians(i * 0.5f);
        const Lighting summer = Lighting::at(phase), winter = Lighting::at(phase, 1.0f);
        EXPECT_NEAR(glm::length(winter.sunPosition), 1.0f, 1e-4f);
        const glm::vec2 a(summer.sunPosition.x, summer.sunPosition.z), b(winter.sunPosition.x, winter.sunPosition.z);
        EXPECT_GT(glm::dot(glm::normalize(a), glm::normalize(b)), 0.99999f);
        if (summer.sunPosition.y > 0.0f) EXPECT_LT(winter.sunPosition.y, summer.sunPosition.y);
        else EXPECT_NEAR(winter.sunPosition.y, summer.sunPosition.y, 1e-5f);
        // no jumps at sunrise and sunset
        EXPECT_LT(glm::distance(winter.skyHorizon, last.skyHorizon), 0.03f) << i;
        last = winter;
        float weights[SunPath::HORIZONS], sum = 0.0f;
        winter.horizonWeights(weights);
        for (float w : weights) sum += w;
        EXPECT_NEAR(sum, 1.0f, 1e-3f);
    }
}
