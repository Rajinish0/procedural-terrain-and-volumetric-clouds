#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include "herds.h"

namespace {
    const char* DIRECTORY = "../models/horse";
    const float WATER = 5.0f, FRAME = 1.0f / 30.0f;

    // a wide meadow without anything
    Herds::World meadow(){
        Herds::World w;
        w.ground = [](glm::vec2, float){ return 10.0f; };
        w.isKnown = w.isMeadow = w.isPassable = [](glm::vec2){ return true; };
        return w;
    }

    struct Scene{
        Herds herds;
        Herds::Player player;
        Herds::Herd* herd = nullptr;

        explicit Scene(Herds::World w = meadow()) :herds(DIRECTORY, WATER, w){
            glm::ivec2 cell(0);
            glm::vec2 home;
            while (!herds.findHome(cell, home)) ++cell.x;
            player.kind = Herds::Player::ON_FOOT;
            stand(home + glm::vec2(100.0f, 0.0f));
            run(2.0f);
            for (auto& h : herds.getHerds()) if (h->cell == std::make_pair(cell.x, cell.y)) herd = h.get();
        }
        void stand(glm::vec2 p){ player.position = {p.x, 10.0f, p.y}; }
        glm::vec2 at() const { return {player.position.x, player.position.z}; }
        void run(float seconds, const std::function<void()>& check = {}){
            for (float t = 0.0f; t < seconds; t += FRAME){
                player.position += player.velocity * FRAME;
                herds.update(FRAME, player.position, {0.0f, 0.0f, -1.0f}, player);
                if (check) check();
            }
        }
        float distance() const {
            float d = 1e9f;
            for (const Herds::Wild& w : herd->horses) d = std::min(d, glm::distance(w.at(), at()));
            return d;
        }
        // to that distance from the nearest horse, straight towards the herd
        void approach(float speed, float until, float seconds){
            for (float t = 0.0f; t < seconds && distance() > until; t += FRAME){
                const glm::vec2 d = glm::normalize(herd->middle() - at());
                player.velocity = glm::vec3(d.x, 0.0f, d.y) * speed;
                player.ahead = d;
                run(FRAME * 0.5f);
            }
            player.velocity = glm::vec3(0.0f);
        }
        const Horse* lead() const { return herd->horses.front().horse.get(); }
        bool tame(){
            approach(1.5f, 20.0f, 90.0f);
            for (float t = 0.0f; t < 90.0f && glm::distance(herd->horses.front().at(), at()) > 2.6f; t += 1.0f) run(1.0f);
            player.visits = lead();
            run(1.0f);
            if (herd->mood == Herds::TAME) return false; // he hasn't touched it yet
            player.strokes = true;
            run(Herds::WON + 0.5f);
            player.visits = nullptr;
            player.strokes = false;
            return herd->mood == Herds::TAME;
        }
    };
}

TEST(HorseModel, SimplerOnesWithoutASaddle){
    const HorseModel::Data data = HorseModel::load(std::string(DIRECTORY) + "/horse.mesh");
    size_t before = data.horse;
    for (int detail = 0; detail < HorseModel::DETAILS; ++detail){
        const std::vector<uint16_t> triangles = HorseModel::bare(data, detail);
        ASSERT_FALSE(triangles.empty());
        ASSERT_EQ(triangles.size() % 3, 0u);
        EXPECT_LT(triangles.size(), before * (detail ? 0.6 : 0.8)) << detail;
        before = triangles.size();
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (uint16_t i : triangles){
            ASSERT_LT(i, data.vertices.size());
            const HorseModel::Vertex& v = data.vertices[i];
            ASSERT_TRUE(v.layer < 1.5f || v.layer == 3.0f) << "no saddle, no metal and no rider";
            lo = glm::min(lo, v.position);
            hi = glm::max(hi, v.position);
        }
        EXPECT_NEAR(lo.y, 0.0f, 0.12f);
        EXPECT_NEAR(hi.y, 1.95f, 0.12f);
        EXPECT_GT(hi.z - lo.z, 2.6f);
    }
}

