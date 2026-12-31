#include <gtest/gtest.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>
#include <map>
#include <thread>
#include "horse.h"
#include "railway.h"
#include "rocks.h"
#include "track.h"
#include "trees.h"

namespace {
    constexpr float WATER = 5.0f;
    glm::vec2 flat(glm::vec3 p){ return {p.x, p.z}; }

    // two lines, eight stretches next to each other on each
    const std::vector<std::pair<glm::ivec2, std::shared_ptr<const Stretch>>>& stretches(){
        static const auto all = []{
            std::vector<std::pair<glm::ivec2, std::shared_ptr<const Stretch>>> v;
            for (int row : {-6, 0}) for (int x = -9; x < -1; ++x) v.push_back({{x, row}, nullptr});
            std::vector<std::future<void>> work;
            for (int k = 0; k < 4; ++k) work.push_back(std::async(std::launch::async, [&v, k]{
                for (size_t i = k; i < v.size(); i += 4) v[i].second = Stretch::get(v[i].first, WATER);
            }));
            for (auto& w : work) w.get();
            return v;
        }();
        return all;
    }

    // rides to a place 5 m further, and tells how far along the track it is
    float steerAlong(Horse& horse, const Stretch& s){
        float closest = 1e9f, along = 0.0f;
        for (float d = 0.0f; d < s.length; d += 1.0f){
            const float away = glm::distance(flat(s.at(d).position), flat(horse.getPos()));
            if (away < closest){ closest = away; along = d; }
        }
        const glm::vec2 way = flat(s.at(along + 5.0f).position) - flat(horse.getPos()), nose = flat(horse.getDirection());
        horse.steer(horse.getSpeed() < 6.0f ? 1.0f : 0.0f, glm::clamp(3.0f * (nose.x * way.y - nose.y * way.x) / std::max(glm::length(way), 0.1f), -1.0f, 1.0f));
        return along;
    }

    // builds everything around a place
    void waitFor(Railway& railway, glm::vec3 camera, int most = 60){
        for (int i = 0; i < most; ++i){
            railway.update(0.0f, camera, nullptr);
            if (!railway.busy()) return;
            while (railway.busy()){
                railway.update(0.0f, camera, nullptr);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                if (railway.getTrains().size() > 0 && i > 25) return;
            }
        }
    }
}

TEST(Track, IsAlwaysTheSame){
    const Stretch a = Stretch::build({-8, -6}, WATER), b = Stretch::build({-8, -6}, WATER);
    ASSERT_EQ(a.points.size(), b.points.size());
    for (size_t i = 0; i < a.points.size(); ++i) ASSERT_EQ(a.points[i].position, b.points[i].position);
}

TEST(Track, GoesOnWithoutAGap){
    const auto& all = stretches();
    for (size_t i = 0; i + 1 < all.size(); ++i){
        if (all[i].first.y != all[i + 1].first.y) continue;
        const Stretch::Point a = all[i].second->points.back(), b = all[i + 1].second->points.front();
        EXPECT_LT(glm::distance(a.position, b.position), 0.05f);
        EXPECT_GT(glm::dot(a.along, b.along), 0.999f);
    }
}

TEST(Track, IsSmoothEnoughForATrain){
    for (const auto& [cell, s] : stretches()){
        for (size_t i = 1; i + 1 < s->points.size(); ++i){
            const glm::vec3 a = s->points[i - 1].position, b = s->points[i].position, c = s->points[i + 1].position;
            const float step = glm::distance(flat(a), flat(b));
            ASSERT_NEAR(step, Stretch::STEP, 0.4f);
            ASSERT_LT(std::fabs(b.y - a.y) / step, 0.125f) << cell.x << " " << cell.y;
            const glm::vec2 bend = flat(a) - 2.0f * flat(b) + flat(c);
            ASSERT_GT(step * step / std::max(glm::length(bend), 1e-6f), 18.0f) << cell.x << " " << cell.y << " at " << i;
            ASSERT_LT(std::fabs(a.y - 2.0f * b.y + c.y), 0.12f); // no kinks in the height
        }
    }
}

