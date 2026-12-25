#include <gtest/gtest.h>
#include "birds.h"
#include "endless_terrain.h"

static const float WATER = 5.0f, DAY = 0.5f, NIGHT = -0.6f, DT = 1.0f / 50.0f;

// flies straight ahead and calls check(birds, airplane) after every step
template <typename F>
static void fly(Birds& birds, glm::vec3& airplane, float seconds, float sunHeight, F check) {
    for (int i = 0; i < seconds / DT; ++i) {
        airplane += glm::vec3(0.0f, 0.0f, -34.0f) * DT;
        birds.update(DT, airplane, sunHeight);
        check();
    }
}

TEST(BirdsTest, KnowsTheTerrain) {
    Birds birds(WATER);
    const glm::vec2 center(480.0f, -960.0f);
    const float unit = SCALE / chunkSize;
    auto chunk = generateChunkData(SIZE, center);
    float worst = 0.0f;
    for (int i = 0; i < SIZE; i += 20) {
        for (int j = 0; j < SIZE; j += 20) {
            glm::vec2 cell((float)j / chunkSize - 0.5f, 0.5f - (float)i / chunkSize);
            float h = chunk.heights_and_normals[i * SIZE + j].x * REngine::MAX_TERRAIN_HEIGHT;
            worst = std::max(worst, std::fabs(birds.ground((center + cell * (float)chunkSize) * unit) - h));
        }
    }
    EXPECT_LT(worst, 6.0f); // the drawn terrain only has more small details
}

TEST(BirdsTest, StaysAboveGroundAndNearTheAirplane) {
    Birds birds(WATER);
    glm::vec3 airplane(-100.0f, 40.0f, 0.0f);
    long frames = 0, seen = 0;
    fly(birds, airplane, 90.0f, DAY, [&] {
        ++frames;
        bool close = false;
        for (const auto& b : birds.getInstances()) {
            ASSERT_TRUE(std::isfinite(b.position.x + b.position.y + b.position.z + b.bank + b.phase));
            ASSERT_GT(b.position.y, std::max(birds.ground({b.position.x, b.position.z}), WATER) + 0.9f);
            ASSERT_LT(b.position.y, 145.0f);
            float distance = glm::distance(b.position, airplane);
            ASSERT_LT(distance, Birds::VIEW_DISTANCE + 100.0f);
            close |= distance < 200.0f;
        }
        seen += close;
    });
    EXPECT_GT(seen, frames * 6 / 10); // there is usually something to look at
}

TEST(BirdsTest, SleepsAtNight) {
    Birds birds(WATER);
    glm::vec3 airplane(-100.0f, 40.0f, 0.0f);
    auto nothing = [] {};
    fly(birds, airplane, 5.0f, DAY, nothing);
    EXPECT_GT(birds.getInstances().size(), 20u);
    fly(birds, airplane, 5.0f, NIGHT, nothing);
    EXPECT_TRUE(birds.getInstances().empty());
    fly(birds, airplane, 20.0f, NIGHT, [&] { ASSERT_TRUE(birds.getInstances().empty()); });
    fly(birds, airplane, 8.0f, DAY, nothing);
    EXPECT_GT(birds.getInstances().size(), 20u);
}

TEST(BirdsTest, CanBeSwitchedOff) {
    Birds birds(WATER);
    glm::vec3 airplane(-100.0f, 40.0f, 0.0f);
    fly(birds, airplane, 3.0f, DAY, [] {});
    birds.enabled = false;
    fly(birds, airplane, 3.0f, DAY, [] {});
    EXPECT_TRUE(birds.getInstances().empty());
}

TEST(BirdsTest, NeverPopsUpOrJumps) {
    Birds birds(WATER);
    glm::vec3 airplane(-100.0f, 40.0f, 0.0f);
    std::vector<Birds::Instance> last;
    fly(birds, airplane, 60.0f, DAY, [&] {
        const auto& now = birds.getInstances();
        if (now.size() == last.size()) {
            for (size_t i = 0; i < now.size(); ++i) {
                ASSERT_LT(glm::distance(now[i].position, last[i].position), 40.0f * DT + 0.6f);
                ASSERT_LT(std::fabs(now[i].size - last[i].size), 0.05f);
            }
        }
        last = now;
    });
}

// aims at the middle of a flock again and again
TEST(BirdsTest, GetsOutOfTheWay) {
    int close = 0, passes = 0;
    for (unsigned int seed = 1; seed <= 12; ++seed) {
        Birds birds(WATER, seed);
        glm::vec3 airplane(-100.0f, 40.0f, 0.0f);
        fly(birds, airplane, 3.0f, DAY, [] {});
        const auto start = birds.getInstances();
        ASSERT_FALSE(start.empty());
        const glm::vec3 target = start[4].position;
        const glm::vec3 dir = glm::normalize(glm::vec3(1.0f, 0.0f, 0.3f));
        // appears 3 seconds away. The birds fly on meanwhile, so follow the first ones of the flock
        airplane = target - dir * 100.0f;
        float nearest = 1e9f;
        for (int i = 0; i < 5.0f / DT; ++i) {
            const auto& now = birds.getInstances();
            if (now.size() > 4 && glm::distance(now[4].position, airplane) > 30.0f)
                airplane += glm::normalize(now[4].position - airplane) * 34.0f * DT;
            else
                airplane += dir * 34.0f * DT;
            birds.update(DT, airplane, DAY);
            for (const auto& b : birds.getInstances())
                nearest = std::min(nearest, glm::distance(b.position, airplane));
        }
        ++passes;
        close += nearest < 2.5f; // the wings reach that far
    }
    EXPECT_LE(close, passes / 6);
}
