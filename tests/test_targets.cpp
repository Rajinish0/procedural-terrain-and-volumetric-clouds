#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include <iostream>
#include "gaucho.h"
#include "revolver.h"
#include "rocks.h"
#include "targets.h"
#include "trees.h"

namespace {
    const float WATER = 5.0f, FRAME = 1.0f / 60.0f;
    glm::vec2 flat(glm::vec3 p){ return {p.x, p.z}; }

    // one fence on a meadow
    struct Meadow{
        Village village;
        Targets targets{{[this](glm::ivec2 cell){ return cell == glm::ivec2(0) ? &village : nullptr; }, [](glm::vec2){ return 10.0f; }, [](glm::vec3){ return 1.0f; }}};
        glm::vec3 eyes = glm::vec3(50.0f, 11.6f, 40.0f);
        Meadow(){
            village.exists = village.stand.exists = true;
            village.stand.position = {50.0f, 50.0f};
            targets.update(FRAME, eyes, {0.0f, 0.0f, 1.0f});
        }
        void wait(float seconds, glm::vec3 view = {0.0f, 0.0f, 1.0f}, float dt = FRAME){ for (float t = 0.0f; t < seconds; t += dt) targets.update(dt, eyes, view); }
        Targets::Stand& stand(){ return *targets.getStands()[0]; }
        bool shootAt(glm::vec3 p){
            // over the fence, when it lies behind it
            const glm::vec3 from = p.y < 10.5f ? p + glm::vec3(0.0f, 0.6f, -0.8f) : eyes, way = glm::normalize(p - from);
            const Targets::Hit hit = targets.trace(from, way, 100.0f);
            if (hit.what != Targets::Hit::THING) return false;
            targets.shoot(hit, from + way * hit.distance, way);
            return true;
        }
        int find(Targets::Kind kind){
            for (int again = 0; again < 60; ++again){
                for (size_t i = 0; i < stand().things.size(); ++i) if (stand().things[i].kind == kind && stand().things[i].state == Targets::Thing::STANDS) return (int)i;
                for (Targets::Thing& t : stand().things) t.state = Targets::Thing::GONE;
                wait(Targets::REFILL + 0.5f, {0.0f, 0.0f, -1.0f});
            }
            return -1;
        }
    };
}

TEST(Stand, MostVillagesHaveOneInAGoodPlace){
    int villages = 0, stands = 0;
    for (int y = -3; y <= 3; ++y) for (int x = -3; x <= 3; ++x){
        const Village v = Village::generate({x, y}, WATER);
        if (!v.exists){ EXPECT_FALSE(v.stand.exists); continue; }
        ++villages;
        if (!v.stand.exists) continue;
        ++stands;
        const Village::Stand& s = v.stand;
        const float h = Village::height(s.position);
        EXPECT_GT(h, WATER + 0.8f);
        EXPECT_NEAR(glm::dot(s.along, s.out), 0.0f, 1e-4f);
        EXPECT_EQ(glm::ivec2(glm::floor(s.position / Village::CELL)), glm::ivec2(x, y));
        for (float a : {-1.0f, 0.0f, 1.0f}) EXPECT_GT(v.toHouse(s.position + s.along * a * Village::Stand::HALF), 1.0f);
        // no house behind it, and dry ground in front of it
        for (float t = 6.0f; t < 58.0f; t += 1.0f) EXPECT_GT(v.toHouse(s.position + s.out * t), 0.0f);
        for (float t = 1.0f; t < 13.0f; t += 1.0f) EXPECT_GT(Village::height(s.position - s.out * t), WATER);
        // nothing grows there
        for (const Forest::Tree& tree : Forest::plant({x, y}, WATER, v).trees) ASSERT_FALSE(v.isRange(flat(tree.position), 0.5f));
        for (const Boulders::Rock& rock : Boulders::scatter({x, y}, WATER, v).rocks) ASSERT_FALSE(v.isRange(flat(rock.position), 0.0f));
    }
    EXPECT_GE(stands * 10, villages * 7) << stands << " of " << villages;
}

