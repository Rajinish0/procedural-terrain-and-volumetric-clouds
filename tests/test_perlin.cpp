#include <gtest/gtest.h>
#include <perlin.h>


constexpr float EPSILON = 1e-4;
constexpr size_t OCTAVES = 4;
constexpr float FREQ_MULT = 2.0f;
constexpr float AMPL_MULT = 0.5f;
Perlin2d perlin(256, 4);

TEST(PerlinTest, NoiseIsSame)
{
    float noise1 = perlin.noise(0.1f, 0.1f);

    float noise2 = perlin.noise(0.1f, 0.1f);

    EXPECT_NEAR(noise1, noise2, EPSILON);
}

TEST(PerlinTest, NoiseIsDistinct)
{
    float noise1 = perlin.noise(0.1f, 0.1f);

    float noise2 = perlin.noise(0.1f, 0.2f);

    EXPECT_GE(std::fabs(noise1 - noise2), EPSILON);
}

TEST(PerlinTest, FBMisCorrect)
{
    float out = 0.0f,
          x = 0.1f, 
          y = 0.1f;

    float a = 1, p = 1, max = 0.0f;

    for (int i =0; i < OCTAVES; ++i)
    {
        out += p * perlin.noise(x * a, y * a);
        p *= 0.5f;
        a *= 2.0f;
        max += p;
    }

    float fbm = std::fmax(0.0f, out/max);

    EXPECT_NEAR(
        perlin.perlin(x, y),
        fbm,
        EPSILON
    );
}

// a fjord that ends in a cliff would not be a good place to live
TEST(TerrainTest, HasFjordsShoresAndMountains) {
    Perlin2d perlin(256, 8);
    const float SPACING = 9.0f;
    int water = 0, shore = 0, hills = 0, mountains = 0, total = 0;
    float highest = 0.0f, lowest = 0.0f;
    for (int i = -150; i < 150; ++i) {
        for (int j = -150; j < 150; ++j) {
            const float h = perlin.terrainHeight(i * SPACING / 200.0f, j * SPACING / 200.0f, 6) * 128.0f;
            ASSERT_TRUE(std::isfinite(h));
            ++total;
            water += h < 5.0f;
            shore += h >= 5.0f && h < 18.0f;
            hills += h >= 18.0f && h <= 45.0f;
            mountains += h > 45.0f;
            highest = std::max(highest, h);
            lowest = std::min(lowest, h);
        }
    }
    EXPECT_GT(water, total / 8);
    EXPECT_GT(shore, total / 10);
    EXPECT_GT(mountains, total / 14);
    EXPECT_LT(mountains, total / 6) << "too many mountains";
    EXPECT_GT(hills, mountains);
    EXPECT_LE(highest, 128.0f);
    EXPECT_GT(highest, 100.0f);
    EXPECT_GT(lowest, -52.0f);
}
