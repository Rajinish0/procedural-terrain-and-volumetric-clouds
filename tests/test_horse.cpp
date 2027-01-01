#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include <random>
#include <glm/gtc/matrix_transform.hpp>
#include "horse.h"

namespace {
    const char* DIRECTORY = "../models/horse";
    const float WATER = 5.0f;
    using Ground = std::function<float(glm::vec2)>;

    float meadow(glm::vec2){ return 10.0f; }
    float bumpy(glm::vec2 p){ return 10.0f + 0.5f * std::sin(p.x * 0.35f) + 0.4f * std::sin(p.y * 0.27f + 1.0f); }

    void ride(Horse& horse, float seconds, float gas, float wheel = 0.0f, float dt = 1.0f / 60.0f){
        for (float t = 0.0f; t < seconds; t += dt){
            horse.steer(gas, wheel);
            horse.update(dt);
        }
    }
    // keeps that speed
    void cruise(Horse& horse, float speed, float seconds, const std::function<void()>& check = {}){
        for (float t = 0.0f; t < seconds; t += 1.0f / 60.0f){
            horse.steer(horse.getSpeed() < speed ? 1.0f : 0.0f, 0.0f);
            horse.update(1.0f / 60.0f);
            if (check) check();
        }
    }
    int indexOf(const HorseModel::Data& data, const std::string& name){
        for (size_t i = 0; i < data.bones.size(); ++i) if (data.bones[i].name == name) return (int)i;
        return -1;
    }
}

TEST(HorseModel, FileIsComplete){
    const HorseModel::Data data = HorseModel::load(std::string(DIRECTORY) + "/horse.mesh");
    ASSERT_EQ(data.bones.size(), 51u);
    ASSERT_LE((int)data.bones.size(), HorseModel::MAX_BONES);
    ASSERT_GT(data.vertices.size(), 1000u);
    EXPECT_GT(data.horse, 0);
    EXPECT_LT(data.horse, (int)data.indices.size());
    EXPECT_EQ(data.horse % 3, 0);
    for (uint16_t i : data.indices) ASSERT_LT(i, data.vertices.size());
    float lowest = 1.0f, highest = 0.0f;
    for (const HorseModel::Vertex& v : data.vertices){
        ASSERT_EQ(v.weights.x + v.weights.y + v.weights.z + v.weights.w, 255);
        for (int k = 0; k < 4; ++k) ASSERT_LT(v.bones[k], data.bones.size());
        ASSERT_NEAR(glm::length(v.normal), 1.0f, 0.02f);
        lowest = std::min(lowest, v.position.y);
        highest = std::max(highest, v.position.y);
    }
    EXPECT_NEAR(lowest, 0.0f, 0.05f);
    EXPECT_NEAR(highest, 2.5f, 0.3f);
}

TEST(HorseModel, MissingFileIsEmpty){
    EXPECT_TRUE(HorseModel::load("../models/horse/nothing.mesh").bones.empty());
}

TEST(HorsePlace, OnlyWhereItCanRoam){
    auto big = [](glm::vec2 p){ return WATER + 12.0f - 0.05f * glm::length(p); };
    auto island = [](glm::vec2 p){ return WATER + 2.0f - 0.05f * glm::length(p); };              // 40 m to the beach
    auto crater = [](glm::vec2 p){ return WATER + 3.0f + 40.0f * glm::smoothstep(50.0f, 70.0f, glm::length(p)); }; // cliffs around it
    Horse::Cells closed;
    EXPECT_TRUE(Horse(DIRECTORY, WATER, big).canRoam({0, 0}, closed));
    EXPECT_TRUE(closed.empty());
    for (const std::function<float(glm::vec2)>& land : {std::function<float(glm::vec2)>(island), std::function<float(glm::vec2)>(crater)}){
        const Horse horse(DIRECTORY, WATER, land);
        closed.clear();
        EXPECT_TRUE(horse.canStand({0, 0}));
        EXPECT_FALSE(horse.canRoam({0, 0}, closed));
        EXPECT_GT(closed.size(), 50u);
        EXPECT_FALSE(horse.canRoam({12, 6}, closed)); // known by now
    }
    closed.clear();
    EXPECT_TRUE(Horse(DIRECTORY, WATER, crater).canRoam({120, 0}, closed)); // outside of it
}

TEST(HorsePose, SpeedDecidesTheGait){
    Horse horse(DIRECTORY, WATER, meadow);
    horse.place({0, 0}, 0);
    cruise(horse, 1.7f, 4);
    EXPECT_EQ(horse.getPose().getGait(), HorsePose::WALK);
    cruise(horse, 4.0f, 4);
    EXPECT_EQ(horse.getPose().getGait(), HorsePose::TROT);
    cruise(horse, 12.0f, 9);
    EXPECT_EQ(horse.getPose().getGait(), HorsePose::GALLOP);
    ride(horse, 10, 0);
    EXPECT_EQ(horse.getSpeed(), 0.0f);
    EXPECT_EQ(horse.getPose().getGait(), HorsePose::WALK);
}