TEST(Stand, BehindSomeOfThemArePlates){
    int stands = 0, ranges = 0, lamps = 0;
    for (int y = -3; y <= 3; ++y) for (int x = -3; x <= 3; ++x){
        const Village v = Village::generate({x, y}, WATER);
        if (!v.stand.exists){ EXPECT_TRUE(v.stand.plates.empty()); continue; }
        ++stands;
        const Village::Stand& s = v.stand;
        if (s.plates.empty()){ EXPECT_TRUE(s.lamps.empty()); continue; }
        ++ranges;
        lamps += (int)s.lamps.size();
        ASSERT_EQ((int)s.plates.size(), Village::Stand::PLATES);
        const glm::vec2 from = s.shooter();
        const float eyes = Village::height(from) + Village::Stand::EYES;
        const auto trees = Forest::plant({x, y}, WATER, v).trees;
        for (const Village::Stand::Plate& p : s.plates){
            EXPECT_EQ(glm::ivec2(glm::floor(p.position / Village::CELL)), glm::ivec2(x, y));
            EXPECT_GT(Village::height(p.position), WATER + 0.5f);
            EXPECT_GT(v.toHouse(p.position), 1.5f);
            EXPECT_GT(glm::dot(p.position - s.position, s.out), 1.5f); // behind the board
            EXPECT_LT(glm::distance(p.position, from), 35.0f);
            EXPECT_TRUE(v.isRange(p.position, 0.0f));
            for (const auto& other : s.plates) if (&other != &p) EXPECT_GT(glm::distance(other.position, p.position), 2.0f);
            // he sees it: no hill, no house and no tree is in between
            const float top = Village::height(p.position) + p.height;
            for (float t = 0.0f; t < 1.0f; t += 0.02f){
                const glm::vec2 q = glm::mix(from, p.position, t);
                ASSERT_GT(glm::mix(eyes, top, t), Village::height(q) + 0.15f);
                ASSERT_TRUE(v.isRange(q, 0.3f));
                ASSERT_GT(v.toHouse(q), 0.5f);
            }
            for (const Forest::Tree& tree : trees) ASSERT_GT(glm::distance(flat(tree.position), p.position), 1.0f);
        }
    }
    EXPECT_GE(ranges * 10, stands * 6) << ranges << " of " << stands;
    EXPECT_GT(lamps, ranges);
}

TEST(Targets, StandOnTheBoard){
    Meadow m;
    ASSERT_EQ(m.targets.getStands().size(), 1u);
    ASSERT_GE((int)m.stand().things.size(), Targets::FEWEST);
    ASSERT_LE((int)m.stand().things.size(), Targets::MOST);
    EXPECT_NEAR(m.stand().middle.y, 10.0f + Targets::TOP, 1e-3f);
    for (const Targets::Thing& t : m.stand().things){
        EXPECT_NEAR(t.position.y - 0.5f * Targets::heightOf(t), m.stand().middle.y, 1e-3f);
        for (const Targets::Thing& u : m.stand().things) if (&t != &u) EXPECT_GT(glm::distance(t.position, u.position), Targets::radiusOf(t) + Targets::radiusOf(u));
    }
    const auto before = m.stand().things;
    m.wait(3.0f);
    for (size_t i = 0; i < before.size(); ++i) EXPECT_EQ(m.stand().things[i].position, before[i].position);
}

