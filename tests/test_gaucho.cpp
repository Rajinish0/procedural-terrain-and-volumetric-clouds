#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include "gaucho.h"

namespace {
    const char* DIRECTORY = "../models/gaucho";
    const char* HORSE = "../models/horse";
    const float WATER = 5.0f, FRAME = 1.0f / 60.0f;
    using Ground = std::function<float(glm::vec2)>;

    float meadow(glm::vec2){ return 10.0f; }
    float bumpy(glm::vec2 p){ return 10.0f + 0.5f * std::sin(p.x * 0.35f) + 0.4f * std::sin(p.y * 0.27f + 1.0f); }

    struct World{
        Horse horse;
        Gaucho gaucho;
        World(Ground ground, glm::vec2 at = glm::vec2(0.0f), float heading = 0.0f)
            :horse(HORSE, WATER, ground), gaucho(DIRECTORY, WATER, ground){
            horse.ridden = true;
            horse.place(at, heading);
        }
        void update(float dt = FRAME){
            horse.ridden = !gaucho.isOnFoot();
            horse.update(dt);
            gaucho.update(dt, horse);
        }
        void walk(float seconds, glm::vec2 way = glm::vec2(0.0f), bool running = false, float dt = FRAME, const std::function<void()>& check = {}){
            for (float t = 0.0f; t < seconds - 1e-4f; t += dt){
                gaucho.steer(way, running);
                update(dt);
                if (check) check();
            }
        }
        void getOff(){
            ASSERT_TRUE(gaucho.climb(horse));
            walk(Gaucho::DISMOUNTING + 0.2f);
            ASSERT_EQ(gaucho.getState(), Gaucho::WALKING);
        }
        glm::vec2 at() const { return {gaucho.getPos().x, gaucho.getPos().z}; }
    };
    glm::vec2 flat(glm::vec3 p){ return {p.x, p.z}; }
}

TEST(GauchoModel, FilesAreComplete){
    const HorseModel::Data data = HorseModel::load(std::string(DIRECTORY) + "/gaucho.mesh");
    ASSERT_EQ(data.bones.size(), 19u);
    float lowest = 1.0f, highest = 0.0f;
    for (const HorseModel::Vertex& v : data.vertices){
        ASSERT_EQ(v.weights.x + v.weights.y + v.weights.z + v.weights.w, 255);
        for (int k = 0; k < 4; ++k) ASSERT_LT(v.bones[k], data.bones.size());
        lowest = std::min(lowest, v.position.y);
        highest = std::max(highest, v.position.y);
    }
    EXPECT_NEAR(lowest, 0.0f, 0.03f);
    EXPECT_NEAR(highest, 1.8f, 0.1f); // with the hat
    for (uint16_t i : data.indices) ASSERT_LT(i, data.vertices.size());

    const auto clips = GauchoPose::load(std::string(DIRECTORY) + "/gaucho.clips", data.bones.size());
    ASSERT_EQ(clips.size(), 3u);
    EXPECT_EQ(clips[0].name, "idle");
    EXPECT_EQ(clips[1].name, "walk");
    EXPECT_EQ(clips[2].name, "run");
    for (const auto& c : clips) EXPECT_EQ(c.turns.size(), c.frames * data.bones.size());
    EXPECT_NEAR(clips[1].way / clips[1].seconds, 1.45f, 0.3f);
    EXPECT_GT(clips[2].way / clips[2].seconds, 3.0f);
}

TEST(GauchoModel, MissingFilesAreEmpty){
    EXPECT_TRUE(GauchoPose::load("../models/gaucho/nothing.clips", 19).empty());
    GauchoPose pose({}, {}); // and he just isn't there
    pose.update(FRAME, GauchoPose::Body{}, meadow);
}

