#include <gtest/gtest.h>
#include <algorithm>
#include <map>
#include "route.h"
#include "traffic.h"
#include "villages.h"

namespace {
    const float WATER = 5.0f, DT = 1.0f / 30.0f;

    std::vector<Deliveries::Pier> piersAround(glm::vec2 p){
        std::vector<Deliveries::Pier> piers;
        const glm::ivec2 c = glm::ivec2(glm::floor(p / Village::CELL));
        for (int y = -3; y <= 3; ++y)
            for (int x = -3; x <= 3; ++x){
                const Village v = Village::generate(c + glm::ivec2(x, y), WATER);
                for (const auto& b : v.buildings[Village::PIER]){
                    const glm::vec2 out(std::sin(b.yaw), std::cos(b.yaw)), end = glm::vec2(b.position.x, b.position.z) + out * b.size.z;
                    piers.push_back({glm::vec3(end.x, b.position.y, end.y), out, b.size.z, glm::vec2(v.center.x, v.center.z)});
                }
            }
        return piers;
    }

    float depthAt(glm::vec2 p){ return WATER - Village::height(p, 6); }

    float gapBetween(const Traffic::Ship& a, const Traffic::Ship& b){
        float gap = 1e9f;
        for (float i : {-0.4f, 0.0f, 0.4f})
            for (float k : {-0.4f, 0.0f, 0.4f})
                gap = std::min(gap, glm::distance(a.position + a.bow() * i * a.length(), b.position + b.bow() * k * b.length()));
        return gap - 0.5f * (a.width() + b.width());
    }
}

class TrafficTest : public testing::TestWithParam<int> {};

TEST_P(TrafficTest, ShipsStayInTheWaterAndApart){
    static const glm::vec2 player(196.0f, -302.0f);
    static const std::vector<Deliveries::Pier> piers = piersAround(player);
    ASSERT_GT(piers.size(), 5u);

    Traffic traffic(WATER, depthAt, GetParam());
    float shallowest = 1e9f, closest = 1e9f, sailed = 0.0f, resting = 0.0f, longest = 0.0f, together = 0.0f;
    std::vector<float> still(Traffic::SHIPS, 0.0f);
    for (int i = 0; i < 6 * 60 * 30; ++i){
        traffic.update(DT, i * DT, 1.0f, player, nullptr, piers);
        const auto& ships = traffic.getShips();
        ASSERT_LE((int)ships.size(), Traffic::SHIPS);
        together += ships.size() * DT;
        for (size_t a = 0; a < ships.size(); ++a){
            const Traffic::Ship& s = ships[a];
            for (float at : {-0.5f, 0.0f, 0.5f}) shallowest = std::min(shallowest, depthAt(s.position + s.bow() * at * s.length()));
            for (size_t b = 0; b < a; ++b) closest = std::min(closest, gapBetween(s, ships[b]));
            sailed += std::max(s.speed, 0.0f) * DT;
            const bool stuck = !s.way.empty() && s.speed < 0.3f;
            resting += stuck ? DT : 0.0f;
            still[a] = stuck ? still[a] + DT : 0.0f;
            longest = std::max(longest, still[a]);
        }
    }
    std::printf("depth %.2f, gap %.2f, %.0f ships, %.1f per second, blocked %.1f s, at most %.1f s\n",
                shallowest, closest, together / 360.0f, sailed / together, resting, longest);
    EXPECT_GT(shallowest, 0.6f); // more than the draft
    EXPECT_GT(closest, 0.3f);
    EXPECT_GT(together / 360.0f, 4.0f);
    EXPECT_GT(sailed / together, 2.0f); // including the time at the piers
    EXPECT_LT(longest, 25.0f);
}
INSTANTIATE_TEST_SUITE_P(Seeds, TrafficTest, testing::Range(1, 33));