TEST(Targets, GlassBreaksIntoPiecesThatFallDown){
    Meadow m;
    const int i = m.find(Targets::BOTTLE);
    ASSERT_GE(i, 0);
    ASSERT_TRUE(m.shootAt(m.stand().things[i].position));
    EXPECT_EQ(m.stand().things[i].state, Targets::Thing::GONE);
    EXPECT_GT(m.targets.getShards().size(), 30u);
    Targets::Sound s;
    ASSERT_TRUE(m.targets.hear(s));
    EXPECT_EQ(s.kind, Targets::Sound::GLASS);
    // it isn't hit again
    const Targets::Hit again = m.targets.trace(m.eyes, glm::normalize(m.stand().things[i].position - m.eyes), 100.0f);
    EXPECT_FALSE(again.what == Targets::Hit::THING && again.thing == i);
    m.wait(4.0f);
    for (const Targets::Shard& shard : m.targets.getShards()){
        EXPECT_TRUE(shard.lies);
        EXPECT_GE(shard.position.y, 10.0f);
        EXPECT_LT(shard.position.y, m.stand().middle.y + 0.03f);
        EXPECT_LT(glm::distance(shard.position, m.stand().middle), 9.0f);
    }
    ASSERT_TRUE(m.targets.hear(s)); // on the ground
    m.wait(24.0f, {0.0f, 0.0f, 1.0f}, 0.05f);
    EXPECT_TRUE(m.targets.getShards().empty());
}

TEST(Targets, CansJumpAwayAndCanBeHitAgain){
    for (float dt : {FRAME, 1.0f / 20.0f}){
        Meadow m;
        const int i = m.find(Targets::CAN);
        ASSERT_GE(i, 0);
        const Targets::Thing& can = m.stand().things[i];
        for (int shots = 0; shots < 3; ++shots){
            const glm::vec3 before = can.position;
            ASSERT_TRUE(m.shootAt(can.position)) << shots;
            float highest = can.position.y;
            for (float t = 0.0f; t < 12.0f && can.state == Targets::Thing::MOVES; t += dt){
                m.targets.update(dt, m.eyes, {0.0f, 0.0f, 1.0f});
                highest = std::max(highest, can.position.y);
                ASSERT_GT(can.position.y, 10.0f);
            }
            EXPECT_EQ(can.state, Targets::Thing::LIES);
            EXPECT_GT(highest, before.y + 0.12f);
            const float far = glm::distance(flat(before), flat(can.position));
            EXPECT_GT(far, 1.0f);
            EXPECT_LT(far, 16.0f);
            EXPECT_GT(can.position.z, before.z); // with the bullet
            EXPECT_LT(std::fabs(can.up().y), 0.06f);
            if (can.position.y < 10.5f) EXPECT_NEAR(can.position.y, 10.0f + Targets::CAN_RADIUS, 0.01f);
        }
    }
}

TEST(Targets, TheBoardStopsTheBullet){
    Meadow m;
    const glm::vec3 board = m.stand().middle - glm::vec3(0.0f, 0.02f, 0.0f);
    const Targets::Hit hit = m.targets.trace(m.eyes, glm::normalize(board - m.eyes), 100.0f);
    EXPECT_EQ(hit.what, Targets::Hit::BOARD);
    EXPECT_NEAR(hit.distance, 9.9f, 0.3f);
    EXPECT_EQ(m.targets.trace(m.eyes, {0.0f, 0.0f, -1.0f}, 100.0f).what, Targets::Hit::NOTHING);
    EXPECT_EQ(m.targets.trace(m.eyes, glm::normalize(board - m.eyes), 5.0f).what, Targets::Hit::NOTHING); // something else is closer
}

TEST(Targets, NewOnesAppearWhenNobodyLooks){
    Meadow m;
    for (Targets::Thing& t : m.stand().things) t.state = Targets::Thing::GONE;
    m.wait(Targets::REFILL * 2.0f);
    for (const Targets::Thing& t : m.stand().things) EXPECT_EQ(t.state, Targets::Thing::GONE);
    m.wait(1.0f, {0.0f, 0.0f, -1.0f});
    for (const Targets::Thing& t : m.stand().things) EXPECT_EQ(t.state, Targets::Thing::STANDS);
    // and far away there are none
    m.eyes = {900.0f, 12.0f, 40.0f};
    m.wait(0.1f);
    EXPECT_TRUE(m.targets.getStands().empty());
}

