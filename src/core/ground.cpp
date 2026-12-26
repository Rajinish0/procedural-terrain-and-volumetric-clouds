#include "ground.h"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <future>
#include <random>

namespace {
    constexpr int GROUND_UNIT = 10; // texture unit
    constexpr int N = Ground::SIZE;

    struct Picture{
        std::vector<float> bright = std::vector<float>(N * N, 0.0f), height = std::vector<float>(N * N, 0.0f);
    };

    struct Random{
        std::mt19937 generator;
        float operator()(float from, float to){ return from + (to - from) * (float)(generator() >> 8) / 16777216.0f; }
    };

    int at(int x, int y){ return (y & (N - 1)) * N + (x & (N - 1)); }

    float hash(int x, int y, int seed){
        uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)seed * 2246822519u;
        h = (h ^ (h >> 13)) * 1274126177u;
        h = (h ^ (h >> 15)) * 2654435761u;
        return (float)((h ^ (h >> 16)) & 0xffffff) / 16777215.0f;
    }

    // smooth noise that repeats after cells.x and cells.y cells. u and v from 0 to 1
    float noise(float u, float v, glm::ivec2 cells, int seed){
        const float x = u * cells.x, y = v * cells.y;
        const int xi = (int)std::floor(x), yi = (int)std::floor(y);
        float fx = x - xi, fy = y - yi;
        fx = fx * fx * (3 - 2 * fx);
        fy = fy * fy * (3 - 2 * fy);
        auto corner = [&](int i, int j){ return hash(((xi + i) % cells.x + cells.x) % cells.x, ((yi + j) % cells.y + cells.y) % cells.y, seed); };
        return glm::mix(glm::mix(corner(0, 0), corner(1, 0), fx), glm::mix(corner(0, 1), corner(1, 1), fx), fy);
    }

    float fbm(float u, float v, glm::ivec2 cells, int octaves, int seed){
        float sum = 0.0f, amplitude = 0.5f, all = 0.0f;
        for (int o = 0; o < octaves; ++o, cells *= 2, amplitude *= 0.55f){
            sum += amplitude * noise(u, v, cells, seed + o);
            all += amplitude;
        }
        return sum / all;
    }

    template <typename F>
    void forPixels(F f){
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) f(x, y, (x + 0.5f) / N, (y + 0.5f) / N);
    }

    // seen from above: thousands of blades lying over each other, dark where one looks between them
    Picture paintGrass(){
        Picture p;
        Random random{std::mt19937(5u)};
        forPixels([&](int x, int y, float u, float v){ p.bright[at(x, y)] = 0.10f + 0.10f * fbm(u, v, {24, 24}, 3, 3); });
        for (int i = 0; i < 15000; ++i){
            const float x0 = random(0, N), y0 = random(0, N), length = random(16, 46), width = random(1.0f, 2.3f);
            // the ones next to each other lean to the same side
            const float swirl = noise(x0 / N, y0 / N, {7, 7}, 21) * 13.0f, angle = swirl + random(-1.1f, 1.1f), bend = random(-0.9f, 0.9f);
            const float clump = fbm(x0 / N, y0 / N, {9, 9}, 3, 31);
            const float top = random(0.30f, 0.75f) * (0.45f + 1.1f * clump), color = random(0.55f, 1.0f) * (0.55f + 0.9f * clump);
            float x = x0, y = y0;
            for (float s = 0.0f; s < length; s += 0.7f){
                const float t = s / length, a = angle + bend * t, z = top * std::sin(0.35f + 1.9f * t);
                const glm::vec2 way(std::cos(a), std::sin(a));
                const float w = width * (1.0f - 0.75f * t * t);
                for (float k = -w; k <= w; k += 0.6f){
                    const int q = at((int)std::floor(x - way.y * k), (int)std::floor(y + way.x * k));
                    if (z < p.height[q]) continue;
                    p.height[q] = z;
                    p.bright[q] = color * (0.30f + 0.85f * z) * (1.0f + 0.22f * k / w); // one half of a blade is brighter
                }
                x += way.x * 0.7f;
                y += way.y * 0.7f;
            }
        }
        return p;
    }

    // Broken along flat faces that lean in all directions, with cracks between them. Wider than high,
    // like the layers in a cliff
    Picture paintRock(){
        Picture p;
        auto faces = [](float u, float v, glm::ivec2 cells, int seed, float& crack){
            const float x = u * cells.x, y = v * cells.y;
            const int xi = (int)std::floor(x), yi = (int)std::floor(y);
            float first = 1e9f, second = 1e9f, height = 0.0f;
            for (int j = -1; j <= 1; ++j)
                for (int i = -1; i <= 1; ++i){
                    const int cx = ((xi + i) % cells.x + cells.x) % cells.x, cy = ((yi + j) % cells.y + cells.y) % cells.y;
                    const glm::vec2 d(x - (xi + i + 0.1f + 0.8f * hash(cx, cy, seed)), y - (yi + j + 0.1f + 0.8f * hash(cx, cy, seed + 1)));
                    const float distance = glm::length(d);
                    if (distance < first){
                        second = first;
                        first = distance;
                        height = 0.55f * hash(cx, cy, seed + 2) + d.x * (hash(cx, cy, seed + 3) - 0.5f) + d.y * (hash(cx, cy, seed + 4) - 0.35f);
                    }
                    else second = std::min(second, distance);
                }
            crack = second - first;
            return height;
        };
        forPixels([&](int x, int y, float u, float v){
            const float wu = u + 0.11f * (fbm(u, v, {4, 5}, 4, 40) - 0.5f), wv = v + 0.08f * (fbm(u, v, {4, 5}, 4, 50) - 0.5f);
            float c0, c1, c2;
            const float h0 = faces(wu, wv, {3, 5}, 60, c0), h1 = faces(wu, wv, {6, 15}, 70, c1), h2 = faces(wu, wv, {17, 34}, 80, c2);
            const float grain = fbm(u, v, {40, 40}, 3, 90), stains = fbm(u, v, {4, 4}, 4, 95);
            const float layers = fbm(wu, wv, {2, 30}, 3, 99);
            // most of the edges are only a change of direction, a real crack is rare
            const float open = 0.75f * glm::smoothstep(0.50f, 0.72f, fbm(u, v, {5, 5}, 3, 97));
            const float cracks = (1.0f - open * (1.0f - glm::smoothstep(0.0f, 0.045f, c0))) * (1.0f - 0.7f * open * (1.0f - glm::smoothstep(0.0f, 0.07f, c1)));
            const int q = at(x, y);
            p.height[q] = 0.80f * h0 + 0.40f * h1 + 0.16f * h2 + 0.34f * layers + 0.22f * grain - 0.12f * (1.0f - cracks);
            p.bright[q] = (0.02f + 0.22f * h0 + 0.40f * h1 + 0.38f * h2 + 0.52f * grain + 0.30f * stains + 0.42f * layers) * (0.55f + 0.45f * cracks);
        });
        return p;
    }

    // round stones of all sizes, the lower ones look out between the others
    Picture paintPebbles(){
        Picture p;
        Random random{std::mt19937(8u)};
        forPixels([&](int x, int y, float u, float v){
            p.bright[at(x, y)] = 0.12f + 0.12f * fbm(u, v, {40, 40}, 3, 7);
            p.height[at(x, y)] = 0.05f * fbm(u, v, {40, 40}, 3, 7);
        });
        for (int i = 0; i < 3600; ++i){
            const float size = random(0, 1), r = 4.0f + 19.0f * size * size * size * size, x0 = random(0, N), y0 = random(0, N);
            const float a = random(0, glm::pi<float>()), flat = random(0.60f, 1.0f), color = random(0.35f, 1.0f), below = random(-0.35f, 0.15f);
            for (int dy = (int)-r - 1; dy <= r + 1; ++dy)
                for (int dx = (int)-r - 1; dx <= r + 1; ++dx){
                    const glm::vec2 d((dx * std::cos(a) + dy * std::sin(a)) / r, (dy * std::cos(a) - dx * std::sin(a)) / (r * flat));
                    const float inside = 1.0f - glm::dot(d, d);
                    if (inside <= 0.0f) continue;
                    const float z = (std::pow(inside, 0.40f) + below) * (0.18f + r / 34.0f);
                    const int q = at((int)x0 + dx, (int)y0 + dy);
                    if (z < p.height[q]) continue;
                    p.height[q] = z;
                    const float speckle = hash((int)x0 + dx, (int)y0 + dy, 17);
                    p.bright[q] = color * (0.45f + 0.55f * std::pow(inside, 0.30f)) * (0.90f + 0.20f * speckle);
                }
        }
        return p;
    }

    // ripples and grains, and a few tiny stones
    Picture paintSand(){
        Picture p;
        Random random{std::mt19937(12u)};
        forPixels([&](int x, int y, float u, float v){
            const float bend = fbm(u, v, {4, 4}, 3, 110), grain = hash(x, y, 120), rough = fbm(u, v, {20, 20}, 4, 130);
            const float ripples = 0.5f + 0.5f * std::sin(glm::two_pi<float>() * (v * 13.0f + 2.6f * bend));
            const int q = at(x, y);
            p.height[q] = 0.30f * ripples * (0.3f + bend) + 0.22f * rough + 0.025f * grain;
            p.bright[q] = 0.78f + 0.10f * ripples + 0.20f * (rough - 0.5f) + 0.14f * (grain - 0.5f);
        });
        for (int i = 0; i < 170; ++i){
            const float x0 = random(0, N), y0 = random(0, N), r = random(1.0f, 3.2f), color = random(0.55f, 1.10f);
            for (int dy = -5; dy <= 5; ++dy)
                for (int dx = -5; dx <= 5; ++dx){
                    const float inside = 1.0f - (dx * dx + dy * dy) / (r * r);
                    if (inside <= 0.0f) continue;
                    const int q = at((int)x0 + dx, (int)y0 + dy);
                    p.bright[q] = color * (0.6f + 0.4f * inside);
                    p.height[q] += 0.10f * std::sqrt(inside);
                }
        }
        return p;
    }
}