TEST(Horse, AFoalStandsOnTheGround){
    auto ground = [](glm::vec2 p){ return 10.0f + 0.1f * p.x; };
    Horse foal(DIRECTORY, WATER, ground);
    foal.size = 0.6f;
    foal.saddled = false;
    foal.place({40.0f, -30.0f}, 30.0f);
    EXPECT_NEAR(foal.getSkin("Head", {0.0f, 1.80f, -1.27f}).y - foal.getPos().y, 0.6f * 1.9f, 0.25f);
    int steps = 0;
    for (int i = 0; i < 300; ++i){
        foal.steer(foal.getSpeed() < 2.5f ? 1.0f : 0.0f, 0.0f);
        foal.update(1.0f / 60.0f);
        HorsePose::Step step;
        while (foal.stepped(step)){
            ++steps;
            EXPECT_NEAR(step.position.y, ground({step.position.x, step.position.z}), 0.02f);
            EXPECT_LT(glm::distance(step.position, foal.getPos()), 1.4f);
        }
    }
    EXPECT_GT(steps, 10);
}

TEST(Herds, LiveAtTheSamePlaceInMostCells){
    Herds a(DIRECTORY, WATER, meadow()), b(DIRECTORY, WATER, meadow());
    int found = 0;
    for (int y = -5; y < 5; ++y) for (int x = -5; x < 5; ++x){
        glm::vec2 p(0.0f), q(0.0f);
        const bool there = a.findHome({x, y}, p);
        EXPECT_EQ(there, b.findHome({x, y}, q));
        EXPECT_EQ(p, q);
        if (!there) continue;
        ++found;
        EXPECT_EQ(glm::floor(p / Herds::CELL), glm::vec2(x, y));
    }
    EXPECT_GT(found, 60);
    EXPECT_LT(found, 95);
}

TEST(Herds, NoneWithoutAMeadow){
    Herds::World w = meadow();
    w.isMeadow = [](glm::vec2){ return false; };
    Herds herds(DIRECTORY, WATER, w);
    for (int i = 0; i < 60; ++i) herds.update(FRAME, glm::vec3(0.0f), {0.0f, 0.0f, -1.0f}, {});
    EXPECT_TRUE(herds.getHerds().empty());
}

TEST(Herds, GrazeTogether){
    Scene s;
    ASSERT_TRUE(s.herd);
    EXPECT_GE((int)s.herd->horses.size(), Herds::FEWEST);
    EXPECT_LE((int)s.herd->horses.size(), Herds::MOST);
    float moved = 0.0f, fastest = 0.0f;
    const glm::vec2 start = s.herd->horses[1].at();
    s.run(240.0f, [&]{
        moved = std::max(moved, glm::distance(s.herd->horses[1].at(), start));
        for (size_t i = 0; i < s.herd->horses.size(); ++i){
            const Herds::Wild& w = s.herd->horses[i];
            if (w.mother < 0) fastest = std::max(fastest, w.horse->getSpeed());
            ASSERT_LT(glm::distance(w.at(), s.herd->home), 75.0f);
            for (size_t k = 0; k < i; ++k) ASSERT_GT(glm::distance(w.at(), s.herd->horses[k].at()), 0.5f);
        }
    });
    EXPECT_EQ(s.herd->mood, Herds::PEACEFUL);
    EXPECT_GT(moved, 3.0f);
    EXPECT_LT(fastest, 2.5f);
}

TEST(Herds, RunAwayFromAGallop){
    Scene s;
    ASSERT_TRUE(s.herd);
    s.player.kind = Herds::Player::RIDING;
    s.approach(11.0f, 12.0f, 6.5f);
    s.run(3.0f);
    EXPECT_EQ(s.herd->mood, Herds::FLEEING);
    float fastest = 0.0f;
    s.run(25.0f, [&]{ for (const Herds::Wild& w : s.herd->horses) fastest = std::max(fastest, w.horse->getSpeed()); });
    EXPECT_GT(fastest, 8.0f);
    EXPECT_GT(s.distance(), 50.0f);
    EXPECT_NE(s.herd->mood, Herds::FLEEING) << "they calm down";
    for (const Herds::Wild& w : s.herd->horses) EXPECT_LT(glm::distance(w.at(), s.herd->middle()), 35.0f) << "they stay together";
}

TEST(Herds, RunAwayFromALowAirplaneOnly){
    for (float height : {150.0f, 40.0f}){
        Scene s;
        ASSERT_TRUE(s.herd);
        s.player.kind = Herds::Player::FLYING;
        const glm::vec2 m = s.herd->middle();
        s.player.position = {m.x - 160.0f, 10.0f + height, m.y};
        s.player.velocity = {40.0f, 0.0f, 0.0f};
        bool fled = false;
        s.run(7.0f, [&]{ fled |= s.herd->mood == Herds::FLEEING; });
        EXPECT_EQ(fled, height < 100.0f) << height;
    }
}