TEST(GauchoPose, FeetAreOnTheGround){
    World w(bumpy, {3.0f, 4.0f});
    w.getOff();
    w.walk(1.5f);
    for (const char* foot : {"FootL", "FootR"}){
        const glm::vec3 p = w.gaucho.getPose().getJoint(w.gaucho.getBody(), foot);
        EXPECT_NEAR(p.y - bumpy(flat(p)), 0.08f, 0.05f) << foot;
    }
    // and never far below it while he walks and runs
    for (bool running : {false, true})
        w.walk(4.0f, {0.6f, 0.8f}, running, FRAME, [&]{
            for (const char* foot : {"FootL", "FootR"}){
                const glm::vec3 p = w.gaucho.getPose().getJoint(w.gaucho.getBody(), foot);
                ASSERT_GT(p.y - bumpy(flat(p)), 0.0f);
            }
        });
}

TEST(GauchoPose, FeetDoNotSlide){
    for (bool running : {false, true}){
        World w(meadow);
        w.getOff();
        w.walk(2.0f, {-1.0f, 0.0f}, running);
        glm::vec3 last[2];
        int standing = 0, frames = 0;
        float slowest = 0.0f;
        w.walk(4.0f, {-1.0f, 0.0f}, running, FRAME, [&]{
            float speed = 1e6f;
            for (int i = 0; i < 2; ++i){
                const glm::vec3 p = w.gaucho.getPose().getJoint(w.gaucho.getBody(), i ? "ToesR" : "ToesL");
                if (frames) speed = std::min(speed, glm::distance(p, last[i]) / FRAME);
                last[i] = p;
            }
            if (frames++) { standing += speed < 0.35f * w.gaucho.getSpeed(); slowest = std::max(slowest, speed); }
        });
        // one of them stands nearly all the time, a runner is in the air in between
        EXPECT_GT(standing, frames * (running ? 0.45f : 0.85f)) << (running ? "run" : "walk");
    }
}

TEST(GauchoPose, BonesKeepTheirLength){
    const HorseModel::Data data = HorseModel::load(std::string(DIRECTORY) + "/gaucho.mesh");
    World w(bumpy, {0.0f, 0.0f}, 70.0f);
    auto check = [&]{
        if (!w.gaucho.isOnFoot()) return;
        for (size_t i = 0; i < data.bones.size(); ++i){
            const int p = data.bones[i].parent;
            if (p < 0) continue;
            const auto& pose = w.gaucho.getPose();
            const float now = glm::distance(pose.getJoint(w.gaucho.getBody(), data.bones[i].name), pose.getJoint(w.gaucho.getBody(), data.bones[p].name));
            ASSERT_NEAR(now, glm::distance(data.bones[i].position, data.bones[p].position), 0.01f) << data.bones[i].name << " in state " << w.gaucho.getState();
        }
    };
    ASSERT_TRUE(w.gaucho.climb(w.horse));
    w.walk(2.0f, {}, false, FRAME, check);
    w.gaucho.whistle();
    w.walk(1.5f, {}, false, FRAME, check);
    w.walk(1.0f, {0.0f, 1.0f}, true, FRAME, check);
    w.walk(1.0f, {0.0f, -1.0f}, true, FRAME, check);
    w.walk(1.0f, {}, false, FRAME, check);
    ASSERT_TRUE(w.gaucho.climb(w.horse));
    w.walk(9.0f, {}, false, FRAME, check);
    EXPECT_FALSE(w.gaucho.isOnFoot());
}

TEST(GauchoPose, MovesWithoutJumps){
    // from the saddle to the ground, away, back and up again: nothing moves faster than a hand can
    World w(meadow, {0.0f, 0.0f}, 30.0f);
    ASSERT_TRUE(w.gaucho.climb(w.horse));
    const char* names[] = {"Hips", "Head", "HandL", "HandR", "FootL", "FootR"};
    glm::vec3 last[6];
    bool first = true;
    auto check = [&]{
        if (!w.gaucho.isOnFoot()) return;
        for (int i = 0; i < 6; ++i){
            const glm::vec3 p = w.gaucho.getPose().getJoint(w.gaucho.getBody(), names[i]);
            if (!first) ASSERT_LT(glm::distance(p, last[i]), 0.22f) << names[i] << " in state " << w.gaucho.getState();
            last[i] = p;
        }
        first = false;
    };
    w.walk(1.6f, {}, false, FRAME, check);
    w.walk(1.0f, {-1.0f, 0.2f}, false, FRAME, check);
    w.walk(1.0f, {}, false, FRAME, check);
    ASSERT_TRUE(w.gaucho.climb(w.horse));
    w.walk(9.0f, {}, false, FRAME, check);
    EXPECT_FALSE(w.gaucho.isOnFoot());
}

