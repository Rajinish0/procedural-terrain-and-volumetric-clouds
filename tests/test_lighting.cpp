#include <gtest/gtest.h>
#include "lighting.h"
#include "endless_terrain.h"

static float brightness(glm::vec3 color) {
    return glm::dot(color, glm::vec3(0.2126f, 0.7152f, 0.0722f));
}

static float phaseAt(float hours) {
    DayCycle clock;
    clock.setHours(hours);
    return clock.getPhase();
}

TEST(SunPathTest, StartsWhereTheSunHasAlwaysBeen) {
    glm::vec3 sun = SunPath::direction(SunPath::startPhase());
    EXPECT_NEAR(glm::length(sun - REngine::SUN_DIRECTION), 0.0f, 0.001f);
}

TEST(SunPathTest, RisesCulminatesAndSets) {
    EXPECT_NEAR(SunPath::direction(phaseAt(6.0f)).y, 0.0f, 0.001f);
    EXPECT_NEAR(SunPath::direction(phaseAt(12.0f)).y, std::sin(glm::radians(SunPath::MAX_ELEVATION)), 0.001f);
    EXPECT_NEAR(SunPath::direction(phaseAt(18.0f)).y, 0.0f, 0.001f);
    EXPECT_LT(SunPath::direction(phaseAt(0.0f)).y, -0.7f);
    for (float h = 0.0f; h < 24.0f; h += 0.5f)
        EXPECT_NEAR(glm::length(SunPath::direction(phaseAt(h))), 1.0f, 0.001f);
}

// otherwise the terrain would look for the horizon in the wrong direction
TEST(SunPathTest, CompassMatchesTheDirection) {
    for (float h = 6.5f; h < 18.0f; h += 0.5f) {
        float phase = phaseAt(h);
        glm::vec3 sun = SunPath::direction(phase);
        glm::vec2 expected = glm::normalize(glm::vec2(sun.x, sun.z));
        EXPECT_GT(glm::dot(SunPath::compassDirection(SunPath::compassAngle(phase)), expected), 0.9999f) << h;
    }
}

TEST(LightingTest, StartLooksLikeTheDefault) {
    Lighting day, start = Lighting::at(SunPath::startPhase());
    EXPECT_NEAR(glm::length(start.sunColor - day.sunColor), 0.0f, 0.01f);
    EXPECT_NEAR(glm::length(start.skyAmbient - day.skyAmbient), 0.0f, 0.01f);
    EXPECT_NEAR(glm::length(start.skyHorizon - day.skyHorizon), 0.0f, 0.01f);
    EXPECT_EQ(start.night, 0.0f);
}

TEST(LightingTest, NeverJumps) {
    const int STEPS = 7200;
    Lighting last = Lighting::at(0.0f);
    for (int i = 1; i <= STEPS; ++i) {
        Lighting now = Lighting::at(glm::two_pi<float>() * i / STEPS);
        ASSERT_LT(glm::length(now.sunColor - last.sunColor), 0.05f) << i;
        ASSERT_LT(glm::length(now.skyHorizon - last.skyHorizon), 0.01f) << i;
        ASSERT_LT(glm::length(now.twilight - last.twilight), 0.01f) << i;
        // the light may only change from the sun to the moon while it is off
        if (glm::dot(now.direction, last.direction) < 0.99f) {
            ASSERT_LT(now.strength, 0.001f) << i;
            ASSERT_LT(last.strength, 0.001f) << i;
        }
        // nothing is lit from below
        if (now.strength > 0.0f) {
            ASSERT_GT(now.direction.y, 0.0f) << i;
        }
        last = now;
    }
}

TEST(LightingTest, TheSunsetIsRedderThanTheSunrise) {
    for (float h : {0.0f, 0.4f, 0.8f}) {
        const Lighting morning = Lighting::at(phaseAt(6.0f + h)), evening = Lighting::at(phaseAt(18.0f - h));
        EXPECT_GT(evening.sunDisc.r / evening.sunDisc.g, 1.15f * morning.sunDisc.r / morning.sunDisc.g) << h;
        EXPECT_GT(evening.skyHorizon.r / evening.skyHorizon.g, 1.05f * morning.skyHorizon.r / morning.skyHorizon.g) << h;
    }
}

TEST(LightingTest, NightIsDarkButNotBlack) {
    Lighting noon = Lighting::at(phaseAt(12.0f)), midnight = Lighting::at(phaseAt(0.0f));
    EXPECT_LT(brightness(midnight.sunColor), brightness(noon.sunColor) * 0.3f);
    EXPECT_GT(brightness(midnight.sunColor), 0.2f); // the moon
    EXPECT_EQ(midnight.night, 1.0f);
}

TEST(LightingTest, HorizonWeightsAddUpToOne) {
    for (float h = 0.0f; h < 24.0f; h += 0.25f) {
        float weights[SunPath::HORIZONS], sum = 0.0f;
        Lighting::at(phaseAt(h)).horizonWeights(weights);
        for (float w : weights) sum += w;
        EXPECT_NEAR(sum, 1.0f, 0.001f) << h;
    }
}