namespace {
    // the same meadow with plates behind the fence
    struct Range : Meadow{
        std::vector<Targets::Sound::Kind> heard;
        Range(){
            village.stand.out = {0.0f, 1.0f};
            for (int i = 0; i < Village::Stand::PLATES; ++i) village.stand.plates.push_back({{44.0f + 2.4f * i, 58.0f + 2.0f * (i % 3)}, 1.4f, i % 3 == 1});
            village.stand.lamps = {{42.0f, 56.0f}};
            eyes = {900.0f, 11.6f, 40.0f};
            wait(0.1f);
            eyes = {50.0f, 11.6f, 42.0f};
            wait(0.1f);
        }
        void play(float seconds, glm::vec3 view = {0.0f, 0.0f, 1.0f}){
            for (float t = 0.0f; t < seconds; t += FRAME){ targets.update(FRAME, eyes, view); Targets::Sound s; while (targets.hear(s)) heard.push_back(s.kind); }
        }
        int count(Targets::Sound::Kind kind) const { return (int)std::count(heard.begin(), heard.end(), kind); }
        bool hit(int i){
            const Targets::Plate& p = stand().plates[i];
            const glm::vec3 at = p.foot + glm::vec3(0.05f, p.height, 0.0f), way = glm::normalize(at - eyes);
            const Targets::Hit h = targets.trace(eyes, way, 100.0f);
            if (h.what != Targets::Hit::PLATE || h.thing != i) return false;
            targets.shoot(h, eyes + way * h.distance, way);
            return true;
        }
    };
}

TEST(Plates, TheBellRingsWhenAllOfThemAreHitInTime){
    Range r;
    ASSERT_EQ((int)r.stand().plates.size(), Village::Stand::PLATES);
    r.play(3.0f);
    EXPECT_TRUE(r.heard.empty()); // nothing happens before the first shot
    for (int i = 0; i < Village::Stand::PLATES; ++i){
        ASSERT_TRUE(r.hit(i)) << i;
        EXPECT_FALSE(r.hit(i)); // only once
        r.play(1.5f);
        EXPECT_EQ(r.count(Targets::Sound::WON), i + 1 == Village::Stand::PLATES);
    }
    EXPECT_EQ(r.count(Targets::Sound::START), 1);
    EXPECT_EQ(r.count(Targets::Sound::PLATE), Village::Stand::PLATES);
    EXPECT_GE(r.count(Targets::Sound::FALLS), 4);
    for (const Targets::Plate& p : r.stand().plates){
        if (p.hangs) continue;
        EXPECT_NEAR(p.angle, p.lies, 0.15f);
        EXPECT_GT(p.angle, 1.3f); // flat ground
    }
    r.play(Targets::REST + 2.0f);
    for (const Targets::Plate& p : r.stand().plates){
        EXPECT_TRUE(p.stands());
        EXPECT_NEAR(p.angle, 0.0f, 0.02f);
    }
    EXPECT_EQ(r.count(Targets::Sound::WON), 1);
    EXPECT_EQ(r.count(Targets::Sound::LOST), 0);
    EXPECT_TRUE(r.hit(0)); // and again
}

TEST(Plates, TheyStandUpWhenTheTimeIsOver){
    Range r;
    for (int i = 0; i < 3; ++i) ASSERT_TRUE(r.hit(i));
    r.play(Targets::LIMIT - 0.5f);
    EXPECT_EQ(r.count(Targets::Sound::LOST), 0);
    EXPECT_FALSE(r.stand().plates[0].stands());
    r.play(3.0f);
    EXPECT_EQ(r.count(Targets::Sound::LOST), 1);
    EXPECT_EQ(r.count(Targets::Sound::WON), 0);
    for (const Targets::Plate& p : r.stand().plates) EXPECT_TRUE(p.stands());
    r.play(30.0f);
    EXPECT_EQ(r.count(Targets::Sound::LOST), 1);
}

TEST(Plates, HangOnOneRopeAfterwards){
    Range r;
    ASSERT_TRUE(r.stand().plates[1].hangs);
    ASSERT_TRUE(r.hit(1));
    float furthest = 0.0f;
    for (float t = 0.0f; t < 2.0f; t += FRAME){ r.play(FRAME); furthest = std::max(furthest, std::fabs(r.stand().plates[1].angle)); }
    EXPECT_GT(furthest, 0.4f);
    EXPECT_LT(furthest, 1.4f);
    r.play(10.0f);
    EXPECT_LT(std::fabs(r.stand().plates[1].angle), 0.05f);
    EXPECT_NEAR(std::sin(r.stand().plates[1].roll), Targets::ROPE / Targets::PLATE, 0.05f);
}