TEST(GauchoPose, EveryStepIsHeard){
    World w(meadow);
    w.getOff();
    w.walk(1.0f, {-1.0f, 0.0f});
    GauchoPose::Step step;
    while (w.gaucho.getPose().stepped(step));
    int left = 0, right = 0;
    w.walk(6.0f, {-1.0f, 0.0f}, false, FRAME, [&]{
        while (w.gaucho.getPose().stepped(step)){
            ++(step.left ? left : right);
            EXPECT_NEAR(step.position.y, 10.0f, 1e-3f);
        }
    });
    EXPECT_NEAR(left + right, 6.0f * Gaucho::WALK / 1.58f * 2.0f, 2.0f);
    EXPECT_LE(std::abs(left - right), 1);
    w.walk(2.0f);
    while (w.gaucho.getPose().stepped(step));
    w.walk(3.0f);
    EXPECT_FALSE(w.gaucho.getPose().stepped(step));
}

TEST(Gaucho, GetsOffAndOnAgain){
    World w(meadow, {20.0f, -7.0f}, 130.0f);
    EXPECT_FALSE(w.gaucho.isOnFoot());
    w.getOff();
    EXPECT_LT(glm::distance(w.at(), flat(w.horse.getPos())), 1.3f);
    // on the left side
    const glm::vec3 nose = w.horse.getDirection();
    EXPECT_LT(glm::dot(w.gaucho.getPos() - w.horse.getPos(), glm::vec3(-nose.z, 0.0f, nose.x)), -0.6f);

    // from every direction, also from the other side
    for (float a = 0.0f; a < 6.0f; a += 1.0f){
        const glm::vec2 away(std::cos(a), std::sin(a));
        w.walk(3.0f, away);
        w.walk(1.0f);
        const float distance = glm::distance(w.at(), flat(w.horse.getPos()));
        if (distance > 5.8f) EXPECT_FALSE(w.gaucho.climb(w.horse));
        for (int i = 0; i < 600 && !w.gaucho.climb(w.horse); ++i)
            w.walk(FRAME, glm::normalize(flat(w.horse.getPos()) - w.at()));
        w.walk(9.0f);
        ASSERT_EQ(w.gaucho.getState(), Gaucho::RIDING) << a;
        w.getOff();
    }
}

TEST(Gaucho, NotFromAMovingHorse){
    World w(meadow);
    for (int i = 0; i < 120; ++i){ w.horse.steer(1.0f, 0.0f); w.update(); }
    ASSERT_GT(w.horse.getSpeed(), 2.0f);
    EXPECT_FALSE(w.gaucho.climb(w.horse));
}

TEST(Gaucho, NotIntoDeepWater){
    World w([](glm::vec2){ return WATER - 0.94f; });
    EXPECT_FALSE(w.gaucho.climb(w.horse));
    EXPECT_FALSE(w.gaucho.isOnFoot());
}

TEST(Gaucho, GetsOffWhereThereIsRoom){
    World w(meadow);
    w.gaucho.obstacles = {{{-1.0f, -3.0f}, {-1.0f, 3.0f}, 0.4f}}; // a wall on the left
    ASSERT_TRUE(w.gaucho.climb(w.horse));
    EXPECT_GT(w.gaucho.getPos().x, 0.5f);
}

