#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include "trees.h"

TEST(TreeModelsTest, FitsIntoItsPictures) {
    ASSERT_EQ((int)TreeModels::SPRUCE, (int)Forest::SPRUCE);
    ASSERT_EQ((int)TreeModels::BIRCH, (int)Forest::BIRCH);
    for (int kind = 0; kind < TreeModels::KINDS; ++kind) {
        const auto mesh = TreeModels::build(kind);
        ASSERT_EQ(mesh.size() % 3, 0u);
        EXPECT_GT(mesh.size(), kind == TreeModels::BARE_BIRCH ? 700u : 900u);
        EXPECT_LT(mesh.size(), 3000u); // hundreds of them are close to the camera in a forest
        float highest = 0.0f, widest = 0.0f;
        for (const auto& v : mesh) {
            const float r = std::hypot(v.position.x, v.position.z);
            ASSERT_LT(r, TreeModels::REACH) << "kind " << kind;
            ASSERT_GT(v.position.y, -0.03f); // the lowest branches may lie on the ground
            ASSERT_LT(v.position.y, 1.001f);
            ASSERT_NEAR(glm::length(v.normal), 1.0f, 1e-3f);
            ASSERT_GE(v.light, 0.0f);
            ASSERT_LE(v.light, 1.0f);
            ASSERT_GE(std::min(v.look.x, v.look.y), 0.0f);
            ASSERT_LE(std::max(v.look.x, v.look.y), 1.0f);
            highest = std::max(highest, v.position.y);
            widest = std::max(widest, r);
        }
        EXPECT_GT(highest, 0.93f); // Forest::Tree::height is really its height
        EXPECT_GT(widest, 0.90f);
    }
}

TEST(TreeModelsTest, FoliageHasLeavesAndHoles) {
    const int N = TreeModels::FOLIAGE;
    for (int kind = 0; kind < TreeModels::KINDS; ++kind) {
        const auto image = TreeModels::paintFoliage(kind);
        ASSERT_EQ((int)image.size(), N * N);
        int covered = 0, border = 0;
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                const bool leaf = image[y * N + x].a > 115;
                covered += leaf;
                // a branch only touches the border where it grows out of the trunk
                if (leaf && ((y == 0 && kind != TreeModels::BARE_BIRCH) || y == N - 1 || x == N - 1 || (kind != TreeModels::SPRUCE && x == 0))) ++border;
            }
        EXPECT_GT(covered, N * N * (kind == TreeModels::BARE_BIRCH ? 0.08f : 0.30f)) // twigs are thin
            << "kind " << kind;
        EXPECT_LT(covered, N * N * 8 / 10) << "kind " << kind;
        EXPECT_LT(border, N / 20) << "kind " << kind;
    }
}
