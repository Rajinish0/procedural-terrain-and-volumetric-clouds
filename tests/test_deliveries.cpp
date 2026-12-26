#include <gtest/gtest.h>
#include "deliveries.h"
#include "lighting.h"

// Two villages with a pier each, the boat lies still at one of them
class DeliveriesTest : public ::testing::Test {
protected:
    const glm::vec2 home{0.0f, 0.0f}, other{300.0f, 0.0f};
    std::vector<Deliveries::Pier> piers = {
        {{0.0f, 6.0f, 50.0f}, {0.0f, 1.0f}, 12.0f, home},
        {{300.0f, 6.0f, 50.0f}, {0.0f, 1.0f}, 12.0f, other}};
    Boat boat{5.0f};
    Deliveries deliveries;
    int loaded = 0, delivered = 0, knocks = 0;
    glm::vec2 village{-1.0f};

    void run(float seconds, bool hasTarget, glm::vec2 target, bool space = false){
        for (int i = 0; i < (int)(seconds * 60.0f); ++i){
            const Deliveries::Result r = deliveries.update(1.0f / 60.0f, boat, piers, hasTarget, target, space);
            if (r.event == Deliveries::LOADED) ++loaded;
            if (r.event == Deliveries::DELIVERED) ++delivered;
            if (r.event != Deliveries::NOTHING) village = r.village;
            knocks += r.knocks;
        }
    }
    size_t drawn(bool sailing = true){
        std::vector<glm::mat4> crates;
        deliveries.place(boat, piers, sailing, crates);
        return crates.size();
    }
};

TEST_F(DeliveriesTest, LoadsAtOnePierAndUnloadsAtTheOther) {
    boat.place({0.0f, 55.0f}, 0.0f);
    run(3.0f, true, other);
    EXPECT_EQ(loaded, 1);
    EXPECT_EQ(village, home);
    EXPECT_EQ(deliveries.getCargo(), Deliveries::PLACES);
    EXPECT_EQ(knocks, Deliveries::PLACES);

    boat.place({300.0f, 55.0f}, 0.0f);
    run(2.5f, true, other);
    EXPECT_EQ(delivered, 1);
    EXPECT_EQ(village, other);
    EXPECT_EQ(knocks, 2 * Deliveries::PLACES);
}

TEST_F(DeliveriesTest, KeepsThePackagesInOtherVillages) {
    boat.place({0.0f, 55.0f}, 0.0f);
    run(10.0f, true, other);
    run(3.0f, false, other); // no target at all
    EXPECT_EQ(loaded, 1);
    EXPECT_EQ(delivered, 0);
    EXPECT_EQ(deliveries.getCargo(), Deliveries::PLACES);
}

TEST_F(DeliveriesTest, NothingHappensAwayFromThePier) {
    boat.place({0.0f, 50.0f + Deliveries::REACH + 1.0f}, 0.0f);
    run(3.0f, true, other, true);
    EXPECT_EQ(loaded, 0);
    EXPECT_EQ(deliveries.getCargo(), 0);
}

TEST_F(DeliveriesTest, SpaceDoesNotWait) {
    boat.place({0.0f, 55.0f}, 0.0f);
    run(0.1f, true, other);
    EXPECT_EQ(loaded, 0);
    run(0.1f, true, other, true);
    EXPECT_EQ(loaded, 1);
}

TEST_F(DeliveriesTest, PackagesWaitOnlyForAnEmptyBoatNearby) {
    boat.place({0.0f, 70.0f}, 0.0f);
    EXPECT_EQ(drawn(), (size_t)Deliveries::PLACES); // the other pier is too far away
    EXPECT_EQ(drawn(false), 0u);
    boat.place({0.0f, 55.0f}, 0.0f);
    run(3.0f, true, other);
    EXPECT_EQ(drawn(), (size_t)Deliveries::PLACES); // now they are on the deck
}

TEST_F(DeliveriesTest, FindsTheNearestPier) {
    EXPECT_EQ(Deliveries::nearest(piers, {10.0f, 60.0f}, 900.0f), &piers[0]);
    EXPECT_EQ(Deliveries::nearest(piers, {10.0f, 60.0f}, 900.0f, &other), &piers[1]);
    EXPECT_EQ(Deliveries::nearest(piers, {10.0f, 60.0f}, 5.0f), nullptr);
}

TEST(AuroraTest, OnlyAtNight) {
    for (float t = 0.0f; t < 1000.0f; t += 7.0f){
        Lighting noon = Lighting::at(glm::radians(90.0f)), midnight = Lighting::at(glm::radians(270.0f));
        noon.time = midnight.time = t;
        noon.addAurora(1.0f);
        midnight.addAurora(1.0f);
        EXPECT_FLOAT_EQ(noon.aurora, 0.0f);
        EXPECT_GT(midnight.aurora, 0.15f);
        EXPECT_LE(midnight.aurora, 1.01f);
    }
}