TEST(Lanterns, GoOutWhenTheyAreHit){
    Range r;
    ASSERT_EQ(r.stand().lanterns.size(), 3u);
    glm::vec4 lights[4];
    EXPECT_EQ(r.targets.findLights(r.eyes, lights, 4), 3);
    EXPECT_EQ(r.targets.findLights(r.eyes, lights, 2), 2);
    EXPECT_EQ(r.targets.findLights(r.eyes + glm::vec3(500.0f, 0.0f, 0.0f), lights, 4), 0);
    Targets::Lantern& l = r.stand().lanterns[0];
    EXPECT_GT(l.foot.y, 11.4f);
    const glm::vec3 way = glm::normalize(l.flame() - r.eyes);
    const Targets::Hit h = r.targets.trace(r.eyes, way, 100.0f);
    ASSERT_EQ(h.what, Targets::Hit::LANTERN);
    r.targets.shoot(h, r.eyes + way * h.distance, way);
    EXPECT_FALSE(l.isLit());
    EXPECT_GT(r.targets.getShards().size(), 20u);
    EXPECT_EQ(r.targets.findLights(r.eyes, lights, 4), 2);
    for (int i = 0; i < 2; ++i) EXPECT_GT(glm::distance(glm::vec3(lights[i]), l.flame()), 1.0f);
    r.play(Targets::RELIT + 5.0f);
    EXPECT_FALSE(l.isLit()); // he is looking
    r.play(1.0f, {0.0f, 0.0f, -1.0f});
    EXPECT_TRUE(l.isLit());
}

TEST(Lanterns, TheModelIsComplete){
    ShapeMesh metal, glass;
    ASSERT_TRUE(ShapeMesh::read("../models/lantern/lantern.mesh", "PART", {&metal, &glass}));
    for (const ShapeMesh::Vertex& v : metal.getVertices()){ EXPECT_EQ((int)v.material, Targets::STEEL); EXPECT_GE(v.position.y, -0.001f); EXPECT_LT(v.position.y, 0.36f); }
    for (const ShapeMesh::Vertex& v : glass.getVertices()) EXPECT_EQ((int)v.material, Targets::LIGHT);
    EXPECT_GT(metal.getVertices().size(), 600u);
    EXPECT_GT(glass.getVertices().size(), 100u);
}

TEST(Revolver, SixShotsThenHeLoads){
    Revolver r("");
    int shots = 0;
    for (float t = 0.0f; t < 6.0f * Revolver::PAUSE + 0.2f; t += FRAME){
        r.update(FRAME);
        shots += r.pull(true);
        EXPECT_FALSE(r.pull(false));
    }
    EXPECT_EQ(shots, Revolver::ROUNDS);
    EXPECT_TRUE(r.isLoading());
    EXPECT_FALSE(r.pull(true));
    for (float t = 0.0f; t < Revolver::LOADING + 0.1f; t += FRAME) r.update(FRAME);
    EXPECT_EQ(r.getRounds(), Revolver::ROUNDS);
    EXPECT_FALSE(r.load()); // it is full
    EXPECT_TRUE(r.pull(true));
    EXPECT_GT(r.getKick(), 0.0f);
}