TEST(Track, IsNeverInTheGroundOrInTheWater){
    int kinds[4] = {};
    for (const auto& [cell, s] : stretches()){
        for (const Stretch::Point& p : s->points){
            ++kinds[p.kind];
            ASSERT_GT(p.position.y, WATER + 1.5f);
            if (p.kind != Stretch::TUNNEL) ASSERT_GT(p.position.y, p.ground + 0.1f) << cell.x << " " << cell.y;
        }
    }
    for (int count : kinds) EXPECT_GT(count, 0); // it has everything that is fun to look at
    EXPECT_LT(kinds[Stretch::TUNNEL], (kinds[0] + kinds[1] + kinds[2] + kinds[3]) / 2);
}

TEST(Track, StopsAtVillages){
    int stations = 0;
    for (const auto& [cell, s] : stretches()){
        if (!s->from.station) continue;
        ++stations;
        const Village v = Village::generate(cell, WATER, true);
        ASSERT_TRUE(v.exists);
        EXPECT_LT(glm::distance(flat(s->from.position), glm::vec2(v.center.x, v.center.z)), 85.0f);
        for (const Stretch::Point& p : s->points){
            if (glm::distance(p.position, s->points[0].position) > 20.0f) break;
            EXPECT_NEAR(p.position.y, s->from.position.y, 0.15f); // level
        }
    }
    EXPECT_GE(stations, 5);
}

TEST(Track, NothingIsInTheWay){
    size_t houses = 0;
    for (size_t i = 0; i < stretches().size(); i += 3){
        const glm::ivec2 cell = stretches()[i].first;
        const Village v = Village::generate(cell, WATER);
        const auto tracks = Stretch::around(cell, 10.0f, WATER);
        ASSERT_FALSE(tracks.empty());
        auto distance = [&](glm::vec3 p){
            float d = 1e9f;
            for (const auto& t : tracks) d = std::min(d, t->distanceTo(flat(p)));
            return d;
        };
        for (int type : {Village::HOUSE, Village::TOWER, Village::LIGHTHOUSE}) for (const Village::Building& b : v.buildings[type]){
            EXPECT_GT(distance(b.position), 3.5f + 0.5f * std::min(b.size.x, b.size.z));
            ++houses;
        }
        const Forest forest = Forest::plant(cell, WATER, v);
        const Boulders boulders = Boulders::scatter(cell, WATER, v);
        for (const auto& tree : forest.trees) ASSERT_GT(distance(tree.position), 3.3f);
        for (const auto& rock : boulders.rocks) ASSERT_GT(distance(rock.position), 3.1f + rock.size);
        for (const auto& track : tracks){
            for (const auto& tree : forest.trees) ASSERT_GT(track->distanceToStation(flat(tree.position)), 0.8f);
            for (const auto& rock : boulders.rocks) ASSERT_GT(track->distanceToStation(flat(rock.position)), rock.size);
        }
    }
    EXPECT_GT(houses, 40u);
}

TEST(RailwayModels, AreComplete){
    ShapeMesh locomotive, coach, track;
    RailwayModels::buildLocomotive(locomotive);
    RailwayModels::buildCoach(coach);
    std::vector<RailwayModels::Pier> piers;
    std::vector<RailwayModels::Cut> cuts;
    const Stretch* s = nullptr; // with everything
    for (const auto& [cell, stretch] : stretches()){
        int kinds[4] = {};
        for (const Stretch::Point& p : stretch->points) ++kinds[p.kind];
        if (std::min({kinds[0], kinds[1], kinds[2], kinds[3]}) > 0) s = stretch.get();
    }
    ASSERT_NE(s, nullptr);
    RailwayModels::buildTrack(*s, s->points[0].position, track, piers, cuts);
    EXPECT_FALSE(cuts.empty());
    EXPECT_FALSE(piers.empty());
    for (const ShapeMesh* mesh : {&locomotive, &coach, &track}){
        ASSERT_GT(mesh->getVertices().size(), 1000u);
        ASSERT_EQ(mesh->getVertices().size() % 3, 0u);
        for (const ShapeMesh::Vertex& v : mesh->getVertices()){
            ASSERT_TRUE(std::isfinite(v.position.x + v.position.y + v.position.z));
            ASSERT_NEAR(glm::length(v.normal), 1.0f, 0.01f);
            ASSERT_GE(v.material, 0.0f);
            ASSERT_LT(v.material, 15.0f);
        }
    }
    // they fit between two rows of buffers
    for (const auto& [mesh, length] : {std::pair(&locomotive, RailwayModels::LOCOMOTIVE), std::pair(&coach, RailwayModels::COACH)}){
        for (const ShapeMesh::Vertex& v : mesh->getVertices()){
            ASSERT_LT(std::fabs(v.position.z), 0.5f * length + 0.1f);
            ASSERT_LT(std::fabs(v.position.x), 1.6f);
            ASSERT_GT(v.position.y, -0.05f);
            ASSERT_LT(v.position.y, 4.2f);
        }
    }
}