TEST(Herds, TheLeadHorseComesToWhoIsPatient){
    Scene s;
    ASSERT_TRUE(s.herd);
    s.approach(1.5f, 20.0f, 90.0f);
    EXPECT_NE(s.herd->mood, Herds::FLEEING);
    EXPECT_FALSE(s.herds.friendly(s.at(), 8.0f));
    float closest = 1e9f;
    for (float t = 0.0f; t < 90.0f && closest > 2.6f; t += FRAME)
        s.run(FRAME * 0.5f, [&]{ closest = std::min(closest, glm::distance(s.herd->horses.front().at(), s.at())); });
    EXPECT_LT(closest, 2.6f);
    EXPECT_GT(closest, 1.0f);
    EXPECT_EQ(s.herds.friendly(s.at(), 5.0f), s.lead());
    EXPECT_NE(s.herd->mood, Herds::TAME);
}

TEST(Herds, FollowAfterTheLeadHorseWasStroked){
    Scene s;
    ASSERT_TRUE(s.herd && s.tame());
    // around a curve, first at a walk and then at a gallop
    s.player.kind = Herds::Player::RIDING;
    float heading = 0.0f, speed = 0.0f;
    for (float t = 0.0f; t < 50.0f; t += FRAME){
        heading += (std::fmod(t, 20.0f) < 5.0f ? 0.35f : 0.0f) * FRAME;
        speed = std::min(speed + 1.5f * FRAME, t < 20.0f ? 3.0f : 12.0f);
        s.player.ahead = {std::sin(heading), -std::cos(heading)};
        s.player.velocity = glm::vec3(s.player.ahead.x, 0.0f, s.player.ahead.y) * speed;
        s.run(FRAME * 0.5f);
    }
    for (const Herds::Wild& w : s.herd->horses){
        EXPECT_LT(glm::distance(w.at(), s.at()), 45.0f);
        EXPECT_GT(w.horse->getSpeed(), 8.0f);
    }
    // and they graze around him when he rests
    s.player.velocity = glm::vec3(0.0f);
    s.run(30.0f);
    EXPECT_TRUE(s.herd->rests);
    for (const Herds::Wild& w : s.herd->horses){
        EXPECT_LT(glm::distance(w.at(), s.at()), 24.0f);
        EXPECT_GT(glm::distance(w.at(), s.at()), 0.8f);
    }
}

// first he rides in circles, then away
TEST(Herds, DontRunHisCirclesAgain){
    Scene s;
    ASSERT_TRUE(s.herd && s.tame());
    s.player.kind = Herds::Player::RIDING;
    float heading = 0.0f, furthest = 0.0f;
    for (float t = 0.0f; t < 34.0f; t += FRAME){
        heading += (t < 14.0f ? 0.8f : 0.0f) * FRAME;
        s.player.ahead = {std::sin(heading), -std::cos(heading)};
        s.player.velocity = glm::vec3(s.player.ahead.x, 0.0f, s.player.ahead.y) * (t < 14.0f ? 4.0f : std::min(4.0f + 1.5f * (t - 14.0f), 10.0f));
        s.run(FRAME * 0.5f);
        if (t > 26.0f) for (const Herds::Wild& h : s.herd->horses) furthest = std::max(furthest, glm::distance(h.at(), s.at()));
    }
    EXPECT_LT(furthest, 42.0f);
}

// he rides along a beach, and on his left the water begins
TEST(Herds, DontRunThroughTheWaterNextToHim){
    Herds::World w = meadow();
    float shore = -1e9f;
    w.ground = [&](glm::vec2 p, float){ return 5.05f + 0.35f * glm::clamp(p.x - shore, -2.0f, 14.0f); };
    Scene s(w);
    ASSERT_TRUE(s.herd && s.tame());
    s.run(4.0f);
    // everybody is on the land when he starts, and he is the closest one to the water
    float left = s.at().x;
    for (const Herds::Wild& h : s.herd->horses) left = std::min(left, h.at().x);
    s.stand({left - 1.0f, s.at().y});
    shore = s.at().x - 0.8f;
    s.player.kind = Herds::Player::RIDING;
    s.player.velocity = {0.0f, 0.0f, -9.0f};
    s.run(25.0f);
    for (const Herds::Wild& h : s.herd->horses) EXPECT_LT(glm::distance(h.at(), s.at()), 40.0f);
}

