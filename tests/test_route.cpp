#include <gtest/gtest.h>
#include "route.h"

// a long wall of land with an opening far above
static float wall(glm::vec2 p){ return std::fabs(p.x - 100.0f) < 15.0f && p.y > -150.0f ? -3.0f : 5.0f; }
// an island around the target
static float ring(glm::vec2 p){ const float r = glm::length(p - glm::vec2(300.0f, 0.0f)); return r > 60.0f && r < 90.0f ? -3.0f : 5.0f; }

static int search(Route& route, glm::vec2 from, glm::vec2 to){
    int frames = 0;
    do route.sail(from, to); while (++frames < 2000 && route.isSearching());
    return frames;
}

TEST(RouteTest, FliesStraight) {
    Route route(wall, 1.0f);
    route.fly({0.0f, 0.0f}, {200.0f, 0.0f});
    EXPECT_EQ(route.getPoints().size(), 2u);
}

TEST(RouteTest, SailsStraightOnOpenWater) {
    Route route([](glm::vec2){ return 5.0f; }, 1.0f);
    search(route, {3.0f, 2.0f}, {400.0f, 170.0f});
    EXPECT_EQ(route.getPoints().size(), 2u);
}

TEST(RouteTest, SailsAroundTheLand) {
    Route route(wall, 1.0f);
    search(route, {0.0f, 0.0f}, {200.0f, 0.0f});
    const std::vector<glm::vec2>& points = route.getPoints();
    ASSERT_GT(points.size(), 2u);
    EXPECT_EQ(points.front(), glm::vec2(0.0f, 0.0f));
    EXPECT_EQ(points.back(), glm::vec2(200.0f, 0.0f));
    float length = 0.0f;
    for (size_t i = 0; i + 1 < points.size(); ++i){
        length += glm::distance(points[i], points[i + 1]);
        for (float t = 0.0f; t <= 1.0f; t += 0.01f)
            EXPECT_GT(wall(glm::mix(points[i], points[i + 1], t)), 0.0f);
    }
    EXPECT_LT(length, 420.0f); // the shortest one has about 365
}

TEST(RouteTest, GivesUpWhenThereIsNoWay) {
    Route route(ring, 1.0f);
    search(route, {0.0f, 0.0f}, {300.0f, 0.0f});
    EXPECT_TRUE(route.hasFailed());
    EXPECT_TRUE(route.getPoints().empty());
    search(route, {0.0f, 0.0f}, {150.0f, 0.0f}); // another target is fine
    EXPECT_FALSE(route.hasFailed());
}

TEST(RouteTest, SearchesAgainWhenAstray) {
    Route route([](glm::vec2){ return 5.0f; }, 1.0f);
    search(route, {0.0f, 0.0f}, {400.0f, 0.0f});
    search(route, {100.0f, 20.0f}, {400.0f, 0.0f});
    EXPECT_EQ(route.getPoints().front(), glm::vec2(0.0f, 0.0f));
    search(route, {100.0f, 50.0f}, {400.0f, 0.0f});
    EXPECT_EQ(route.getPoints().front(), glm::vec2(100.0f, 50.0f));
}

TEST(RouteTest, DotsStayInPlace) {
    Route route(wall, 1.0f);
    route.fly({0.0f, 0.0f}, {200.0f, 0.0f});
    EXPECT_EQ(route.dots({0.0f, 0.0f}, 30.0f, 1000.0f).size(), 6u);
    route.fly({10.0f, 0.0f}, {200.0f, 0.0f});
    const std::vector<glm::vec2> dots = route.dots({10.0f, 0.0f}, 30.0f, 100.0f);
    ASSERT_EQ(dots.size(), 3u); // the others are too far away
    EXPECT_NEAR(dots.back().x, 20.0f, 0.01f);
}