class RailwayTest : public ::testing::Test{
protected:
    static constexpr float DT = 1.0f / 30.0f;
    // the station of this cell
    const Stretch& s = *stretches()[3].second;
    const glm::vec3 camera = s.points.front().position + glm::vec3(0.0f, 5.0f, 0.0f);
    Railway railway{WATER, 7};
    void SetUp() override { waitFor(railway, camera); }
};

TEST_F(RailwayTest, ATrainComesByAndStops){
    ASSERT_FALSE(railway.getTrains().empty());
    float fastest = 0.0f, waited = 0.0f, longest = 0.0f, before = -1.0f;
    glm::vec3 last(0.0f);
    for (float t = 0.0f; t < 150.0f; t += DT){
        railway.update(DT, camera, nullptr);
        if (railway.getTrains().empty()){ before = -1.0f; continue; }
        const Railway::Train& train = railway.getTrains()[0];
        fastest = std::max(fastest, train.speed);
        waited = train.speed == 0.0f ? waited + DT : 0.0f;
        longest = std::max(longest, waited);
        if (before >= 0.0f){ // it never jumps
            ASSERT_LT(std::fabs(train.speed - before), 0.2f);
            ASSERT_LT(glm::distance(train.cars[0].position, last), 0.75f);
        }
        before = train.speed;
        last = train.cars[0].position;
        for (int i = 1; i < Railway::CARS; ++i){
            if (!train.cars[i].visible) continue;
            const float gap = glm::distance(train.cars[i - 1].position, train.cars[i].position);
            ASSERT_NEAR(gap, i == 1 ? 13.8f : 14.0f, 0.5f);
        }
    }
    EXPECT_GT(fastest, 9.0f);
    EXPECT_LE(fastest, Railway::SPEED + 0.01f);
    EXPECT_NEAR(longest, Railway::WAITS, 1.0f);
}

static void brakesFor(Railway& railway, glm::vec3 camera, float DT, bool wild){
    ASSERT_FALSE(railway.getTrains().empty());
    // somebody always stands where the front of the train will be in a few seconds
    for (float t = 0.0f; t < 60.0f; t += DT){
        const Railway::Train& train = railway.getTrains()[0];
        const Stretch& now = *Stretch::get(train.cell, WATER);
        const float ahead = train.distance + train.forwards * 90.0f;
        if (train.speed > 6.0f && ahead > 0.0f && ahead < now.length && train.cars[0].visible){
            const glm::vec3 player = now.at(ahead).position;
            Railway::Sound sound;
            bool heard = false;
            if (wild) railway.animals = {player + glm::vec3(0.0f, 0.0f, 40.0f), player}; // only the second one is in the way
            for (float u = 0.0f; u < 40.0f; u += DT){
                railway.update(DT, camera, wild ? nullptr : &player);
                ASSERT_FALSE(railway.getTrains().empty());
                while (railway.hear(sound)) heard = heard || sound.kind == Railway::Sound::WHISTLE;
            }
            const Railway::Train& stopped = railway.getTrains()[0];
            EXPECT_LT(stopped.speed, 0.05f);
            EXPECT_GT(glm::distance(stopped.cars[0].position, player), 0.5f * RailwayModels::LOCOMOTIVE);
            EXPECT_TRUE(heard);
            railway.animals.clear();
            for (float u = 0.0f; u < 5.0f; u += DT) railway.update(DT, camera, nullptr); // and goes on
            EXPECT_GT(railway.getTrains()[0].speed, 1.0f);
            return;
        }
        railway.update(DT, camera, nullptr);
        ASSERT_FALSE(railway.getTrains().empty());
    }
    FAIL() << "it never got fast";
}

TEST_F(RailwayTest, BrakesForTheHorse){ brakesFor(railway, camera, DT, false); }
TEST_F(RailwayTest, BrakesForAHerd){ brakesFor(railway, camera, DT, true); }