TEST(Revolver, ReachesObstacles){
    const Boat::Obstacle tree{{0.0f, 10.0f}, {0.0f, 10.0f}, 0.5f}, wall{{-4.0f, 10.0f}, {4.0f, 10.0f}, 0.5f};
    EXPECT_NEAR(Revolver::reach({0.0f, 0.0f}, {0.0f, 1.0f}, tree), 9.5f, 1e-4f);
    EXPECT_LT(Revolver::reach({0.0f, 0.0f}, {0.0f, -1.0f}, tree), 0.0f);
    EXPECT_LT(Revolver::reach({1.0f, 0.0f}, {0.0f, 1.0f}, tree), 0.0f);
    EXPECT_NEAR(Revolver::reach({3.0f, 0.0f}, {0.0f, 1.0f}, wall), 9.5f, 1e-4f);
    EXPECT_NEAR(Revolver::reach({-9.0f, 10.0f}, {1.0f, 0.0f}, wall), 4.5f, 1e-4f);
    EXPECT_NEAR(Revolver::reach({0.0f, 10.2f}, {1.0f, 0.0f}, wall), 0.0f, 1e-4f); // inside
    EXPECT_LT(Revolver::reach({5.0f, 0.0f}, {0.0f, 1.0f}, wall), 0.0f);
}

TEST(Revolver, HisArmPointsAtTheTarget){
    const char* DIRECTORY = "../models/gaucho";
    auto ground = [](glm::vec2){ return 10.0f; };
    Horse horse("../models/horse", WATER, ground);
    Gaucho gaucho(DIRECTORY, WATER, ground);
    horse.ridden = true;
    horse.place({0.0f, 0.0f}, 0.0f);
    auto step = [&](glm::vec2 way, const glm::vec3* at){
        horse.ridden = !gaucho.isOnFoot();
        horse.update(FRAME);
        gaucho.steer(way, false);
        if (at) gaucho.aim(*at, true);
        gaucho.update(FRAME, horse);
    };
    ASSERT_TRUE(gaucho.climb(horse));
    for (int i = 0; i < 100; ++i) step({}, nullptr);
    for (int i = 0; i < 200; ++i) step({-1.0f, 0.0f}, nullptr); // away from the horse
    ASSERT_TRUE(gaucho.takeGun(true));
    const glm::vec3 places[] = {{20.0f, 11.2f, 3.0f}, {-15.0f, 10.4f, -9.0f}, {-2.0f, 16.0f, 22.0f}, {1.0f, 10.0f, -5.0f}};
    const glm::vec2 ways[] = {{0.0f, 0.0f}, {1.0f, 0.0f}, {0.0f, 1.0f}, {-1.0f, 0.0f}, {0.0f, -1.0f}};
    for (const glm::vec3& to : places) for (glm::vec2 way : ways){
        const glm::vec3 from = gaucho.getPos(), at = from + to - glm::vec3(0.0f, 10.0f, 0.0f);
        for (int i = 0; i < 90; ++i) step(way, &at);
        EXPECT_TRUE(gaucho.isReady());
        const glm::mat4 gun = gaucho.getGun();
        const glm::vec3 muzzle(gun * glm::vec4(Revolver::MUZZLE, 1.0f)), barrel = -glm::normalize(glm::vec3(gun[2]));
        EXPECT_GT(glm::dot(barrel, glm::normalize(at - glm::vec3(gun[3]))), 0.995f) << to.x << " " << way.x << " " << way.y;
        EXPECT_GT(gun[1].y, 0.7f); // upright
        EXPECT_NEAR(muzzle.y - from.y, 1.5f, 0.35f);
        // he goes there where he wants, also backwards
        const glm::vec2 gone = flat(gaucho.getPos() - from);
        if (glm::length(way) < 0.1f) EXPECT_LT(glm::length(gone), 0.5f);
        else {
            EXPECT_GT(glm::dot(gone, way), 0.9f);
            EXPECT_GT(glm::dot(gone, way) / glm::length(gone), 0.85f);
        }
    }
    // it hangs down when he doesn't aim
    for (int i = 0; i < 90; ++i) step({}, nullptr);
    EXPECT_LT(-gaucho.getGun()[2].y, -0.6f);
    EXPECT_FALSE(gaucho.isReady());
    // and is put away before he gets on his horse
    ASSERT_TRUE(gaucho.takeGun(false));
    EXPECT_FALSE(gaucho.isArmed());
}