// what it looks like: the drawn hoof is where it should be, and doesn't slide over the ground
TEST(HorsePose, HoovesStandStill){
    const HorseModel::Data data = HorseModel::load(std::string(DIRECTORY) + "/horse.mesh");
    const char* names[] = {"HindHoofL", "HindHoofR", "FrontHoofL", "FrontHoofR"};
    for (float speed : {1.7f, 4.0f, 12.0f}){
        Horse horse(DIRECTORY, WATER, bumpy);
        horse.ridden = true;
        horse.place({0, 0}, 30);
        cruise(horse, speed, 10);
        glm::vec3 last[4];
        bool stood[4] = {};
        float slid = 0.0f, missed = 0.0f, sum = 0.0f;
        int count = 0, inAir = 0, frames = 0;
        cruise(horse, speed, 6, [&]{
            ++frames;
            int lifted = 0;
            for (int i = 0; i < 4; ++i){
                HorsePose& pose = horse.getPose();
                lifted += pose.isLifted(i);
                const glm::vec3 at = pose.getHoof(i);
                if (!pose.isLifted(i)){
                    if (stood[i]) slid = std::max(slid, glm::distance(at, last[i]));
                    // the toe of the hoof
                    const int b = indexOf(data, names[i]);
                    const glm::vec3 toe = data.bones[b].position * glm::vec3(1, 0, 1) - glm::vec3(0, 0, i < 2 ? 0.12f : 0.10f);
                    const glm::vec3 drawn = HorsePose::getModel(horse.getBody()) * pose.getMatrices()[b] * glm::vec4(toe, 1.0f);
                    const float error = std::fabs(glm::distance(drawn, at) - (i < 2 ? 0.12f : 0.10f));
                    missed = std::max(missed, error);
                    sum += error;
                    ++count;
                }
                stood[i] = !pose.isLifted(i);
                last[i] = at;
            }
            inAir += lifted == 4;
        });
        ASSERT_GT(count, 100);
        EXPECT_LT(slid, 1e-4f) << speed;
        EXPECT_LT(sum / count, 0.03f) << speed;
        EXPECT_LT(missed, 0.20f) << speed;
        if (speed < 2.0f) EXPECT_EQ(inAir, 0);
        if (speed > 10.0f) EXPECT_GT(inAir, frames / 20);
    }
}

TEST(HorsePose, BonesKeepTheirLength){
    const HorseModel::Data data = HorseModel::load(std::string(DIRECTORY) + "/horse.mesh");
    Horse horse(DIRECTORY, WATER, bumpy);
    horse.ridden = true;
    horse.place({0, 0}, 0);
    float worst = 0.0f;
    std::string which;
    auto check = [&]{
        const std::vector<glm::mat4>& m = horse.getPose().getMatrices();
        for (size_t i = 0; i < data.bones.size(); ++i){
            for (int k = 0; k < 4; ++k) for (int j = 0; j < 4; ++j) ASSERT_TRUE(std::isfinite(m[i][k][j]));
            const int parent = data.bones[i].parent;
            const std::string& n = data.bones[i].name;
            if (parent < 0 || n == "Hips" || n.rfind("Scapula", 0) == 0) continue;
            const glm::vec3 a = m[i] * glm::vec4(data.bones[i].position, 1), b = m[parent] * glm::vec4(data.bones[parent].position, 1);
            const float change = std::fabs(glm::distance(a, b) - glm::distance(data.bones[i].position, data.bones[parent].position));
            if (change > worst){ worst = change; which = n; }
        }
    };
    for (float speed : {0.0f, 1.7f, 4.0f, 8.0f, 13.0f}) cruise(horse, speed, 6, check);
    EXPECT_LT(worst, 0.07f) << which;
}

TEST(HorsePose, EveryStepIsHeard){
    Horse horse(DIRECTORY, WATER, meadow);
    horse.place({0, 0}, 0);
    cruise(horse, 1.7f, 5);
    HorsePose::Step step;
    while (horse.getPose().stepped(step));
    int steps = 0;
    cruise(horse, 1.7f, 10, [&]{ while (horse.getPose().stepped(step)){ ++steps; EXPECT_NEAR(step.position.y, 10.0f, 0.01f); EXPECT_GT(step.strength, 0.0f); } });
    EXPECT_NEAR(steps, 38, 5); // four in a bit more than a second
}