TEST_F(RailwayTest, IsThereForTheOthers){
    int beds = 0, piers = 0;
    for (size_t i = 0; i < s.points.size(); ++i){
        const Stretch::Point& p = s.points[i];
        const glm::vec2 q = flat(p.position);
        const float ground = Village::height(q);
        const bool inside = i > 0 && i + 1 < s.points.size() && s.points[i - 1].kind == p.kind && s.points[i + 1].kind == p.kind;
        if (!inside) continue;
        if (p.kind == Stretch::GROUND){ EXPECT_NEAR(railway.heightAt(q, ground, ground), std::max(p.position.y - 0.17f, ground), 0.2f); ++beds; }
        if (p.kind != Stretch::BRIDGE && p.kind != Stretch::VIADUCT) continue;
        piers += railway.isPier(q, 0.0f);
        // it can be crossed on the bridge and below it
        EXPECT_NEAR(railway.heightAt(q, ground, p.position.y), p.position.y - 0.17f, 0.2f);
        if (p.position.y - ground > 4.0f) EXPECT_EQ(railway.heightAt(q, ground, ground), ground);
    }
    EXPECT_GT(beds + piers, 10);
    EXPECT_EQ(railway.heightAt({1e6f, 1e6f}, 12.0f, 12.0f), 12.0f);
    EXPECT_GT(glm::length(railway.trackIn(flat(s.points[3].position))), 0.0f);
    EXPECT_EQ(railway.trackIn({1e6f, 1e6f}), glm::vec4(0.0f));
    railway.enabled = false;
    EXPECT_EQ(railway.trackIn(flat(s.points[3].position)), glm::vec4(0.0f));
    std::vector<Boat::Obstacle> obstacles;
    railway.findObstacles(flat(s.points[3].position), 300.0f, obstacles);
    EXPECT_TRUE(obstacles.empty());
}

// over the longest viaduct or bridge
TEST_F(RailwayTest, TheHorseCanUseTheBridges){
    int first = 0, longest = 0;
    auto isDeck = [&](size_t i){ return s.points[i].kind == Stretch::VIADUCT || s.points[i].kind == Stretch::BRIDGE; };
    for (size_t i = 0; i < s.points.size();){
        size_t j = i;
        while (j < s.points.size() && isDeck(j)) ++j;
        if ((int)(j - i) > longest){ longest = (int)(j - i); first = (int)i; }
        i = std::max(j, i + 1);
    }
    ASSERT_GT(longest, 8);
    // it begins on the ground 10 m before the bridge if it can
    const Horse* rider = nullptr;
    Horse horse("../models/horse", WATER, [&](glm::vec2 p){ return railway.heightAt(p, Village::height(p), rider ? rider->getPos().y : 1e9f); });
    const Stretch::Point start = s.points[std::max(first - 5, 0)];
    horse.place(flat(start.position), glm::degrees(std::atan2(start.along.x, -start.along.y)));
    rider = &horse;
    horse.ridden = true;
    float furthest = 0.0f;
    for (int i = 0; i < 60 * 25; ++i){
        horse.obstacles.clear();
        railway.findObstacles(horse.getPos(), 10.0f, horse.obstacles); // the pillars are below it
        railway.findRailings(horse.getPos(), horse.obstacles);
        steerAlong(horse, s);
        horse.update(1.0f / 60.0f);
        ASSERT_LT(s.distanceTo(flat(horse.getPos())), 2.4f) << "it fell off after " << i / 60.0f << " s";
        furthest = std::max(furthest, glm::distance(horse.getPos(), start.position));
        if (furthest > (longest + 5) * Stretch::STEP * 0.8f) break;
    }
    EXPECT_GT(furthest, std::min(longest * Stretch::STEP * 0.8f, 60.0f));
}