TEST(Revolver, HeAimsFromTheSaddleToo){
    auto ground = [](glm::vec2 p){ return 10.0f + 0.3f * std::sin(0.2f * p.x) * std::sin(0.17f * p.y); };
    Horse horse("../models/horse", WATER, ground);
    Gaucho gaucho("../models/gaucho", WATER, ground);
    horse.ridden = true;
    horse.place({0.0f, 0.0f}, 0.0f);
    EXPECT_FALSE(gaucho.isDrawn());
    ASSERT_TRUE(gaucho.takeGun(true));
    auto step = [&](float gas, float wheel, const glm::vec3* to){
        horse.steer(gas, wheel);
        horse.update(FRAME);
        const glm::vec3 at = to ? horse.getPos() + *to : glm::vec3(0.0f);
        if (to) gaucho.aim(at, true);
        gaucho.updateInSaddle(FRAME, horse);
        return at;
    };
    auto muzzleTo = [&](glm::vec3 at){ const glm::mat4 gun = gaucho.getGun(); return glm::dot(-glm::normalize(glm::vec3(gun[2])), glm::normalize(at - glm::vec3(gun[3]))); };
    for (float gas : {0.0f, 1.0f}) for (float angle = -2.25f; angle < 2.3f; angle += 0.45f) for (float high : {0.8f, 4.0f}){
        glm::vec3 at;
        for (int i = 0; i < 70; ++i){
            const float a = horse.getBody().heading + angle;
            const glm::vec3 to(18.0f * std::sin(a), high, -18.0f * std::cos(a));
            at = step(gas, 0.15f * gas, &to);
        }
        ASSERT_TRUE(Gaucho::canReach(horse.getBody().heading, at - gaucho.getShoulder())) << angle;
        EXPECT_TRUE(gaucho.isReady());
        EXPECT_GT(muzzleTo(at), 0.985f) << angle << " " << gas << " " << high;
        const glm::vec3 shoulder = horse.getPos() + glm::vec3(0.0f, 2.19f, 0.0f);
        EXPECT_LT(glm::distance(glm::vec3(gaucho.getGun()[3]), Gaucho::handAt(horse.getBody().heading, shoulder, glm::normalize(at - shoulder))), 0.50f) << angle << " " << gas;
        // he sits in the saddle, and the left hand has the reins
        EXPECT_LT(glm::distance(gaucho.getPose().getJoint(gaucho.getBody(), "Hips"), horse.getJoint("Hips")), 0.02f);
        if (std::fabs(angle) < 0.7f) EXPECT_LT(glm::distance(gaucho.getPose().getJoint(gaucho.getBody(), "HandL"), horse.getJoint("HandL")), 0.16f) << angle;
        EXPECT_LT(glm::distance(glm::vec3(gaucho.getGun()[3]), gaucho.getShoulder()), 0.95f);
    }
    EXPECT_GT(horse.getSpeed(), 5.0f); // it kept running
    EXPECT_FALSE(Gaucho::canReach(0.0f, {0.1f, 0.0f, 1.0f})); // behind his back

    // otherwise the revolver is above his thigh
    for (int i = 0; i < 60; ++i) step(0.0f, 0.0f, nullptr);
    EXPECT_FALSE(gaucho.isReady());
    const glm::vec3 hips = horse.getJoint("Hips"), hand(gaucho.getGun()[3]);
    EXPECT_LT(glm::distance(hips, hand), 0.55f);
    EXPECT_GT(hand.y, hips.y);
    ASSERT_TRUE(gaucho.takeGun(false));
    for (int i = 0; i < 30; ++i) step(0.0f, 0.0f, nullptr);
    EXPECT_FALSE(gaucho.isDrawn()); // now the horse has its rider again
}

