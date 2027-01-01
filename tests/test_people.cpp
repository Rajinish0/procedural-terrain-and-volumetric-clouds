#include <gtest/gtest.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <set>
#include <thread>
#include "people.h"
#include "riders.h"

namespace {
    const float WATER = 5.0f, FRAME = 1.0f / 30.0f;
    const char* DIRECTORY = "../models/people";
    const char* HORSE = "../models/horse";

    // the village with the most houses among some
    const Village& village(){
        static const Village v = []{
            glm::ivec2 best(0);
            size_t most = 0;
            for (int x = -4; x < 4; ++x)
                for (int y = -4; y < 4; ++y){
                    const Village other = Village::generate({x, y}, WATER, true); // only the plan, that is fast
                    if (other.exists && other.buildings[Village::HOUSE].size() > most){ most = other.buildings[Village::HOUSE].size(); best = {x, y}; }
                }
            return Village::generate(best, WATER);
        }();
        return v;
    }
    // between the walls
    bool isInHouse(const Village& v, glm::vec2 p){
        for (int type : {Village::HOUSE, Village::TOWER})
            for (const Village::Building& b : v.buildings[type]){
                const glm::vec2 way = p - glm::vec2(b.position.x, b.position.z), front(std::sin(b.yaw), std::cos(b.yaw)), right(front.y, -front.x);
                if (std::fabs(glm::dot(way, right)) < 0.5f * b.size.x && std::fabs(glm::dot(way, front)) < 0.5f * b.size.z) return true;
            }
        return false;
    }
    glm::vec2 centerOf(const Village& v){ return {v.center.x, v.center.z}; }

    People::World worldOf(const Village& v){
        People::World w;
        const glm::ivec2 home(glm::floor(centerOf(v) / Village::CELL));
        w.ground = [&v](glm::vec2 p){ const float land = Village::height(p); return std::max(land, v.pierAt(p, land)); };
        w.village = [&v, home](glm::ivec2 c){ return c == home ? &v : nullptr; };
        return w;
    }

