#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include "herds.h"
#include "homestead.h"
#include "homestead_models.h"
#include "rocks.h"
#include "savegame.h"
#include "trees.h"
#include "villages.h"

namespace {
    const char* DIRECTORY = "../models/horse";
    const float WATER = 5.0f, FRAME = 1.0f / 30.0f;

    float toLine(glm::vec2 p, glm::vec2 a, glm::vec2 b){
        const glm::vec2 d = b - a;
        return glm::distance(p, a + d * glm::clamp(glm::dot(p - a, d) / std::max(glm::dot(d, d), 1e-6f), 0.0f, 1.0f));
    }

    struct Built{
        glm::vec3 origin{Homestead::MEADOW.x, 0.0f, Homestead::MEADOW.y}, chimney{0.0f};
        ShapeMesh home, wreck;
        HomesteadModels::Obstacles fence, hull;
        Built(){
            HomesteadModels::buildHome(home, origin, fence, chimney);
            HomesteadModels::buildWreck(wreck, origin, hull);
        }
    };
    const Built& built(){ static const Built b; return b; }

    bool isBlocked(glm::vec2 p, float radius){
        for (const Boat::Obstacle& o : built().fence) if (toLine(p, o.a, o.b) < o.radius + radius) return true;
        return false;
    }

    // the real pasture and its fence, everything else is flat
    Herds::World atHome(){
        Herds::World w;
        w.ground = [](glm::vec2, float){ return 10.0f; };
        w.isKnown = [](glm::vec2){ return true; };
        w.isMeadow = [](glm::vec2 p){ return Homestead::isFree(p, 6.0f); };
        w.isPassable = [](glm::vec2 p){ return Homestead::toFence(p) > 0.8f && glm::distance(p, Homestead::CABIN) > 4.5f; };
        w.obstacles = [](glm::vec3 p, float within, std::vector<Boat::Obstacle>& found){ // more than it asks for, like in the game
            for (const Boat::Obstacle& o : built().fence) if (toLine({p.x, p.z}, o.a, o.b) < within + o.radius + 15.0f) found.push_back(o);
        };
        w.pasture = {&Homestead::isInside, Homestead::MEADOW, 30.0f, Homestead::OUTSIDE, Homestead::INSIDE};
        return w;
    }

    struct Ride{
        Herds herds;
        Herds::Player player;
        Ride() :herds(DIRECTORY, WATER, atHome()){ player.kind = Herds::Player::ON_FOOT; }

        glm::vec2 at() const { return {player.position.x, player.position.z}; }
        void stand(glm::vec2 p){ player.position = {p.x, 10.0f, p.y}; player.velocity = glm::vec3(0.0f); }
        // he looks at them, so that nobody is moved in secret
        void run(float seconds, const std::function<void()>& check = {}){
            for (float t = 0.0f; t < seconds; t += FRAME){
                player.position += player.velocity * FRAME;
                herds.update(FRAME, player.position, {0.0f, 0.0f, -1.0f}, player);
                if (check) check();
            }
        }
        void walk(glm::vec2 to, float speed, const std::function<void()>& check = {}){
            while (glm::distance(at(), to) > speed * FRAME * 1.5f){
                player.ahead = glm::normalize(to - at());
                player.velocity = glm::vec3(player.ahead.x, 0.0f, player.ahead.y) * speed;
                run(FRAME * 0.5f, check);
            }
            player.velocity = glm::vec3(0.0f);
        }
        Herds::Herd* wild(){
            for (auto& h : herds.getHerds()) if (h->mood != Herds::HOME && !h->horses.empty()) return h.get();
            return nullptr;
        }
        Herds::Herd* home(){
            for (auto& h : herds.getHerds()) if (h->mood == Herds::HOME) return h.get();
            return nullptr;
        }
        // one that follows him already waits in front of the gate
        size_t bringOne(){
            stand(Homestead::OUTSIDE + glm::vec2(4.0f, 60.0f));
            for (int k = 0; k < 60 && !wild(); ++k) run(1.0f);
            Herds::Herd* herd = wild();
            if (!herd) return 0;
            herd->mood = Herds::TAME;
            herd->follows = true;
            for (size_t i = 0; i < herd->horses.size(); ++i)
                herd->horses[i].horse->place(at() + glm::vec2(2.6f * (i % 3) - 2.6f, 4.0f + 3.5f * (i / 3)), 0.0f);
            return herd->horses.size();
        }
        void leadHome(const std::function<void()>& check = {}){
            walk(Homestead::OUTSIDE, 2.2f, check);
            walk(Homestead::INSIDE, 2.2f, check);
            walk(Homestead::MEADOW, 2.2f, check);
        }
    };
}

// ------------------------------------------------------------------------- the place

