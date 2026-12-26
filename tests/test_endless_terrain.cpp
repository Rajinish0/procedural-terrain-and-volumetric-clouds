#include <endless_terrain.h>
#include "empty_context.h"

class EndlessTerrainTest : public EmptyContext {};


TEST(TerrainGenerationTest, ChunkDataHasCorrectSizeAndValues) {
    int size = 16;
    auto chunk = generateChunkData(size, glm::vec2(0.0f));

    // Check correct number of values
    ASSERT_EQ(chunk.heights_and_normals.size(), size * size);

    for (auto& hn : chunk.heights_and_normals) {
        float h = hn.x;
        ASSERT_GE(h, -1.0f);
        ASSERT_LE(h, 1.0f);

        // Normal values should be in [0,1] range due to normalization and mapping
        ASSERT_GE(hn.y, 0.0f);
        ASSERT_LE(hn.y, 1.0f);
        ASSERT_GE(hn.z, 0.0f);
        ASSERT_LE(hn.z, 1.0f);
        ASSERT_GE(hn.w, 0.0f);
        ASSERT_LE(hn.w, 1.0f);
    }
}

TEST_F(EndlessTerrainTest, HeightMapWrapperReceivesDataCorrectly) {
    HeightMapWrapper wrapper(16, glm::vec2(0.0f));

    // Wait briefly for async task to complete
    for (int i = 0; i < 100; ++i) {
        wrapper.update();
        if (wrapper.ready()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    EXPECT_TRUE(wrapper.ready());
}


// the mesh puts row i at z = (size - 1)/2 - i, the normals have to match that
TEST(TerrainGenerationTest, NormalsPointAwayFromRisingGround) {
    int size = 64;
    auto chunk = generateChunkData(size, glm::vec2(1000.0f, 500.0f));
    auto height = [&](int i, int j) {
        return chunk.heights_and_normals[funcs::flatten(i, j, size)].x * REngine::MAX_TERRAIN_HEIGHT;
    };

    for (int i = 1; i < size - 1; ++i) {
        for (int j = 1; j < size - 1; ++j) {
            glm::vec4 hn = chunk.heights_and_normals[funcs::flatten(i, j, size)];
            glm::vec3 normal = glm::vec3(hn.y, hn.z, hn.w) * 2.0f - 1.0f;
            float dx = (height(i, j + 1) - height(i, j - 1)) / 2.0f;
            float dz = (height(i - 1, j) - height(i + 1, j)) / 2.0f;
            glm::vec3 expected = glm::normalize(glm::vec3(-dx, 1.0f, -dz));
            ASSERT_GT(glm::dot(normal, expected), 0.97f) << "at row " << i << ", column " << j;
        }
    }
}

TEST(TerrainGenerationTest, AdjacentChunksAlignHorizontally) {
    int size = 241;
    float offset = size - 1;
    
    auto leftChunk = generateChunkData(size, glm::vec2(99.0f*offset, offset));
    auto rightChunk = generateChunkData(size, glm::vec2(100.0f*offset, offset));

    for (int i = 0; i < size; ++i) {
        glm::vec4 left = leftChunk.heights_and_normals[funcs::flatten(i, size - 1, size)];
        glm::vec4 right = rightChunk.heights_and_normals[funcs::flatten(i, 0, size)];
        ASSERT_NEAR(left.x, right.x, 0.01f) << "Mismatch at row " << i << " (height)";
        ASSERT_NEAR(left.y, right.y, 0.05f) << "Mismatch at row " << i << " (normal x)";
        ASSERT_NEAR(left.z, right.z, 0.05f) << "Mismatch at row " << i << " (normal y)";
        ASSERT_NEAR(left.w, right.w, 0.05f) << "Mismatch at row " << i << " (normal z)";
    }
}

TEST(TerrainGenerationTest, AdjacentChunksAlignVertically) {
    int size = 241;
    float offset = size - 1;
    
    auto topChunk = generateChunkData(size, glm::vec2(0.0f, -99.0f*offset));
    auto bottomChunk = generateChunkData(size, glm::vec2(0.0f, -100.0f*offset));

    for (int j = 0; j < size; ++j) {
        glm::vec4 top = topChunk.heights_and_normals[funcs::flatten(size - 1, j, size)];
        glm::vec4 bottom = bottomChunk.heights_and_normals[funcs::flatten(0, j, size)];

        ASSERT_NEAR(top.x, bottom.x, 0.01f) << "Mismatch at column " << j << " (height)";
        ASSERT_NEAR(top.y, bottom.y, 0.05f) << "Mismatch at column " << j << " (normal x)";
        ASSERT_NEAR(top.z, bottom.z, 0.05f) << "Mismatch at column " << j << " (normal y)";
        ASSERT_NEAR(top.w, bottom.w, 0.05f) << "Mismatch at column " << j << " (normal z)";
    }
}

// 16 bits per number have to be enough for the picture
TEST_F(EndlessTerrainTest, PackedChunksLookTheSame) {
    float height = 0.0f, angle = 0.0f, lowest = 1.0f;
    for (glm::vec2 center : {glm::vec2(480.0f, -720.0f), glm::vec2(-2400.0f, 1200.0f), glm::vec2(7200.0f, 4800.0f)}){
        _chunkData chunk = generateChunkData(SIZE, center);
        const VEC4_VEC original = chunk.heights_and_normals;
        const PackedChunk packed(std::move(chunk));
        ASSERT_EQ(packed.heights.size(), original.size());
        ASSERT_EQ(packed.normals.size(), original.size());
        EXPECT_EQ(packed.horizons.size(), 3u * LIGHT_SIZE * LIGHT_SIZE);
        for (size_t i = 0; i < original.size(); ++i) {
            const glm::vec4& v = original[i];
            height = std::max(height, std::fabs(packed.heights[i] / 32767.0f - v.x) * REngine::MAX_TERRAIN_HEIGHT);
            lowest = std::min(lowest, v.x);
            const glm::vec3 n = glm::normalize(glm::vec3(v.y, v.z, v.w) * 2.0f - 1.0f);
            const glm::vec2 s = glm::vec2(packed.normals[i]) / 65535.0f * 2.0f - 1.0f;
            const glm::vec3 m = glm::normalize(glm::vec3(s.x, std::sqrt(std::max(1.0f - glm::dot(s, s), 0.0f)), s.y));
            angle = std::max(angle, glm::length(n - m));
            ASSERT_GT(n.y, 0.0f);
        }
    }
    EXPECT_LT(height, 0.005f);
    EXPECT_LT(angle, glm::radians(0.2f));
    EXPECT_GT(lowest, -1.0f);
    printf("largest error: height %.4f units, slope %.4f degrees\n", height, glm::degrees(angle));
}