// whoever sails around meets all kinds of ships
TEST(TrafficTest, PlayerMeetsAllKinds){
    static const std::vector<Deliveries::Pier> piers = piersAround({196.0f, -302.0f});
    int runs = 0;
    float firstOther = 0.0f, near[Traffic::KINDS] = {};
    for (int seed = 1; seed <= 12; ++seed){
        Traffic traffic(WATER, depthAt, seed);
        Boat boat(WATER);
        boat.place({153.0f, -385.0f}, 0.0f);
        // from village to village like the player does
        Route route([](glm::vec2 p){ return depthAt(p); }, 1.7f);
        glm::vec2 at(153.0f, -385.0f), to = at;
        std::mt19937 generator(seed);
        size_t next = 1;
        float first = 240.0f;
        bool met[Traffic::KINDS] = {};
        for (int i = 0; i < 4 * 60 * 30; ++i){
            if (route.isSearching() || route.getPoints().size() < 2 || next >= route.getPoints().size()){
                if (!route.isSearching()){
                    const Deliveries::Pier& p = piers[generator() % piers.size()];
                    to = glm::vec2(p.end.x, p.end.z) + p.out * 6.0f;
                    next = 1;
                }
                route.sail(at, to, 500);
            }
            else {
                const glm::vec2 way = route.getPoints()[next] - at;
                if (glm::length(way) < 1.0f) ++next;
                else {
                    at += glm::normalize(way) * 11.0f * DT;
                    boat.place(at, glm::degrees(std::atan2(way.x, -way.y)));
                }
            }
            traffic.update(DT, i * DT, 1.0f, at, &boat, piers);
            for (const Traffic::Ship& s : traffic.getShips())
                if (glm::distance(s.position, at) < 220.0f){
                    met[s.kind] = true;
                    if (s.kind != Traffic::FISHING) first = std::min(first, i * DT);
                }
        }
        ++runs; firstOther += first;
        for (int k = 0; k < Traffic::KINDS; ++k) near[k] += met[k];
    }
    std::printf("another kind after %.0f s; met: fishing %.0f, ferry %.0f, freighter %.0f, sailboat %.0f\n",
                firstOther / runs, near[0], near[1], near[2], near[3]);
    EXPECT_LT(firstOther / runs, 30.0f);
    for (float n : near) EXPECT_GE(n, runs * 0.5f);
}

TEST(TrafficTest, HornOnlyWhenThePlayerBumpsIntoAShip){
    static const std::vector<Deliveries::Pier> piers = piersAround({196.0f, -302.0f});
    const glm::vec2 middle(153.0f, -385.0f);
    Traffic traffic(WATER, depthAt, 2);
    Boat boat(WATER);
    float now = 0.0f;
    int horns = 0;
    auto run = [&](float seconds, float gap){ // that far next to the ferry, or somewhere else
        for (float t = 0.0f; t < seconds; t += DT, now += DT){
            if (gap >= 0.0f)
                for (const Traffic::Ship& s : traffic.getShips()) if (s.kind == Traffic::FERRY){
                    const glm::vec2 bow = s.bow(), p = s.position + glm::vec2(-bow.y, bow.x) * (0.5f * s.width() + 1.2f + gap);
                    boat.place(p, glm::degrees(s.heading));
                }
            traffic.update(DT, now, 1.0f, middle, gap >= 0.0f ? &boat : nullptr, piers);
            Traffic::Horn horn;
            while (traffic.hear(horn)) ++horns;
        }
    };
    run(6.0f, -1.0f);
    run(10.0f, 6.0f);
    EXPECT_EQ(horns, 0) << "it is only near";
    run(6.0f, 0.0f);
    EXPECT_EQ(horns, 1) << "once, not all the time";
    run(6.0f, 6.0f);
    run(1.0f, 0.0f);
    EXPECT_EQ(horns, 2) << "and again the next time";
}

TEST(TrafficTest, DisabledTrafficIsEmpty){
    Traffic traffic(WATER, depthAt, 1);
    traffic.enabled = false;
    for (int i = 0; i < 100; ++i) traffic.update(DT, 0.0f, 1.0f, {196.0f, -302.0f}, nullptr, {});
    EXPECT_TRUE(traffic.getShips().empty());
}