TEST(Homestead, IsDryAndFlat){
    for (float z = -572.0f; z < -512.0f; z += 2.0f) for (float x = 160.0f; x < 228.0f; x += 2.0f){
        const glm::vec2 p(x, z);
        if (!Homestead::isInside(p) && glm::distance(p, Homestead::CABIN) > 6.0f) continue;
        const float h = Village::height(p);
        EXPECT_GT(h, WATER + 1.5f) << x << " " << z;
        EXPECT_LT(std::fabs(Village::height(p + glm::vec2(1, 0)) - h) + std::fabs(Village::height(p + glm::vec2(0, 1)) - h), 0.35f) << x << " " << z;
    }
    EXPECT_NEAR(Village::height(Homestead::WRECK), WATER, 1.5f) << "the wreck lies at the shore";
}

TEST(Homestead, TheGateIsTheOnlyWayIn){
    const glm::vec2 a = Homestead::fence().back(), b = Homestead::fence().front(), gate = 0.5f * (a + b);
    EXPECT_TRUE(Homestead::isInside(Homestead::MEADOW));
    EXPECT_TRUE(Homestead::isInside(Homestead::INSIDE));
    EXPECT_FALSE(Homestead::isInside(Homestead::OUTSIDE));
    EXPECT_FALSE(Homestead::isInside(Homestead::CABIN));
    // from the middle in every direction
    int open = 0;
    for (int i = 0; i < 720; ++i){
        const float t = glm::radians(0.5f * i);
        const glm::vec2 d(std::sin(t), std::cos(t));
        bool blocked = false, throughGate = false;
        for (float r = 0.0f; r < 45.0f; r += 0.1f){
            const glm::vec2 p = Homestead::MEADOW + d * r, q = p + d * 0.1f;
            if (Homestead::isInside(p) == Homestead::isInside(q)) continue;
            blocked = isBlocked(p, 0.25f);
            throughGate = toLine(p, a, b) < 0.3f;
        }
        EXPECT_TRUE(blocked || throughGate) << i;
        open += !blocked;
    }
    EXPECT_GT(open, 0);
    // a horse has room in it
    for (float s = 0.0f; s <= 1.0f; s += 0.05f) EXPECT_FALSE(isBlocked(glm::mix(Homestead::OUTSIDE, Homestead::INSIDE, s), 0.9f)) << s;
    EXPECT_LT(glm::distance(gate, 0.5f * (Homestead::OUTSIDE + Homestead::INSIDE)), 2.0f);
}

TEST(Homestead, NothingElseStandsThere){
    int trees = 0;
    for (int y = -4; y <= 0; ++y) for (int x = -1; x <= 1; ++x){
        const glm::ivec2 cell(x, y);
        const Village v = Village::generate(cell, WATER);
        for (const auto& t : Forest::plant(cell, WATER, v).trees){
            ++trees;
            const glm::vec2 p(t.position.x, t.position.z);
            EXPECT_TRUE(Homestead::isFree(p)) << "a tree at " << p.x << " " << p.y;
        }
        for (const auto& r : Boulders::scatter(cell, WATER, v).rocks){
            const glm::vec2 p(r.position.x, r.position.z);
            EXPECT_TRUE(Homestead::isFree(p)) << "a rock at " << p.x << " " << p.y;
        }
    }
    EXPECT_GT(trees, 100);
}

TEST(Homestead, TheModelsAreClosedInTheirPlace){
    for (const ShapeMesh* m : {&built().home, &built().wreck}){
        ASSERT_GT(m->getVertices().size(), 3000u);
        EXPECT_LT(m->getVertices().size(), 200000u);
        for (const ShapeMesh::Vertex& v : m->getVertices()){
            ASSERT_TRUE(std::isfinite(v.position.x + v.position.y + v.position.z));
            ASSERT_NEAR(glm::length(v.normal), 1.0f, 0.02f);
            const glm::vec3 p = v.position + built().origin;
            const float ground = Village::height({p.x, p.z});
            ASSERT_GT(p.y, ground - 5.0f);
            ASSERT_LT(p.y, ground + 20.0f);
        }
    }
    EXPECT_GT(built().chimney.y, Village::height(Homestead::CABIN) + 4.0f);
}

// ------------------------------------------------------------------------- the horses come home

TEST(Pasture, WildOnesStayOutside){
    Ride r;
    r.stand(Homestead::OUTSIDE);
    r.run(20.0f, [&]{ for (auto& h : r.herds.getHerds()) for (const Herds::Wild& w : h->horses) ASSERT_FALSE(Homestead::isInside(w.at())); });
    EXPECT_EQ(r.home(), nullptr);
    EXPECT_TRUE(r.herds.getSettled().empty());
}

