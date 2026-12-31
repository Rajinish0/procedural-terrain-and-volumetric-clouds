#include <gtest/gtest.h>
#include "race.h"
#include <chrono>
#include <cmath>
#include <thread>

namespace {
    constexpr float WATER = 5.0f, DT = 1.0f / 60.0f;
    float land(glm::vec2 p){ return Village::height(p); }
    glm::vec2 flat(glm::vec3 v){ return {v.x, v.z}; }

    class RaceTest : public ::testing::Test{
    protected:
        Race race{"../models/buggy", WATER, {land, nullptr, nullptr}};
        Buggy car{WATER, land};
        std::shared_ptr<const Circuit> track = Circuit::get({0, 0}, WATER);
        glm::vec3 start = track->points[0].position;

        void SetUp() override {
            // the tracks are made in the background
            for (int i = 0; i < 3000 && race.getCircuit() != track.get(); ++i){
                race.update(DT, start, nullptr, 1.0f);
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            ASSERT_EQ(race.getCircuit(), track.get());
        }
        void toTheGrid(){
            glm::vec2 p;
            float heading;
            ASSERT_TRUE(race.findStart(flat(start), 100.0f, p, heading));
            car.place(p, glm::degrees(heading));
        }
        void step(){
            car.update(DT);
            race.update(DT, car.getPos(), &car, 1.0f);
        }
        void waitFor(Race::State state, float seconds){ for (float t = 0.0f; t < seconds && race.getState() != state; t += DT) step(); }
    };
}

TEST_F(RaceTest, TheOthersWaitUntilHeIsThere){
    for (int i = 0; i < 300; ++i) race.update(DT, start, nullptr, 1.0f);
    EXPECT_EQ(race.getState(), Race::WAITING);
    EXPECT_EQ((int)race.getDrivers().size(), Race::DRIVERS);
    for (const Race::Driver& d : race.getDrivers()) EXPECT_LT(glm::distance(d.car.getPos(), start), 30.0f);
}

TEST_F(RaceTest, ThreeLampsThenItBegins){
    toTheGrid();
    waitFor(Race::RACING, 8.0f);
    ASSERT_EQ(race.getState(), Race::RACING);
    int lamps = 0, go = 0;
    Race::Sound s;
    while (race.hear(s)){ lamps += s.kind == Race::Sound::LAMP; go += s.kind == Race::Sound::GO; }
    EXPECT_EQ(lamps, 3);
    EXPECT_EQ(go, 1);
    EXPECT_EQ(race.getLap(), 1);
}

TEST_F(RaceTest, TooEarlyDoesNotCount){
    toTheGrid();
    waitFor(Race::COUNTING, 5.0f);
    ASSERT_EQ(race.getState(), Race::COUNTING);
    for (int i = 0; i < 60 * 3 && race.getState() == Race::COUNTING; ++i){ car.steer(1.0f, 0.0f); step(); }
    EXPECT_EQ(race.getState(), Race::WAITING);
}

TEST_F(RaceTest, TheOthersDriveThreeLapsAndComeHome){
    toTheGrid();
    waitFor(Race::RACING, 8.0f);
    ASSERT_EQ(race.getState(), Race::RACING);
    int finished = 0, off = 0, pictures = 0;
    for (float t = 0.0f; t < 260.0f && finished < Race::DRIVERS; t += DT){
        step();
        finished = 0;
        for (const Race::Driver& d : race.getDrivers()){
            finished += d.finished > 0.0f;
            off += std::fabs(d.aside) > Circuit::HALF + 1.0f;
            ++pictures;
        }
    }
    EXPECT_EQ(finished, Race::DRIVERS);
    EXPECT_LT((float)off / pictures, 0.15f);
    EXPECT_EQ(race.getPlace(), Race::DRIVERS + 1); // he hasn't moved
    EXPECT_EQ(race.getState(), Race::RACING);
}

TEST_F(RaceTest, WhoGoesAwayIsNotInTheRaceAnyMore){
    toTheGrid();
    waitFor(Race::RACING, 8.0f);
    for (int i = 0; i < 60; ++i) step();
    car.place(flat(start) + glm::vec2(0.0f, 1500.0f), 0.0f);
    step();
    EXPECT_NE(race.getState(), Race::RACING);
}

TEST_F(RaceTest, ShowsTheWayBack){
    toTheGrid();
    waitFor(Race::RACING, 8.0f);
    step();
    glm::vec2 back;
    EXPECT_FALSE(race.findWayBack(back));
    const Circuit::Point p = track->at(-5.0f);
    car.place(flat(p.position) + glm::vec2(-p.along.y, p.along.x) * 40.0f, 0.0f);
    step();
    ASSERT_GT(track->distanceTo(flat(car.getPos()), 60.0f), 14.0f);
    ASSERT_TRUE(race.findWayBack(back));
    EXPECT_LT(track->distanceTo(back, 10.0f), 1.0f);
}

TEST_F(RaceTest, NobodyWhenItIsSwitchedOff){
    race.enabled = false;
    race.update(DT, start, nullptr, 1.0f);
    std::vector<Boat::Obstacle> obstacles;
    race.findObstacles(flat(start), 50.0f, obstacles, true);
    EXPECT_TRUE(obstacles.empty());
    EXPECT_FALSE(race.isNear(flat(start), 5.0f));
    EXPECT_FALSE(race.isAnybody(start, 100.0f));
}

TEST(RaceModelsTest, LoadsTheCar){
    RaceModels::Car car;
    ASSERT_TRUE(RaceModels::buildCar(car, "../models/buggy"));
    for (ShapeMesh* m : {&car.body, &car.front, &car.back, &car.steering}){
        ASSERT_FALSE(m->getVertices().empty());
        EXPECT_EQ(m->getVertices().size() % 3, 0u);
        for (const ShapeMesh::Vertex& v : m->getVertices()){
            ASSERT_LT(glm::length(v.position), 3.5f);
            ASSERT_NEAR(glm::length(v.normal), 1.0f, 0.02f);
        }
    }
    // the tires are as large as the physics believe
    float radius = 0.0f;
    for (const ShapeMesh::Vertex& v : car.back.getVertices()) radius = std::max(radius, glm::length(glm::vec2(v.position.y, v.position.z)));
    EXPECT_NEAR(radius, Buggy::RADIUS, 0.02f);
    RaceModels::Car nothing;
    EXPECT_FALSE(RaceModels::buildCar(nothing, "../models/nowhere"));
}

TEST(RaceModelsTest, NothingStandsOnTheTrack){
    const auto track = Circuit::get({0, 0}, WATER);
    RaceModels::Props props;
    RaceModels::buildProps(props, *track);
    ASSERT_FALSE(props.parts.empty());
    ASSERT_FALSE(props.obstacles.empty());
    for (const Boat::Obstacle& o : props.obstacles) for (glm::vec2 p : {o.a, o.b}) EXPECT_GT(track->distanceTo(p, 40.0f), Circuit::HALF + 0.2f);
}