std::vector<glm::u8vec4> Ground::paint(int layer){
    const Picture p = layer == GRASS ? paintGrass() : layer == ROCK ? paintRock() : layer == PEBBLES ? paintPebbles() : paintSand();

    double sum = 0.0;
    for (float b : p.bright) sum += b;
    const float brightness = 0.5f * (float)(N * N) / (float)sum;
    // the lowest and the highest percent don't count, otherwise a single stone decides
    std::vector<float> sorted = p.height;
    const size_t few = sorted.size() / 100;
    std::nth_element(sorted.begin(), sorted.begin() + few, sorted.end());
    const float lo = sorted[few];
    std::nth_element(sorted.begin(), sorted.end() - few, sorted.end());
    const float range = std::max(*(sorted.end() - few) - lo, 1e-5f);

    auto height = [&](int x, int y){ return glm::clamp((p.height[at(x, y)] - lo) / range, 0.0f, 1.0f); };
    std::vector<glm::u8vec4> pixels(N * N);
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x){
            const glm::vec2 slope(height(x + 1, y) - height(x - 1, y), height(x, y + 1) - height(x, y - 1));
            const glm::vec4 texel(p.bright[at(x, y)] * brightness, height(x, y), slope * 2.2f + 0.5f);
            pixels[at(x, y)] = glm::u8vec4(glm::clamp(texel, 0.0f, 1.0f) * 255.0f + 0.5f);
        }
    return pixels;
}

void Ground::create(){
    std::future<std::vector<glm::u8vec4>> pictures[LAYERS];
    for (int i = 0; i < LAYERS; ++i) pictures[i] = std::async(std::launch::async, paint, i);

    glGenTextures(1, &texture);
    glActiveTexture(GL_TEXTURE0 + GROUND_UNIT);
    glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
    glTexStorage3D(GL_TEXTURE_2D_ARRAY, 10, GL_RGBA8, SIZE, SIZE, LAYERS);
    for (int i = 0; i < LAYERS; ++i)
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, i, SIZE, SIZE, 1, GL_RGBA, GL_UNSIGNED_BYTE, pictures[i].get().data());
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    // the ground is seen from the side most of the time
    glTexParameterf(GL_TEXTURE_2D_ARRAY, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY */, 2.0f);
    glActiveTexture(GL_TEXTURE0);
}

Ground::~Ground(){
    if (texture) glDeleteTextures(1, &texture);
}

void Ground::bind(Shader& shader) const{
    glActiveTexture(GL_TEXTURE0 + GROUND_UNIT);
    glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
    glActiveTexture(GL_TEXTURE0);
    shader.setInt("ground", GROUND_UNIT);
}