TEST(Gaucho, WalksAndRuns){
    World w(meadow);
    w.getOff();
    w.walk(3.0f, {-1.0f, 0.0f});
    EXPECT_NEAR(w.gaucho.getSpeed(), Gaucho::WALK, 0.05f);
    EXPECT_NEAR(w.gaucho.getDirection().x, -1.0f, 0.01f);
    w.walk(3.0f, {0.0f, 1.0f}, true);
    EXPECT_NEAR(w.gaucho.getSpeed(), Gaucho::RUN, 0.05f);
    EXPECT_NEAR(w.gaucho.getDirection().z, 1.0f, 0.01f);
    w.walk(1.0f);
    EXPECT_FLOAT_EQ(w.gaucho.getSpeed(), 0.0f);
}

TEST(Gaucho, NotThroughTheHorseAndTrees){
    World w(meadow);
    w.getOff();
    w.gaucho.obstacles = {{{-6.0f, 0.0f}, {-6.0f, 0.0f}, 0.4f}};
    w.walk(4.0f, {1.0f, 0.05f}, true); // against the horse
    EXPECT_GT(std::fabs(w.gaucho.getPos().x), 0.0f);
    float closest = 1e6f;
    w.walk(5.0f, {-1.0f, 0.0f}, true, FRAME, [&]{ closest = std::min(closest, glm::distance(w.at(), glm::vec2(-6.0f, 0.0f))); });
    EXPECT_GT(closest, 0.55f);
}

TEST(Gaucho, NoCliffsAndNoSwimming){
    World cliff([](glm::vec2 p){ return 10.0f + 2.0f * std::max(-p.x - 5.0f, 0.0f); });
    cliff.getOff();
    cliff.walk(10.0f, {-1.0f, 0.0f}, true);
    EXPECT_GT(cliff.gaucho.getPos().x, -6.5f);

    World lake([](glm::vec2 p){ return 6.0f + 0.2f * p.x; });
    lake.getOff();
    lake.walk(20.0f, {-1.0f, 0.0f}, true);
    EXPECT_LT(lake.gaucho.getPos().y, WATER - 0.5f); // he wades
    EXPECT_GT(lake.gaucho.getPos().y, WATER - Gaucho::DEEPEST - 0.15f);
}

TEST(Gaucho, SameAtEveryFrameRate){
    glm::vec2 ends[2];
    for (int i = 0; i < 2; ++i){
        World w(bumpy);
        ASSERT_TRUE(w.gaucho.climb(w.horse));
        w.walk(2.0f, {}, false, i ? 1.0f / 20.0f : FRAME);
        w.walk(5.0f, {-0.8f, 0.6f}, true, i ? 1.0f / 20.0f : FRAME);
        ends[i] = w.at();
    }
    EXPECT_LT(glm::distance(ends[0], ends[1]), 0.3f);
}

TEST(Horse, ComesWhenItIsCalled){
    // from everywhere, around a tree on its way
    for (float heading = 0.0f; heading < 360.0f; heading += 45.0f){
        Horse horse(HORSE, WATER, bumpy);
        horse.alert = true;
        horse.place({0.0f, 0.0f}, heading);
        const glm::vec2 to(31.0f, 12.0f), tree = to * 0.5f;
        bool there = false;
        float seconds = 0.0f, closest = 1e6f;
        for (; seconds < 30.0f && !there; seconds += FRAME){
            horse.obstacles = {{tree, tree, 0.35f}, {to, to, 0.3f}}; // and the gaucho
            there = horse.comeTo(to, 2.3f);
            horse.update(FRAME);
            closest = std::min(closest, glm::distance(flat(horse.getPos()), tree));
        }
        EXPECT_TRUE(there) << heading;
        EXPECT_LT(seconds, 20.0f) << heading;
        EXPECT_NEAR(glm::distance(flat(horse.getPos()), to), 2.45f, 0.5f) << heading;
        EXPECT_GT(closest, 0.4f) << heading;
    }
}