    struct Scene{
        const Village& v = village();
        People people{DIRECTORY, WATER, worldOf(v), 7};
        People::Player player;
        float outside = 1.0f;
        Scene(){
            const auto start = std::chrono::steady_clock::now();
            do { people.update(FRAME, v.center, player, outside); std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
            while (people.count() == 0 && std::chrono::steady_clock::now() - start < std::chrono::seconds(20));
        }
        void run(float seconds, const std::function<void()>& check = {}){
            for (float t = 0.0f; t < seconds; t += FRAME){
                people.update(FRAME, v.center, player, outside);
                if (check) check();
            }
        }
    };
}

TEST(PeopleModels, FilesAreComplete){
    std::vector<std::string> first;
    for (const char* name : {"fisher", "old_man", "young_man", "woman", "old_woman", "child"}){
        const HorseModel::Data data = HorseModel::load(std::string(DIRECTORY) + "/" + name + ".mesh");
        ASSERT_EQ(data.bones.size(), 19u) << name;
        ASSERT_GT(data.horse, 0) << name;
        ASSERT_LT(data.horse, (int)data.indices.size()) << name;
        EXPECT_LT((int)data.indices.size() - data.horse, data.horse / 2) << name << ": the far one should be simpler";
        for (const HorseModel::Vertex& v : data.vertices) ASSERT_EQ(v.weights.x + v.weights.y + v.weights.z + v.weights.w, 255) << name;
        for (uint16_t i : data.indices) ASSERT_LT(i, data.vertices.size());
        std::vector<std::string> names;
        for (const auto& bone : data.bones) names.push_back(bone.name);
        if (first.empty()) first = names;
        EXPECT_EQ(names, first) << name; // all of them use the same recordings
    }
    EXPECT_EQ(GauchoPose::load(std::string(DIRECTORY) + "/people.clips", 19).size(), 4u);
}

TEST(Footpaths, LeadToEveryDoorWithoutHousesAndWater){
    const Village& v = village();
    ASSERT_GE(v.places.size(), 6u);
    const Footpaths paths(v, WATER);
    int found = 0;
    for (const Village::Place& place : v.places){
        const std::vector<glm::vec2> way = paths.find(v.places[0].position, place.position);
        if (way.empty()) continue;
        ++found;
        EXPECT_LT(glm::distance(way.back(), place.position), 0.01f);
        glm::vec2 last = v.places[0].position;
        for (size_t i = 0; i + 1 < way.size(); ++i){
            EXPECT_LT(glm::distance(last, way[i]), 5.0f);
            ASSERT_FALSE(isInHouse(v, way[i]));
            EXPECT_GT(Village::height(way[i]), WATER);
            last = way[i];
        }
    }
    EXPECT_GE(found, (int)v.places.size() * 2 / 3);
}

TEST(Footpaths, NoWayIntoTheSea){
    const Village& v = village();
    const Footpaths paths(v, WATER);
    EXPECT_TRUE(paths.find(v.places[0].position, centerOf(v) + glm::vec2(5000.0f)).empty());
}

TEST(People, WalkAroundOnTheGround){
    Scene s;
    ASSERT_GE(s.people.count(), 4);
    std::set<int> doings;
    float farthest = 0.0f;
    std::vector<glm::vec2> before;
    s.people.forEach([&](const People::Person& p){ before.push_back(p.at()); });
    s.run(90.0f, [&]{
        s.people.forEach([&](const People::Person& p){
            doings.insert(p.doing);
            const glm::vec2 at = p.at();
            if (testing::Test::HasFatalFailure()) return;
            ASSERT_TRUE(std::isfinite(at.x) && std::isfinite(p.body.position.y));
            const float land = Village::height(at);
            if (p.doing != People::ENTERING) ASSERT_NEAR(p.body.position.y, std::max(land, s.v.pierAt(at, land)), 0.65f);
            ASSERT_GT(p.body.position.y, WATER - 0.1f) << "nobody swims";
            // they come out of the door and then they stay outside
            if (isInHouse(s.v, at) && p.doing != People::ENTERING) ASSERT_TRUE(p.doing == People::WALKING && p.next == 0) << p.doing;
        });
    });
    s.people.forEach([&](const People::Person& p){ for (glm::vec2 b : before) farthest = std::max(farthest, glm::distance(p.at(), b)); });
    EXPECT_GT(farthest, 10.0f);
    EXPECT_TRUE(doings.count(People::WALKING));
    EXPECT_TRUE(doings.count(People::STANDING));
    EXPECT_TRUE(doings.count(People::TALKING));
}

TEST(People, GoHomeAtNight){
    Scene s;
    const int day = s.people.count();
    ASSERT_GE(day, 4);
    s.outside = 0.0f;
    s.run(240.0f);
    EXPECT_LE(s.people.count(), day / 4);
    s.outside = 1.0f;
    s.run(120.0f);
    EXPECT_GE(s.people.count(), day / 2);
}

TEST(People, OnlyWaveBack){
    Scene s;
    ASSERT_GE(s.people.count(), 4);
    bool waved = false;
    auto look = [&]{ s.people.forEach([&](const People::Person& p){ waved |= p.pose.isWaving(); }); };
    for (int i = 0; i < 3; ++i){
        // in front of somebody
        s.people.forEach([&](const People::Person& p){
            if (p.doing == People::ENTERING) return;
            const glm::vec2 at = p.at() + glm::vec2(std::sin(p.body.heading), -std::cos(p.body.heading)) * 5.0f;
            s.player.position = {at.x, p.body.position.y, at.y};
        });
        s.run(8.0f, look);
    }
    EXPECT_FALSE(waved);
}

TEST(People, TurnAroundWhenTheyAreGreeted){
    Scene s;
    s.run(9.0f);
    // behind somebody
    const People::Person* one = nullptr;
    s.people.forEach([&](const People::Person& p){ if (!one && p.doing == People::STANDING) one = &p; });
    ASSERT_TRUE(one);
    const glm::vec2 at = one->at() - glm::vec2(std::sin(one->body.heading), -std::cos(one->body.heading)) * 6.0f;
    s.player.position = {at.x, one->body.position.y, at.y};
    s.player.greets = true;
    s.run(1.0f);
    s.player.greets = false;
    bool waved = false;
    s.run(4.0f, [&]{ waved |= one->pose.isWaving(); });
    EXPECT_TRUE(waved);
    // and the next time again, without a long pause
    s.run(3.0f);
    ASSERT_FALSE(one->pose.isWaving());
    s.player.position = glm::vec3(one->at().x + 3.0f, one->body.position.y, one->at().y);
    s.player.greets = true;
    s.run(1.0f);
    s.player.greets = false;
    waved = false;
    s.run(4.0f, [&]{ waved |= one->pose.isWaving(); });
    EXPECT_TRUE(waved);
}

TEST(People, NobodyWithoutAVillage){
    People::World w;
    w.ground = [](glm::vec2){ return 10.0f; };
    w.village = [](glm::ivec2) -> const Village* { return nullptr; };
    People people(DIRECTORY, WATER, w, 1);
    for (int i = 0; i < 60; ++i) people.update(FRAME, glm::vec3(0.0f), {}, 1.0f);
    EXPECT_EQ(people.count(), 0);
}

namespace {
    Riders::World meadow(){
        Riders::World w;
        w.ground = [](glm::vec2){ return 10.0f; };
        w.isRideable = [](glm::vec2 p){ return glm::length(p - glm::vec2(60.0f, 0.0f)) > 25.0f; }; // around a lake
        return w;
    }
}

TEST(Riders, ComeCloseAndWaveBack){
    Riders riders(HORSE, WATER, meadow(), 3);
    People::Player player;
    player.position = {0.0f, 10.0f, 0.0f};
    player.half = 1.1f;
    float closest = 1e9f, fastest = 0.0f;
    bool waved = false, before = false;
    for (float t = 0.0f; t < 240.0f; t += FRAME){
        player.greets = t > 120.0f && std::fmod(t, 4.0f) < 1.1f;
        riders.update(FRAME, player, {0.0f, -1.0f}, 2);
        ASSERT_LE(riders.getRiders().size(), 2u);
        for (Riders::Rider& r : riders.getRiders()){
            const glm::vec3 p = r.horse->getPos();
            const float away = glm::length(glm::vec2(p.x, p.z));
            closest = std::min(closest, away);
            fastest = std::max(fastest, r.horse->getSpeed());
            (t < 120.0f ? before : waved) |= r.horse->getPose().isWaving();
            ASSERT_GT(away, 0.9f) << "not into the player";
        }
    }
    EXPECT_LT(closest, 30.0f);
    EXPECT_LT(fastest, 6.0f);
    EXPECT_FALSE(before);
    EXPECT_TRUE(waved);
}

TEST(Riders, LeaveWhenTheyAreNotWanted){
    Riders riders(HORSE, WATER, meadow(), 5);
    People::Player player;
    player.position = {0.0f, 10.0f, 0.0f};
    for (float t = 0.0f; t < 20.0f; t += FRAME) riders.update(FRAME, player, {0.0f, -1.0f}, 2);
    ASSERT_FALSE(riders.getRiders().empty());
    riders.enabled = false;
    riders.update(FRAME, player, {0.0f, -1.0f}, 2);
    EXPECT_TRUE(riders.getRiders().empty());
}

TEST(Village, OneCanWalkOnThePiers){
    const Village& v = village();
    ASSERT_FALSE(v.buildings[Village::PIER].empty());
    for (const Village::Building& b : v.buildings[Village::PIER]){
        const glm::vec2 start(b.position.x, b.position.z), out(std::sin(b.yaw), std::cos(b.yaw)), side(out.y, -out.x);
        const glm::vec2 middle = start + out * (0.5f * b.size.z);
        EXPECT_FLOAT_EQ(v.pierAt(middle, -3.0f), b.position.y);
        EXPECT_LT(v.pierAt(middle + side * 3.0f, -3.0f), -999.0f);
        EXPECT_LT(v.pierAt(start + out * (b.size.z + 1.0f), -3.0f), -999.0f);
        // no step at the beach
        float last = v.pierAt(start - out * 1.19f, 5.4f);
        EXPECT_NEAR(last, 5.4f, 0.02f);
        for (float t = -1.15f; t < 1.0f; t += 0.05f){
            const float h = v.pierAt(start + out * t, 5.4f);
            EXPECT_LT(std::fabs(h - last), 0.08f);
            last = h;
        }
    }
}