// from one stop to the next one, over bridges and through tunnels
TEST_F(RailwayTest, TheHorseCanFollowTheWholeTrack){
    const Horse* rider = nullptr;
    Horse horse("../models/horse", WATER, [&](glm::vec2 p){ return railway.heightAt(p, Village::height(p), rider ? rider->getPos().y : s.points[0].position.y); });
    horse.place(flat(s.points[2].position), glm::degrees(std::atan2(s.points[2].along.x, -s.points[2].along.y)));
    rider = &horse;
    horse.ridden = true;
    bool wasInTunnel = false;
    float furthest = 0.0f;
    for (int i = 0; i < 60 * 120 && furthest < s.length - 12.0f; ++i){
        horse.obstacles.clear();
        railway.findRailings(horse.getPos(), horse.obstacles);
        const float along = steerAlong(horse, s);
        horse.update(1.0f / 60.0f);
        const glm::vec3 p = horse.getPos();
        ASSERT_LT(std::fabs(p.y - s.at(along).position.y), 1.2f) << "at " << along;
        furthest = std::max(furthest, along);
        if (railway.inTunnel(p + glm::vec3(0.0f, 1.0f, 0.0f)) <= 0.0f) continue;
        wasInTunnel = true;
        // the camera stays inside
        glm::vec3 camera = p + glm::vec3(5.0f, 9.0f, 5.0f);
        railway.confine(p + glm::vec3(0.0f, 1.95f, 0.0f), camera);
        if (railway.inTunnel(p + glm::vec3(0.0f, 1.0f, 0.0f)) > 12.0f) ASSERT_LT(camera.y, p.y + 5.5f); // it may look out of the entrance
    }
    EXPECT_GT(furthest, s.length - 12.5f);
    EXPECT_TRUE(wasInTunnel || std::none_of(s.points.begin(), s.points.end(), [](const auto& p){ return p.kind == Stretch::TUNNEL; }));
}

// it gets up to the track somewhere near most of the stops
TEST_F(RailwayTest, TheHorseCanGetOnTheTrack){
    int reached = 0, tried = 0;
    for (size_t i = 0; i < s.points.size(); i += 4){
        const Stretch::Point& q = s.points[i];
        if (q.kind != Stretch::GROUND) continue;
        const glm::vec2 right(-q.along.y, q.along.x);
        for (float side : {-1.0f, 1.0f}){
            const glm::vec2 from = flat(q.position) + right * side * 12.0f;
            // the back of a platform is a wall with a fence, it has ramps
            const auto platforms = RailwayModels::platformsOf(s);
            if (std::any_of(platforms.begin(), platforms.end(), [&](const auto& p){ return p.heightAt(flat(q.position) + right * side * 3.4f) > -100.0f; })) continue;
            const Horse* rider = nullptr;
            Horse horse("../models/horse", WATER, [&](glm::vec2 p){ return railway.heightAt(p, Village::height(p), rider ? rider->getPos().y : Village::height(p)); });
            if (!horse.canStand(from)) continue;
            ++tried;
            const glm::vec2 way = -right * side;
            horse.place(from, glm::degrees(std::atan2(way.x, -way.y)));
            rider = &horse;
            horse.ridden = true;
            for (int k = 0; k < 60 * 8; ++k){
                horse.steer(1.0f, 0.0f);
                horse.update(1.0f / 60.0f);
                if (railway.isOnTrack(horse.getPos())){ ++reached; break; }
            }
        }
    }
    printf("on the track from %d of %d places\n", reached, tried);
    EXPECT_GT(tried, 0);
    EXPECT_GT(reached * 10, tried * 6);
}

TEST(RailwayAtTheStart, HasTrains){
    const glm::vec3 start(196.0f, 10.0f, -302.0f); // see main
    Railway railway(WATER, 3);
    waitFor(railway, start, 400);
    float closest = 1e9f, seconds = 0.0f;
    int came = 0;
    bool there = false;
    for (float t = 0.0f; t < 240.0f; t += 1.0f / 20.0f){
        railway.update(1.0f / 20.0f, start, nullptr);
        const bool now = !railway.getTrains().empty();
        came += now && !there;
        there = now;
        seconds += now ? 1.0f / 20.0f : 0.0f;
        for (const Railway::Train& train : railway.getTrains())
            if (train.cars[0].visible) closest = std::min(closest, glm::distance(train.cars[0].position, start));
    }
    printf("trains %d times, there %.0f of 240 s, closest %.0f m\n", came, seconds, closest);
    EXPECT_GT(seconds, 120.0f);
    EXPECT_LT(closest, 600.0f);
}