TEST(LightingTest, FogIsThickestInTheMorning) {
    auto mistAt = [](float hours){ DayCycle clock; clock.setHours(hours); return Lighting::mist(clock.getPhase()); };
    for (float hours = 0.0f; hours < 24.0f; hours += 0.25f){
        EXPECT_GE(mistAt(hours), 0.5f);
        EXPECT_LE(mistAt(hours), 1.0f);
        EXPECT_NEAR(mistAt(hours), mistAt(std::fmod(hours + 0.05f, 24.0f)), 0.02f) << "jump at " << hours;
    }
    EXPECT_GT(mistAt(7.0f), 0.95f);
    EXPECT_GT(mistAt(7.0f), mistAt(3.0f));
    EXPECT_GT(mistAt(3.0f), mistAt(12.0f));
}

TEST(DayCycleTest, ADayTakesAsLongAsItShould) {
    DayCycle clock;
    clock.minutesPerDay = 2.0f;
    clock.setHours(10.0f);
    for (int i = 0; i < 600; ++i) clock.update(0.1f); // one minute
    EXPECT_NEAR(clock.getHours(), 22.0f, 0.05f);

    clock.running = false;
    clock.update(0.1f);
    EXPECT_NEAR(clock.getHours(), 22.0f, 0.05f);
}

TEST(DayCycleTest, SkipsToNightAndBackToDay) {
    DayCycle clock;
    clock.running = false;
    for (bool day : {false, true, false}) {
        clock.skipAhead();
        int frames = 0;
        for (float last = -1.0f; last != clock.getPhase() && frames < 3600; ++frames) {
            last = clock.getPhase();
            clock.update(1.0f / 60.0f);
        }
        EXPECT_LT(frames, 20 * 60); // not longer than 20 seconds
        RecordProperty(day ? "secondsToDay" : "secondsToNight", frames / 60);
        EXPECT_EQ(clock.isDay(), day);
        EXPECT_GT(std::fabs(SunPath::direction(clock.getPhase()).y), 0.4f);
    }
}

TEST(DayCycleTest, SkippingLeavesTimeForTheSunset) {
    DayCycle clock;
    clock.running = false;
    clock.skipAhead();
    float sunset = 0.0f;
    for (int i = 0; i < 20 * 60; ++i) {
        clock.update(1.0f / 60.0f);
        float elevation = glm::degrees(std::asin(SunPath::direction(clock.getPhase()).y));
        if (elevation > -9.0f && elevation < 14.0f) sunset += 1.0f / 60.0f;
    }
    EXPECT_GT(sunset, 5.0f);
}

// compares the stored horizons with marching directly towards the sun
TEST(TerrainGenerationTest, HorizonsGiveTheRightShadows) {
    const glm::vec2 center(480.0f, -960.0f);
    const float unit = SCALE / chunkSize;
    auto chunk = generateChunkData(SIZE, center);
    ASSERT_EQ(chunk.horizons.size(), 3 * LIGHT_SIZE * LIGHT_SIZE);
    Perlin2d perlin(256, 8);
    auto height = [&](glm::vec2 world) {
        return perlin.terrainHeight(world.x / 200.0f, world.y / 200.0f, 4) * REngine::MAX_TERRAIN_HEIGHT;
    };

    int wrong = 0, total = 0, shadows = 0;
    for (float hours : {7.5f, 9.0f, 15.3f, 16.8f}) {
        Lighting light = Lighting::at(phaseAt(hours));
        float weights[SunPath::HORIZONS];
        light.horizonWeights(weights);
        glm::vec2 toSun = glm::normalize(glm::vec2(light.direction.x, light.direction.z));
        float slope = light.direction.y / glm::length(glm::vec2(light.direction.x, light.direction.z));

        for (int i = 0; i < LIGHT_SIZE; i += 3) {
            for (int j = 0; j < LIGHT_SIZE; j += 3) {
                glm::vec2 cell((float)j / (LIGHT_SIZE - 1) - 0.5f, 0.5f - (float)i / (LIGHT_SIZE - 1));
                glm::vec2 world = (center + cell * (float)chunkSize) * unit;
                float h = height(world) + 1.0f, highest = -1.0f;
                for (float t = 4.0f; t < 260.0f; t += 1.5f)
                    highest = std::max(highest, (height(world + toSun * t) - h) / t);

                float horizon = 0.0f;
                for (int k = 0; k < SunPath::HORIZONS; ++k)
                    horizon += weights[k] * chunk.horizons[(k / 4) * LIGHT_SIZE * LIGHT_SIZE + i * LIGHT_SIZE + j][k % 4] / 255.0f;
                bool dark = std::tan(horizon * glm::half_pi<float>()) > slope;
                wrong += dark != (highest > slope);
                shadows += highest > slope;
                ++total;
            }
        }
    }
    EXPECT_GT(shadows, total / 20); // there is something to test
    EXPECT_LT(wrong, total / 12);
}