// The moment of a step must not depend on when the pictures are drawn, otherwise the rhythm stumbles
TEST(HorsePose, StepsKeepTheRhythm){
    std::vector<double> times[3];
    const float frames[] = {1.0f / 60.0f, 1.0f / 33.0f, 1.0f / 19.0f};
    for (int k = 0; k < 3; ++k){
        Horse horse(DIRECTORY, WATER, meadow);
        horse.ridden = true;
        horse.place({0, 0}, 0);
        double time = 0.0;
        while (time < 24.0){
            time += frames[k];
            horse.steer(1, 0);
            horse.update(frames[k]);
            HorsePose::Step step;
            while (horse.getPose().stepped(step)){
                EXPECT_GE(step.ago, 0.0f);
                EXPECT_LE(step.ago, frames[k] + 1e-4f);
                if (time > 18.0) times[k].push_back(time - step.ago); // at full gallop
            }
        }
        std::sort(times[k].begin(), times[k].end());
    }
    // every fourth step is the same leg again
    for (const auto& t : times){
        ASSERT_GT(t.size(), 30u);
        for (size_t i = 4; i < t.size(); ++i) EXPECT_NEAR(t[i] - t[i - 4], 0.47, 0.015) << i;
    }
}

TEST(HorsePose, StandsWithoutMoving){
    Horse horse(DIRECTORY, WATER, bumpy);
    horse.place({3, 4}, 77);
    HorsePose::Step step;
    ride(horse, 40, 0);
    EXPECT_FALSE(horse.getPose().stepped(step));
    EXPECT_NEAR(horse.getPos().x, 3.0f, 1e-3f);
    EXPECT_NEAR(horse.getPos().z, 4.0f, 1e-3f);
}

TEST(Horse, SpeedsUpAndStops){
    Horse horse(DIRECTORY, WATER, meadow);
    horse.place({0, 0}, 90); // to the east
    ride(horse, 2, 1);
    EXPECT_LT(horse.getSpeed(), 6.5f); // not at once
    ride(horse, 10, 1);
    EXPECT_NEAR(horse.getSpeed(), Horse::MAX_SPEED, 0.2f);
    EXPECT_GT(horse.getPos().x, 50.0f);
    EXPECT_NEAR(horse.getPos().z, 0.0f, 0.5f);
    ride(horse, 3, -1);
    EXPECT_LE(horse.getSpeed(), 0.0f);
    EXPECT_GE(horse.getSpeed(), -1.01f);
}

TEST(Horse, TurnsToTheRightWithD){
    Horse horse(DIRECTORY, WATER, meadow);
    horse.place({0, 0}, 0); // to the north, -z
    ride(horse, 1, 1, 1);
    EXPECT_GT(horse.getPos().x, 0.0f);
    EXPECT_GT(horse.getDirection().x, 0.3f);
}

TEST(Horse, SlowerUphillAndNoCliffs){
    auto slope = [](float s){ return [s](glm::vec2 p){ return 10.0f + std::max(-p.y, 0.0f) * s; }; };
    Horse hill(DIRECTORY, WATER, slope(0.45f));
    hill.place({0, 5}, 0);
    ride(hill, 15, 1);
    EXPECT_GT(hill.getPos().y, 20.0f);
    EXPECT_LT(hill.getSpeed(), 10.0f);
    Horse wall(DIRECTORY, WATER, slope(1.6f));
    wall.place({0, 5}, 0);
    ride(wall, 15, 1);
    EXPECT_LT(wall.getPos().y, 12.0f);
    // and it doesn't jump down
    Horse edge(DIRECTORY, WATER, [](glm::vec2 p){ return 40.0f - glm::clamp((-p.y - 20.0f) * 3.0f, 0.0f, 25.0f); });
    edge.place({0, 5}, 0);
    ride(edge, 15, 1);
    EXPECT_GT(edge.getPos().y, 35.0f);
}

TEST(Horse, WadesButDoesNotSwim){
    Horse horse(DIRECTORY, WATER, [](glm::vec2 p){ return 6.0f + p.y * 0.08f; }); // down into the sea
    horse.place({0, 0}, 0);
    float deepest = 0.0f;
    for (int i = 0; i < 40 * 60; ++i){
        horse.steer(1, 0);
        horse.update(1 / 60.0f);
        deepest = std::max(deepest, horse.getWading());
    }
    EXPECT_GT(deepest, 0.5f);
    EXPECT_LT(deepest, Horse::DEEPEST + 0.1f);
    // it comes out again
    ride(horse, 4, 1, 1);
    ride(horse, 30, 1);
    EXPECT_LT(horse.getWading(), 0.95f);
}