// two puffs in every turn of the wheels, that can be heard and seen
TEST_F(RailwayTest, TheLocomotivePuffsWithItsWheels){
    ASSERT_FALSE(railway.getTrains().empty());
    Railway::Sound sound;
    while (railway.hear(sound));
    const float before = railway.getTrains()[0].rolled;
    int chuffs = 0;
    size_t most = 0;
    float rolled = before;
    for (float t = 0.0f; t < 40.0f; t += DT){
        railway.update(DT, camera, nullptr);
        if (railway.getTrains().size() != 1 || railway.getTrains()[0].rolled < rolled) break; // another one
        rolled = railway.getTrains()[0].rolled;
        while (railway.hear(sound)){
            chuffs += sound.kind == Railway::Sound::CHUFF;
            ASSERT_GE(sound.ago, 0.0f);
            ASSERT_LE(sound.volume, 1.0f);
        }
        const auto& puffs = railway.getSmoke().getPuffs();
        most = std::max(most, puffs.size());
        for (const Smoke::Puff& p : puffs) ASSERT_TRUE(std::isfinite(p.position.x + p.position.y + p.position.z + p.size) && p.size < 9.0f);
    }
    printf("%d chuffs in %.0f m, %d puffs\n", chuffs, rolled - before, (int)most);
    EXPECT_NEAR(chuffs, (rolled - before) / (glm::pi<float>() * RailwayModels::DRIVER), 2.0f + 0.4f * chuffs); // not when it is far away
    EXPECT_GT(chuffs, 5);
    EXPECT_GT(most, 20u);
    EXPECT_LE(most, (size_t)Smoke::MOST);
}

// It rides up the ramp and along the platform, stays on it, and walks down to the rails
TEST(Station, TheHorseStandsOnThePlatform){
    int stations = 0, ramps = 0, climbed = 0, decks = 0;
    for (const auto& [cell, stretch] : stretches()){
        const Stretch& s = *stretch;
        const auto platforms = RailwayModels::platformsOf(s);
        if (platforms.empty() || stations >= 6) continue;
        Railway railway(WATER, 7);
        waitFor(railway, platforms[0].middle + glm::vec3(0.0f, 5.0f, 0.0f));
        for (const RailwayModels::Platform& p : platforms){
            ++stations;
            for (float d = 0.0f; d < 21.0f; d += 2.0f) decks += s.at(p.forwards ? d : s.length - d).kind != Stretch::GROUND;
            const glm::vec2 middle = flat(p.middle);
            // solid everywhere, also from above
            for (float d = 0.3f; d < 20.8f; d += 0.5f) for (float x = 1.8f; x < 5.0f; x += 0.2f){
                const glm::vec2 q = middle + p.along * d + p.right * x;
                ASSERT_NEAR(railway.heightAt(q, Village::height(q), p.middle.y), p.middle.y + 0.66f, 0.01f) << d << " " << x;
            }
            if (!p.reaches) continue;
            ++ramps;
            const Horse* rider = nullptr;
            Horse horse("../models/horse", WATER, [&](glm::vec2 q){ return railway.heightAt(q, Village::height(q), rider ? rider->getPos().y : p.middle.y); });
            const glm::vec2 way = -p.along, from = middle + p.along * (21.0f + p.length + 2.5f) + p.right * 2.55f; // on the grass
            horse.place(from, glm::degrees(std::atan2(way.x, -way.y)));
            rider = &horse;
            horse.ridden = true;
            float highest = -10.0f;
            for (int i = 0; i < 60 * 18; ++i){
                horse.obstacles.clear();
                railway.findObstacles(horse.getPos(), 10.0f, horse.obstacles);
                railway.findRailings(horse.getPos(), horse.obstacles);
                horse.steer(horse.getSpeed() < 2.5f ? 1.0f : 0.0f, 0.0f);
                horse.update(1.0f / 60.0f);
                const glm::vec2 q = flat(horse.getPos()) - middle;
                const float d = glm::dot(q, p.along), x = glm::dot(q, p.right);
                if (d < 1.0f) break;
                highest = std::max(highest, horse.getPos().y - p.middle.y);
                if (d < 20.0f && x > 2.2f && x < 4.6f) ASSERT_GT(horse.getPos().y, p.middle.y + 0.5f) << "it sinks in at " << d << " " << x;
            }
            climbed += highest > 0.6f;
        }
    }
    printf("%d platforms, %d with a ramp, %d climbed, %d m on a bridge\n", stations, ramps, climbed, decks * 2);
    EXPECT_GT(stations, 1);
    EXPECT_GT(ramps, 0);
    EXPECT_EQ(climbed, ramps);
}