TEST(Revolver, HisOwnHorseIsNeverHit){
    auto ground = [](glm::vec2){ return 10.0f; };
    Horse horse("../models/horse", WATER, ground);
    horse.ridden = true;
    horse.place({3.0f, -2.0f}, 50.0f);
    for (int i = 0; i < 30; ++i) horse.update(FRAME);
    const glm::vec3 shoulder = horse.getPos() + glm::vec3(0.0f, 2.19f, 0.0f);
    for (const char* part : {"Head", "Neck2", "Neck1", "Pelvis", "Chest"}) EXPECT_TRUE(horse.isInTheWay(shoulder, glm::normalize(horse.getJoint(part) - shoulder))) << part;
    EXPECT_TRUE(horse.isInTheWay(shoulder, glm::normalize(horse.getLips() - shoulder)));
    // but he can shoot at the fence next to it, and over its ears
    const glm::vec3 nose = horse.getDirection(), right = glm::normalize(glm::cross(nose, glm::vec3(0.0f, 1.0f, 0.0f)));
    for (float side : {-1.0f, 1.0f}) EXPECT_FALSE(horse.isInTheWay(shoulder, glm::normalize(right * side * 9.0f + nose * 4.0f - glm::vec3(0.0f, 1.1f, 0.0f))));
    // around him: a fence that is 1.1 m high, and something in the air
    int all = 0, blocked = 0;
    for (float angle = -2.3f; angle < 2.31f; angle += 0.1f) for (float away : {8.0f, 15.0f, 25.0f}) for (float high : {1.1f, 3.0f}){
        const float a = horse.getBody().heading + angle;
        const glm::vec3 at = horse.getPos() + glm::vec3(away * std::sin(a), high, -away * std::cos(a));
        const glm::vec3 hand = Gaucho::handAt(horse.getBody().heading, shoulder, glm::normalize(at - shoulder));
        ++all;
        if (!horse.isInTheWay(hand, glm::normalize(at - hand))) continue;
        ++blocked;
        ADD_FAILURE() << "blocked: " << angle << " to the right, " << away << " m away, " << high << " m high";
    }
    EXPECT_EQ(blocked, 0) << " of " << all;
}

TEST(Revolver, TheReinsStayWhenHeTakesItOut){
    const HorseModel::Data horse = HorseModel::load("../models/horse/horse.mesh"), man = HorseModel::load("../models/gaucho/gaucho.mesh");
    const int reins = horse.reins - horse.horse;
    EXPECT_EQ(reins, 2 * 272 * 3);
    EXPECT_EQ(man.reins, man.horse);
    auto boneOf = [&](const char* name){ for (size_t i = 0; i < horse.bones.size(); ++i) if (horse.bones[i].name == name) return (int)i; return -1; };
    const int allowed[] = {boneOf("Head"), boneOf("HandL"), boneOf("HandR")};
    for (int i = horse.horse; i < horse.reins; ++i){
        const HorseModel::Vertex& v = horse.vertices[horse.indices[i]];
        for (int k = 0; k < 4; ++k) if (v.weights[k] > 0) EXPECT_TRUE(std::count(allowed, allowed + 3, (int)v.bones[k]));
    }
}

TEST(Revolver, ClosesHisRightHandOnly){
    HorseModel::Data data = HorseModel::load("../models/gaucho/gaucho.mesh");
    const HorseModel::Data open = data;
    GauchoPose::closeHand(data);
    int moved = 0;
    for (size_t i = 0; i < data.vertices.size(); ++i){
        const glm::vec3 a = open.vertices[i].position, b = data.vertices[i].position;
        if (a == b) continue;
        ++moved;
        EXPECT_GT(a.x, 0.30f);
        EXPECT_LT(a.y, 0.87f);
        EXPECT_LT(glm::distance(b, GauchoPose::GRIP), 0.09f); // around the grip
    }
    EXPECT_GT(moved, 100);
}

TEST(Revolver, TheModelIsComplete){
    ShapeMesh mesh;
    ASSERT_TRUE(ShapeMesh::read("../models/revolver/revolver.mesh", "PART", {&mesh}));
    glm::vec3 lo(1e9f), hi(-1e9f);
    for (const ShapeMesh::Vertex& v : mesh.getVertices()){ lo = glm::min(lo, v.position); hi = glm::max(hi, v.position); }
    EXPECT_NEAR(hi.z - lo.z, 0.28f, 0.02f);
    EXPECT_NEAR(lo.z, Revolver::MUZZLE.z, 0.01f);
    EXPECT_FALSE(ShapeMesh::read("../models/revolver/revolver.mesh", "BUGY", {&mesh}));
}