// Nobody presses a key: the lips are in the water, wherever it stands
TEST(Horse, DrinksWhenItStandsAtTheWater){
    for (float steep : {0.06f, 0.12f, 0.22f}) for (float deep : {-0.25f, -0.10f, 0.08f, 0.20f, 0.45f, 0.75f}) for (float waves : {0.0f, 1.0f}){
        auto beach = [&](glm::vec2 p){ return WATER - deep + p.y * steep; }; // down to the north
        Horse horse(DIRECTORY, WATER, beach);
        horse.ridden = true;
        horse.waveStrength = waves;
        horse.place({0, 0}, 0);
        HorsePose& pose = horse.getPose();
        bool goesUp = false;
        int gulps = 0, frames = 0;
        float worst = 0.0f, last = 0.0f;
        for (int i = 0; i < 12 * 60; ++i){
            horse.update(1 / 60.0f);
            EXPECT_LT(std::fabs(pose.getDrinking() - last), 0.03f);
            // it never stops half way down
            if (pose.getDrinking() < last && last < 1.0f && !goesUp) FAIL() << steep << " " << deep << " " << waves << " at " << last;
            goesUp = pose.getDrinking() < last;
            last = pose.getDrinking();
            gulps += pose.gulped();
            if (last < 1.0f) continue;
            ++frames;
            const glm::vec3 lips = pose.getLips(horse.getBody());
            const float bottom = beach({lips.x, lips.z}); // sometimes the wave goes back
            if (horse.getBody().water > bottom + 0.05f) worst = std::max(worst, std::fabs(lips.y - horse.getBody().water + 0.025f));
            EXPECT_GT(lips.y, beach({lips.x, lips.z}) - 0.01f);
        }
        if (deep < 0.0f && frames == 0) continue; // too far away from the water, it doesn't even try
        EXPECT_GT(frames, 7 * 60) << steep << " " << deep;
        EXPECT_NEAR(gulps, frames / 60.0f / HorsePose::GULP, 1.1f);
        EXPECT_LT(worst, waves > 0.0f && deep < 0.0f ? 0.25f : 0.03f) << steep << " " << deep << " " << waves;
        // and off it goes
        ride(horse, 1.2f, -1);
        EXPECT_EQ(pose.getDrinking(), 0.0f);
    }
}

TEST(Horse, DrinksOnlyWater){
    Horse dry(DIRECTORY, WATER, meadow), away(DIRECTORY, WATER, [](glm::vec2 p){ return WATER - 0.1f + p.y * 0.1f; });
    dry.place({0, 0}, 0);
    away.place({0, 0}, 180); // looks at the land
    for (int i = 0; i < 40 * 60; ++i) for (Horse* h : {&dry, &away}){
        h->ridden = true;
        h->update(1 / 60.0f);
        ASSERT_EQ(h->getPose().getDrinking(), 0.0f);
    }
}

TEST(Horse, NotThroughTreesAndHouses){
    std::mt19937 random(4);
    std::uniform_real_distribution<float> any(0.0f, 1.0f);
    for (int round = 0; round < 20; ++round){
        Horse horse(DIRECTORY, WATER, meadow);
        horse.place({any(random) * 2.0f - 1.0f, 0}, 0);
        for (int i = 0; i < 25; ++i){
            const glm::vec2 p(any(random) * 30.0f - 15.0f, -12.0f - any(random) * 90.0f);
            horse.obstacles.push_back({p, p, 0.3f});
        }
        horse.obstacles.push_back({{-60, -110}, {60, -110}, 2.0f});
        for (int i = 0; i < 1200; ++i){
            horse.steer(1, 0);
            horse.update(0.005f + 0.045f * any(random));
            const glm::vec2 p(horse.getPos().x, horse.getPos().z);
            for (const Boat::Obstacle& o : horse.obstacles){
                const glm::vec2 line = o.b - o.a;
                const float t = glm::clamp(glm::dot(p - o.a, line) / std::max(glm::dot(line, line), 1e-4f), 0.0f, 1.0f);
                ASSERT_GT(glm::distance(p, o.a + line * t), o.radius + 0.1f) << "round " << round;
            }
        }
    }
}

TEST(Horse, SameAtEveryFrameRate){
    glm::vec3 end[2];
    for (int k = 0; k < 2; ++k){
        Horse horse(DIRECTORY, WATER, bumpy);
        horse.place({0, 0}, 0);
        ride(horse, 8, 1, 0, k ? 1 / 30.0f : 1 / 60.0f);
        end[k] = horse.getPos();
    }
    EXPECT_LT(glm::distance(end[0], end[1]), 1.0f);
}

TEST(Horse, FindsOnlyGoodPlaces){
    Horse horse(DIRECTORY, WATER, [](glm::vec2 p){ return p.x < 0 ? 2.0f : p.x < 50 ? 8.0f : 8.0f + (p.x - 50) * 1.0f; });
    EXPECT_FALSE(horse.canStand({-10, 0})); // water
    EXPECT_TRUE(horse.canStand({25, 0}));
    EXPECT_FALSE(horse.canStand({70, 0})); // steep
}