TEST(Pasture, AHerdThatFollowsHimStaysThere){
    Ride r;
    const size_t count = r.bringOne();
    ASSERT_GE(count, 4u);
    const Herds::Cell cell = r.wild()->cell;
    EXPECT_TRUE(r.herds.isFollowed());
    bool came = false;
    auto look = [&]{ came |= r.herds.cameHome(); };
    r.leadHome(look);
    r.run(25.0f, look);
    EXPECT_TRUE(came);
    EXPECT_FALSE(r.herds.isFollowed());
    ASSERT_NE(r.home(), nullptr);
    EXPECT_EQ(r.home()->horses.size(), count);
    EXPECT_EQ(r.herds.getSettled(), std::vector<Herds::Cell>{cell});

    // everybody finds the gate, and he can leave without them
    r.walk(Homestead::INSIDE, 2.2f);
    r.walk(Homestead::OUTSIDE, 2.2f);
    r.walk(Homestead::OUTSIDE + glm::vec2(4.0f, 40.0f), 2.2f);
    r.run(40.0f);
    float moved = 0.0f;
    const glm::vec2 before = r.home()->horses[1].at();
    r.run(120.0f, [&]{
        for (const Herds::Wild& w : r.home()->horses) ASSERT_TRUE(Homestead::isInside(w.at())) << w.at().x << " " << w.at().y;
        moved = std::max(moved, glm::distance(before, r.home()->horses[1].at()));
    });
    EXPECT_GT(moved, 3.0f) << "they graze here and there";
    // they are no longer afraid, not even of a galloping horse
    r.player.kind = Herds::Player::RIDING;
    r.walk(Homestead::OUTSIDE, 9.0f);
    EXPECT_EQ(r.home()->mood, Herds::HOME);
    // and the map doesn't show them as wild ones
    for (const Herds::Sight& s : r.herds.findAround(Homestead::MEADOW, 1500.0f)) EXPECT_FALSE(Homestead::isInside(s.position));
}

TEST(Pasture, StaysTheirHome){
    Ride r;
    ASSERT_GE(r.bringOne(), 4u);
    r.leadHome();
    r.run(10.0f);
    ASSERT_NE(r.home(), nullptr);
    const size_t count = r.home()->horses.size();
    const std::vector<Herds::Cell> saved = r.herds.getSettled();
    // far away and back again
    r.stand({5000.0f, 5000.0f});
    r.run(3.0f);
    EXPECT_EQ(r.home(), nullptr);
    r.stand(Homestead::OUTSIDE);
    r.run(3.0f);
    ASSERT_NE(r.home(), nullptr);
    EXPECT_EQ(r.home()->horses.size(), count);
    for (const Herds::Wild& w : r.home()->horses) EXPECT_TRUE(Homestead::isInside(w.at()));

    // the next time the game is started
    Ride next;
    next.herds.settle(saved);
    next.stand(Homestead::OUTSIDE);
    next.run(3.0f);
    ASSERT_NE(next.home(), nullptr);
    EXPECT_EQ(next.home()->horses.size(), count);
    for (auto& h : next.herds.getHerds()) EXPECT_TRUE(h->mood == Herds::HOME || h->cell != saved[0]) << "not a second time where they lived";
    EXPECT_FALSE(next.herds.cameHome()) << "that is no news";

    next.herds.release();
    next.run(1.0f);
    EXPECT_EQ(next.home(), nullptr);
    EXPECT_TRUE(next.herds.getSettled().empty());
}

TEST(Pasture, HasRoomForManyButNotForAll){
    Herds::World w = atHome();
    Ride r;
    std::vector<Herds::Cell> cells;
    for (int x = 0; x < 9 && cells.size() < 5; ++x){
        glm::vec2 home;
        if (r.herds.findHome({40 + x, 40}, home)) cells.push_back({40 + x, 40});
    }
    ASSERT_EQ(cells.size(), 5u);
    r.herds.settle(cells);
    r.stand(Homestead::OUTSIDE);
    r.run(3.0f);
    ASSERT_NE(r.home(), nullptr);
    EXPECT_EQ(r.home()->from.size(), 5u);
    const auto& horses = r.home()->horses;
    for (size_t i = 0; i < horses.size(); ++i){
        EXPECT_LT(horses[i].mother, (int)i) << "a foal stands next to its own mother";
        EXPECT_TRUE(Homestead::isInside(horses[i].at()));
    }
    r.run(60.0f, [&]{ for (const Herds::Wild& h : horses) ASSERT_TRUE(Homestead::isInside(h.at())) << h.at().x << " " << h.at().y; });
}

// ------------------------------------------------------------------------- the savegame

TEST(Savegame, RemembersTheHerds){
    const std::string file = "test_savegame.txt";
    std::remove(file.c_str());
    Savegame a, b;
    EXPECT_FALSE(b.read(file));
    a.herds = {{0, -1}, {-3, 12}};
    ASSERT_TRUE(a.write(file));
    ASSERT_TRUE(b.read(file));
    EXPECT_EQ(a.herds, b.herds);
    a.herds.clear();
    ASSERT_TRUE(a.write(file)) << "it replaces the old one";
    ASSERT_TRUE(b.read(file));
    EXPECT_TRUE(b.herds.empty());

    b.herds = {{1, 1}};
    std::ofstream(file) << "horses 1\nhome 4";
    EXPECT_FALSE(b.read(file));
    EXPECT_EQ(b.herds.size(), 1u) << "a broken one changes nothing";
    std::remove(file.c_str());
}