// a bridge over deep water that is only 4 m wide
TEST(Herds, FollowOverABridge){
    Herds::World w = meadow();
    float bridge = -1e9f; // where it begins, towards -z
    glm::vec2 middle(0.0f);
    auto isOver = [&](glm::vec2 p){ return p.y < bridge && p.y > bridge - 60.0f; };
    w.ground = [&](glm::vec2 p, float feet){ return !isOver(p) ? 10.0f : std::fabs(p.x - middle.x) < 2.0f && feet > 7.0f ? 10.0f : 0.0f; };
    w.isPassable = w.isMeadow = [&](glm::vec2 p){ return !isOver(p); };
    w.obstacles = [&](glm::vec3 p, float, std::vector<Boat::Obstacle>& obstacles){ // the railings
        if (p.z < bridge + 10.0f && p.z > bridge - 70.0f)
            for (float side : {-2.0f, 2.0f}) obstacles.push_back({{middle.x + side, bridge}, {middle.x + side, bridge - 60.0f}, 0.1f});
    };
    Scene s(w);
    ASSERT_TRUE(s.herd && s.tame());
    s.run(4.0f);
    middle = s.at();
    bridge = middle.y - 45.0f;
    s.player.kind = Herds::Player::RIDING;
    s.player.ahead = {0.0f, -1.0f};
    s.player.velocity = {0.0f, 0.0f, -4.0f};
    s.run(35.0f, [&]{ for (const Herds::Wild& h : s.herd->horses) ASSERT_GT(h.horse->getPos().y, 9.0f) << "nobody falls into the water"; });
    s.player.velocity = glm::vec3(0.0f);
    s.run(12.0f);
    for (const Herds::Wild& h : s.herd->horses) EXPECT_LT(h.at().y, bridge - 55.0f);
}

TEST(Herds, WaitWhereTheyWereLeft){
    Scene s;
    ASSERT_TRUE(s.herd && s.tame());
    s.run(5.0f);
    const glm::vec2 left = s.herd->middle();
    const std::pair<int, int> cell = s.herd->cell;
    s.player.kind = Herds::Player::FLYING;
    s.player.position = {left.x + 3000.0f, 200.0f, left.y};
    s.run(10.0f);
    s.player.kind = Herds::Player::ON_FOOT;
    s.stand(left + glm::vec2(60.0f, 0.0f));
    s.run(5.0f);
    int same = 0;
    for (const auto& h : s.herds.getHerds()) if (h->cell == cell){
        ++same;
        EXPECT_EQ(h->mood, Herds::TAME);
        EXPECT_LT(glm::distance(h->middle(), left), 50.0f);
    }
    EXPECT_EQ(same, 1) << "and no second one appears where they lived";
}

TEST(Herds, TheMapShowsWhereTheyLive){
    Scene s;
    ASSERT_NE(s.herd, nullptr);
    s.run(1.5f); // it looks for the ones further away too, one at a time
    std::vector<Herds::Sight> sights = s.herds.findAround(s.at(), 1500.0f);
    int same = 0, homes = 0;
    for (const Herds::Sight& a : sights) for (const Herds::Sight& b : sights) same += glm::distance(a.position, b.position) < 1.0f;
    EXPECT_EQ(same, (int)sights.size()); // every herd only once
    const glm::ivec2 middle(glm::floor(s.at() / Herds::CELL));
    for (int y = -2; y <= 2; ++y) for (int x = -2; x <= 2; ++x){
        glm::vec2 home;
        homes += s.herds.findHome(middle + glm::ivec2(x, y), home) && glm::distance(home, s.at()) < 1500.0f;
    }
    EXPECT_EQ((int)sights.size(), homes);
    for (const Herds::Sight& a : sights) EXPECT_FALSE(a.tame);

    // where it is now and not where it lives
    const glm::vec2 now = s.herd->middle();
    EXPECT_EQ(std::count_if(sights.begin(), sights.end(), [&](const Herds::Sight& a){ return glm::distance(a.position, now) < 0.1f; }), 1);
    ASSERT_TRUE(s.tame());
    int tame = 0;
    for (const Herds::Sight& a : s.herds.findAround(s.at(), 60.0f)) tame += a.tame;
    EXPECT_EQ(tame, 1);
    s.herds.enabled = false;
    EXPECT_TRUE(s.herds.findAround(s.at(), 1500.0f).empty());
}