TEST(Gaucho, StrokesTheHorse){
    for (float side : {-1.0f, 1.0f}){
        World w(meadow);
        w.getOff();
        // to the other side, around the tail
        if (side > 0.0f){
            w.walk(2.4f, {0.0f, 1.0f});
            w.walk(2.0f, {1.0f, 0.0f});
            w.walk(2.4f, {0.0f, -1.0f});
            w.walk(0.5f);
        }
        ASSERT_TRUE(w.gaucho.pet(w.horse));
        auto wait = [&](float seconds){
            for (float t = 0.0f; t < seconds; t += FRAME){
                w.horse.petted = w.gaucho.isPetting();
                w.horse.alert = true; // otherwise it eats
                w.update();
            }
        };
        for (int i = 0; i < 400 && w.gaucho.getState() != Gaucho::PETTING; ++i) wait(FRAME * 0.5f);
        ASSERT_EQ(w.gaucho.getState(), Gaucho::PETTING);
        EXPECT_EQ(w.gaucho.isPetting(), side);
        wait(1.5f);
        // one hand goes up and down the neck
        const glm::vec3 front = w.horse.getDirection();
        const char* hand = side < 0.0f ? "HandR" : "HandL";
        float lo = 1e9f, hi = -1e9f;
        for (int i = 0; i < 120; ++i){
            wait(FRAME * 0.5f);
            const glm::vec3 p = w.gaucho.getPose().getJoint(w.gaucho.getBody(), hand) - w.horse.getPos();
            const float along = glm::dot(p, front), out = side * p.x;
            lo = std::min(lo, along);
            hi = std::max(hi, along);
            EXPECT_GT(out, 0.12f); // not in the horse
            EXPECT_LT(out, 0.36f);
            EXPECT_GT(p.y, 1.2f);
        }
        EXPECT_GT(hi - lo, 0.2f);
        // then it is over, or when he walks away
        if (side < 0.0f) wait(Gaucho::PETS);
        else w.walk(1.0f, {1.0f, 0.0f});
        EXPECT_EQ(w.gaucho.getState(), Gaucho::WALKING);
        EXPECT_EQ(w.gaucho.isPetting(), 0.0f);
    }
}

// one frame is several steps then
TEST(Gaucho, WalksToTheNeckWithFewPicturesPerSecondToo){
    for (float frame : {1.0f / 60.0f, 1.0f / 30.0f, 1.0f / 15.0f}){
        World w(meadow);
        w.getOff();
        ASSERT_TRUE(w.gaucho.pet(w.horse));
        for (float t = 0.0f; t < 7.0f && w.gaucho.getState() != Gaucho::PETTING; t += frame){
            w.horse.alert = true;
            w.horse.update(frame);
            w.gaucho.update(frame, w.horse);
        }
        EXPECT_EQ(w.gaucho.getState(), Gaucho::PETTING) << frame;
    }
}

TEST(Gaucho, NoPettingFromFarAway){
    World w(meadow);
    EXPECT_FALSE(w.gaucho.pet(w.horse)); // he sits on it
    w.getOff();
    w.walk(6.0f, {-1.0f, 0.0f});
    EXPECT_FALSE(w.gaucho.pet(w.horse));
}

TEST(Horse, IsPattedFromTheSaddle){
    World w(meadow);
    w.update();
    HorsePose& pose = w.horse.getPose();
    const glm::vec3 before = pose.getJoint(w.horse.getBody(), "HandR");
    ASSERT_TRUE(pose.pat());
    EXPECT_FALSE(pose.pat()); // one after the other
    float furthest = 0.0f;
    for (float t = 0.0f; t < HorsePose::PATS + 0.1f; t += FRAME){
        w.update();
        furthest = std::max(furthest, glm::distance(before, pose.getJoint(w.horse.getBody(), "HandR")));
    }
    EXPECT_GT(furthest, 0.15f);
    EXPECT_LT(glm::distance(before, pose.getJoint(w.horse.getBody(), "HandR")), 0.06f);
    EXPECT_TRUE(pose.pat());
}
