#include "tree_models.h"
#include "engine_consts.h"
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <iostream>
#include <random>

namespace {
    constexpr int FOLIAGE_UNIT = 7, PICTURE_UNIT = 8; // texture units
    const glm::vec3 UP(0.0f, 1.0f, 0.0f);

    struct Random{
        std::mt19937 generator;
        float operator()(float from, float to){ return from + (to - from) * (float)(generator() >> 8) / 16777216.0f; }
    };

    glm::vec3 around(float angle){ return {std::cos(angle), 0.0f, std::sin(angle)}; }
}

TreeModels::~TreeModels(){
    if (!buffer) return;
    glDeleteBuffers(1, &buffer);
    glDeleteVertexArrays(1, &VAO);
    glDeleteTextures(1, &foliage);
    glDeleteTextures(2, pictures);
}

// ---------------------------------------------------------------------------------------------

std::vector<TreeModels::Vertex> TreeModels::build(int kind){
    std::vector<Vertex> mesh;
    Random random{std::mt19937(kind == SPRUCE ? 9u : 4u)};
    const float w = WIDTH[kind];
    auto quad = [&](const Vertex& a, const Vertex& b, const Vertex& c, const Vertex& d){
        for (const Vertex& v : {a, b, c, a, c, d}) mesh.push_back(v);
    };
    auto stick = [&](glm::vec3 from, glm::vec3 to, float r0, float r1, int sides, float light){
        const glm::vec3 way = glm::normalize(to - from), x = glm::normalize(glm::cross(way, glm::vec3(0.3f, 0.1f, 1.0f))), y = glm::cross(way, x);
        for (int i = 0; i < sides; ++i){
            auto at = [&](int k, float v){
                const float a = glm::two_pi<float>() * k / sides;
                const glm::vec3 n = x * std::cos(a) + y * std::sin(a);
                return Vertex{glm::mix(from, to, v) + n * glm::mix(r0, r1, v), n, light, {0.0f, 0.0f, TRUNK}};
            };
            quad(at(i, 0), at(i + 1, 0), at(i + 1, 1), at(i, 1));
        }
    };

    if (kind == SPRUCE){ // a spruce: branches in rings, each one like a small roof that hangs down to both sides
        const int RINGS = 17;
        stick({0, 0, 0}, {0, 0.40f, 0}, 0.017f, 0.012f, 6, 0.45f);
        for (int ring = 0; ring < RINGS; ++ring){
            const float t = (float)ring / (RINGS - 1), y = glm::mix(0.115f, 0.945f, std::pow(t, 0.95f));
            const float reach = w * std::pow(1.0f - (y - 0.07f) / 0.97f, 0.88f) * (ring == 0 ? 0.88f : 1.0f);
            const int n = (int)std::round(glm::mix(9.0f, 4.0f, t));
            for (int i = 0; i < n; ++i){
                const float angle = glm::two_pi<float>() * (i + random(-0.22f, 0.22f)) / n + ring * 2.4f;
                const glm::vec3 out = around(angle), side = glm::cross(UP, out);
                const float length = reach * random(0.76f, 1.14f) + 0.012f, wide = reach * glm::mix(0.40f, 0.60f, t) + 0.006f, lift = random(-0.026f, 0.026f);
                auto at = [&](float u, float v){
                    // up from the trunk, then it bends down with its weight
                    const float bend = 0.10f * u - 0.56f * u * u;
                    const glm::vec3 p = out * (length * u) + side * (wide * v * (1.0f - 0.25f * u)) + UP * (y + lift + length * (0.20f + bend) - 0.62f * wide * std::fabs(v));
                    const glm::vec3 normal = glm::normalize(out * 0.75f + UP * 0.75f + side * (0.75f * v));
                    const float light = glm::mix(0.26f, 1.0f, glm::smoothstep(0.05f, 0.95f, u)) * glm::mix(0.74f, 1.0f, t) * (1.0f - 0.18f * std::fabs(v));
                    return Vertex{p, normal, light, {u, 0.5f + 0.5f * v, LEAVES}};
                };
                for (float v : {-1.0f, 1.0f})
                    for (int k = 0, parts = ring < 9 ? 2 : 1; k < parts; ++k){
                        const float a = (float)k / parts, b = (k + 1.0f) / parts;
                        quad(at(a, 0), at(b, 0), at(b, v), at(a, v));
                    }
            }
        }
        for (int i = 0; i < 2; ++i){ // the top
            const glm::vec3 side = around(0.7f + i * glm::half_pi<float>()) * 0.020f;
            auto at = [&](float u, float v){ return Vertex{UP * glm::mix(0.90f, 1.0f, u) + side * v, glm::normalize(side * v * 12.0f + UP), 1.0f, {u, 0.5f + 0.5f * v, LEAVES}}; };
            quad(at(0, -1), at(1, -1), at(1, 1), at(0, 1));
        }
        // the dark inside, so that nobody can look through
        for (int i = 0; i < 8; ++i){
            auto at = [&](int k, float y, float r){ const glm::vec3 out = around(glm::two_pi<float>() * k / 8); return Vertex{out * r + UP * y, glm::normalize(out + UP * 0.3f), 0.22f, {0.95f - 0.9f * y, 0.2f + 0.6f * (k % 2), INSIDE}}; };
            quad(at(i, 0.12f, 0.36f * w), at(i + 1, 0.12f, 0.36f * w), at(i + 1, 0.90f, 0.02f * w), at(i, 0.90f, 0.02f * w));
        }
    }
    else { // a birch: a crown of some clouds of leaves, or of twigs in the winter
        const glm::vec4 clouds[] = {
            { 0.00f, 0.83f,  0.01f, 0.135f}, { 0.10f, 0.71f,  0.06f, 0.150f}, {-0.10f, 0.73f, -0.05f, 0.145f}, { 0.03f, 0.67f, -0.14f, 0.150f},
            {-0.07f, 0.63f,  0.15f, 0.150f}, { 0.18f, 0.54f, -0.07f, 0.145f}, {-0.19f, 0.55f,  0.02f, 0.145f}, { 0.09f, 0.50f,  0.18f, 0.140f},
            {-0.09f, 0.48f, -0.17f, 0.140f}, { 0.02f, 0.42f,  0.02f, 0.150f}};
        const glm::vec3 fork(0.0f, 0.30f, 0.0f), middle(0.0f, 0.55f, 0.0f);
        stick({0, 0, 0}, fork, 0.018f, 0.014f, 6, 0.65f);
        for (int i : {0, 1, 4, 6, 8}) stick(fork - UP * 0.02f, glm::vec3(clouds[i]), 0.010f, kind == BARE_BIRCH ? 0.0012f : 0.004f, 4, 0.40f);
        for (const glm::vec4& cloud : clouds){
            const glm::vec3 center(cloud);
            if (kind == BARE_BIRCH){
                const glm::vec3 outwards = glm::normalize(center - glm::vec3(0.0f, 0.42f, 0.0f) + UP * 0.05f);
                const int FANS = 11;
                for (int i = 0; i < FANS; ++i){
                    const float up = 1.0f - 1.7f * (i + 0.5f) / FANS;
                    const glm::vec3 dir = around(i * 2.39996f + cloud.x * 40.0f) * std::sqrt(1.0f - up * up) + UP * up;
                    const glm::vec3 y = glm::normalize(dir * 0.75f + outwards * 0.55f + UP * 0.40f), from = center - outwards * cloud.w * 0.45f + dir * cloud.w * 0.12f;
                    const glm::vec3 x = glm::normalize(glm::cross(y, glm::vec3(random(-1, 1), random(-1, 1), random(-1, 1)) + 1e-3f));
                    const float length = cloud.w * random(1.10f, 1.45f), wide = length * 0.48f;
                    auto at = [&](float u, float v){
                        const glm::vec3 q = from + x * (u * wide) + y * (v * length);
                        return Vertex{q, glm::normalize(dir * 0.6f + UP * 0.7f), glm::mix(0.62f, 1.0f, v), {0.5f + 0.5f * u, v, LEAVES}};
                    };
                    quad(at(-1, 0), at(1, 0), at(1, 1), at(-1, 1));
                }
                continue;
            }
            const int CARDS = 12;
            for (int i = 0; i < CARDS; ++i){
                const float up = 1.0f - 2.0f * (i + 0.5f) / CARDS;
                const glm::vec3 dir = around(i * 2.39996f + cloud.x * 40.0f) * std::sqrt(1.0f - up * up) + UP * up;
                const glm::vec3 p = center + dir * cloud.w * glm::vec3(1.0f, 0.88f, 1.0f) * random(0.62f, 0.90f);
                const glm::vec3 facing = glm::normalize(dir + glm::vec3(random(-1, 1), random(-1, 1), random(-1, 1)) * 0.75f);
                const glm::vec3 x0 = glm::normalize(glm::cross(facing, glm::vec3(0.31f, 0.9f, 0.2f))), y0 = glm::cross(facing, x0);
                const float turn = random(0.0f, 6.28f), size = cloud.w * random(0.62f, 0.86f);
                const glm::vec3 x = (x0 * std::cos(turn) + y0 * std::sin(turn)) * size, y = (y0 * std::cos(turn) - x0 * std::sin(turn)) * size;
                auto at = [&](float u, float v){
                    const glm::vec3 q = p + x * u + y * v;
                    // light like on one round crown with some bumps
                    const glm::vec3 normal = glm::normalize(glm::normalize(q - center) * 0.75f + glm::normalize(q - middle) * 0.75f + UP * 0.2f);
                    const float outside = glm::length((q - middle) / glm::vec3(0.34f, 0.40f, 0.34f));
                    const float light = (0.28f + 0.72f * glm::smoothstep(0.35f, 1.0f, outside)) * (0.60f + 0.40f * glm::smoothstep(0.30f, 0.80f, q.y)) * (0.80f + 0.20f * dir.y);
                    return Vertex{q, normal, glm::clamp(light, 0.0f, 1.0f), {0.5f + 0.5f * u, 0.5f + 0.5f * v, LEAVES}};
                };
                quad(at(-1, -1), at(1, -1), at(1, 1), at(-1, 1));
            }
            auto ball = [&](int i, int j){
                const float a = glm::two_pi<float>() * i / 5, b = glm::pi<float>() * (j / 3.0f - 0.5f);
                const glm::vec3 dir = around(a) * std::cos(b) + UP * std::sin(b);
                return Vertex{center + dir * cloud.w * 0.62f, dir, 0.22f, {0.3f + 0.4f * (i % 2), 0.2f + 0.2f * j, INSIDE}};
            };
            for (int i = 0; i < 5; ++i) for (int j = 0; j < 3; ++j) quad(ball(i, j), ball(i + 1, j), ball(i + 1, j + 1), ball(i, j + 1));
        }
    }
    // it has to fit into the pictures, otherwise they would cut it off
    float top = 0.0f, side = 0.0f;
    for (const Vertex& v : mesh){
        top = std::max(top, v.position.y);
        side = std::max(side, glm::length(glm::vec2(v.position.x, v.position.z)));
    }
    side = std::max(w, side / (0.99f * REACH));
    for (Vertex& v : mesh) v.position /= glm::vec3(side, top, side);
    return mesh;
}

std::vector<glm::u8vec4> TreeModels::paintFoliage(int kind){
    const int N = FOLIAGE;
    std::vector<glm::vec4> image(N * N, glm::vec4(0.45f, 0.5f, 0.0f, 0.0f)); // brightness, color, -, cover
    Random random{std::mt19937(kind == SPRUCE ? 5u : 21u)};

    // a leaf or a needle: pointed at both ends, with a lighter line in the middle
    auto leaf = [&](glm::vec2 from, glm::vec2 way, float width, float bright, float color, float line){
        const float length = glm::length(way);
        const glm::vec2 along = way / length, right(-along.y, along.x);
        const glm::vec2 a = glm::min(from, from + way) - width - 0.01f, b = glm::max(from, from + way) + width + 0.01f;
        for (int y = std::max((int)(a.y * N), 0); y <= std::min((int)(b.y * N), N - 1); ++y)
            for (int x = std::max((int)(a.x * N), 0); x <= std::min((int)(b.x * N), N - 1); ++x){
                const glm::vec2 p = (glm::vec2(x, y) + 0.5f) / (float)N - from;
                const float u = glm::dot(p, along) / length, v = glm::dot(p, right);
                if (u < 0.0f || u > 1.0f) continue;
                const float edge = width * std::pow(std::sin(glm::pi<float>() * std::pow(u, 0.8f)), 0.75f);
                const float cover = glm::clamp((edge - std::fabs(v)) * N + 0.5f, 0.0f, 1.0f);
                if (cover <= 0.0f) continue;
                const float shade = bright * (1.0f + line * std::exp(-v * v * N * N * 0.4f) + 0.10f * (v > 0.0f ? 1.0f : -1.0f));
                glm::vec4& pixel = image[y * N + x];
                pixel = glm::vec4(glm::mix(pixel.x, shade, cover), glm::mix(pixel.y, color, cover), 0.0f, std::max(pixel.w, cover));
            }
    };

    if (kind == SPRUCE){ // a branch from the left to the right, with twigs that point forwards
        auto twig = [&](glm::vec2 from, glm::vec2 way, float bright){
            const float length = glm::length(way);
            const int needles = (int)(length * 120.0f) + 5;
            const float color = random(0.0f, 1.0f);
            for (int i = 0; i < needles; ++i){
                const float t = (float)i / needles;
                const glm::vec2 p = from + way * t, along = way / length;
                for (float side : {-1.0f, 1.0f}){
                    const float a = side * random(0.55f, 0.95f), size = random(0.028f, 0.056f) * (1.0f - 0.35f * t);
                    const glm::vec2 dir(along.x * std::cos(a) - along.y * std::sin(a), along.x * std::sin(a) + along.y * std::cos(a));
                    leaf(p, dir * size, 0.0046f, bright * random(0.60f, 1.25f) * glm::mix(0.65f, 1.2f, t), color, 0.0f);
                }
            }
            leaf(from, way * 1.04f, 0.0045f, bright * 0.55f, 0.9f, 0.0f);
        };
        for (int layer = 0; layer < 2; ++layer) // the lower ones first
            for (int i = 0; i < 13; ++i)
                for (float side : {-1.0f, 1.0f}){
                    const float u = (i + 0.5f * layer + random(-0.2f, 0.2f)) / 13.5f;
                    const float reach = 0.47f * std::pow(std::max(1.0f - u, 0.0f), 0.62f) * glm::smoothstep(-0.25f, 0.18f, u) * random(0.55f, 1.03f);
                    if (reach < 0.03f) continue;
                    const float a = side * random(0.85f, 1.10f);
                    glm::vec2 way = glm::vec2(std::cos(a), std::sin(a)) * reach / std::sin(std::fabs(a));
                    way *= std::min(1.0f, (0.985f - u) / std::max(way.x, 0.001f));
                    twig({u, 0.5f}, way, layer ? 0.82f : 0.38f);
                }
        twig({0.0f, 0.5f}, {0.97f, 0.0f}, 0.85f);
    }
    else if (kind == BARE_BIRCH){ // a branch from below that divides again and again
        std::function<void(glm::vec2, float, float, float, int)> grow = [&](glm::vec2 from, float angle, float length, float width, int depth){
            glm::vec2 p = from;
            for (int i = 0; i < 4; ++i){ // a little crooked
                angle += random(-0.10f, 0.10f);
                const glm::vec2 way = glm::vec2(std::sin(angle), std::cos(angle)) * length * 0.25f, end = p + way * 1.2f;
                if (end.x < 0.03f || end.x > 0.97f || end.y > 0.97f) return; // the picture ends here
                leaf(p - way * 0.15f, way * 1.3f, width, glm::mix(0.45f, 0.75f, depth / 4.0f), random(0.0f, 1.0f), 0.0f);
                p += way;
                if (depth < 4 && i > 0)
                    for (float side : {-1.0f, 1.0f})
                        if (random(0.0f, 1.0f) < 0.72f) grow(p, angle + side * random(0.35f, 0.75f), length * random(0.42f, 0.60f), std::max(width * 0.62f, 0.0034f), depth + 1);
            }
        };
        grow({0.5f, 0.0f}, 0.0f, 0.62f, 0.011f, 0);
    }
    else { // a bunch of leaves, the upper ones are lighter
        const int LEAFS = 95;
        for (int i = 0; i < LEAFS; ++i){
            const float t = (float)i / LEAFS, a = random(0.0f, 6.28f), r = 0.38f * std::sqrt(random(0.0f, 1.0f));
            const glm::vec2 p = 0.5f + glm::vec2(std::cos(a), std::sin(a)) * r;
            const float b = a + random(-1.1f, 1.1f), size = random(0.085f, 0.130f);
            const glm::vec2 way = glm::vec2(std::cos(b), std::sin(b)) * size;
            leaf(p - way * 0.35f, way, size * 0.30f, glm::mix(0.42f, 0.92f, t) * random(0.85f, 1.15f), random(0.0f, 1.0f), 0.16f);
        }
    }
    std::vector<glm::u8vec4> result(N * N);
    for (int i = 0; i < N * N; ++i) result[i] = glm::u8vec4(glm::clamp(image[i], 0.0f, 1.0f) * 255.0f + 0.5f);
    return result;
}

// ---------------------------------------------------------------------------------------------

void TreeModels::createFoliage(){
    glActiveTexture(GL_TEXTURE0 + FOLIAGE_UNIT);
    glGenTextures(1, &foliage);
    glBindTexture(GL_TEXTURE_2D_ARRAY, foliage);
    int levels = 1;
    while (FOLIAGE >> levels) ++levels;
    glTexStorage3D(GL_TEXTURE_2D_ARRAY, levels, GL_RGBA8, FOLIAGE, FOLIAGE, KINDS);
    for (int kind = 0; kind < KINDS; ++kind){
        std::vector<glm::u8vec4> image = paintFoliage(kind);
        auto covered = [](const std::vector<glm::u8vec4>& v, float scale){
            size_t n = 0;
            for (const glm::u8vec4& p : v) n += p.a * scale > 115.0f;
            return (float)n / v.size();
        };
        const float wanted = covered(image, 1.0f);
        for (int level = 0, n = FOLIAGE; n > 0; ++level, n /= 2){
            // the smaller pictures would get more and more holes, or none at all
            float scale = 1.0f;
            if (level){
                float lo = 0.2f, hi = 6.0f;
                for (int i = 0; i < 14; ++i){
                    scale = 0.5f * (lo + hi);
                    (covered(image, scale) < wanted ? lo : hi) = scale;
                }
            }
            std::vector<glm::u8vec4> scaled = image;
            for (glm::u8vec4& p : scaled) p.a = (glm::u8)std::min(p.a * scale, 255.0f);
            glTexSubImage3D(GL_TEXTURE_2D_ARRAY, level, 0, 0, kind, n, n, 1, GL_RGBA, GL_UNSIGNED_BYTE, scaled.data());
            if (n == 1) break;
            std::vector<glm::u8vec4> half(n * n / 4);
            for (int y = 0; y < n / 2; ++y)
                for (int x = 0; x < n / 2; ++x){
                    glm::vec4 sum(0.0f), color(0.0f);
                    for (int k = 0; k < 4; ++k){
                        const glm::vec4 p(image[(2 * y + k / 2) * n + 2 * x + k % 2]);
                        sum += p;
                        color += p * (p.a + 1.0f);
                    }
                    color /= sum.a + 4.0f;
                    half[y * n / 2 + x] = glm::u8vec4(color.r, color.g, 0.0f, sum.a / 4.0f);
                }
            image = half;
        }
    }
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glActiveTexture(GL_TEXTURE0);
}

// The pictures of the first kind are at the bottom, every row is seen from higher up
void TreeModels::takePictures(){
    const int W = TURNS * PICTURE, H = KINDS * HEIGHTS * PICTURE;
    Shader shader("shaders/tree_picture_v.glsl", "shaders/tree_picture_f.glsl");

    // twice as large first, for smooth edges
    GLuint large[2], depth, targets[2];
    glGenFramebuffers(2, targets);
    glGenTextures(2, large);
    glGenTextures(2, pictures);
    glGenRenderbuffers(1, &depth);
    glActiveTexture(GL_TEXTURE0 + PICTURE_UNIT);
    const GLenum both[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    for (int i = 0; i < 2; ++i){
        const int scale = 2 - i;
        glBindFramebuffer(GL_FRAMEBUFFER, targets[i]);
        for (int k = 0; k < 2; ++k){
            const GLuint texture = i ? pictures[k] : large[k];
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexStorage2D(GL_TEXTURE_2D, i ? 5 : 1, GL_RGBA8, W * scale, H * scale);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, i ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glFramebufferTexture2D(GL_FRAMEBUFFER, both[k], GL_TEXTURE_2D, texture, 0);
        }
        glDrawBuffers(2, both);
        if (i) continue;
        glBindRenderbuffer(GL_RENDERBUFFER, depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, W * scale, H * scale);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            std::cerr << "ERROR::FRAMEBUFFER:: Tree picture framebuffer is not complete!" << std::endl;
    }

    GLint viewport[4];
    GLfloat clear[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    glGetFloatv(GL_COLOR_CLEAR_VALUE, clear);
    const GLboolean blend = glIsEnabled(GL_BLEND);
    glDisable(GL_BLEND);
    glDisable(GL_CLIP_DISTANCE0);
    glEnable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, targets[0]);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glBindVertexArray(VAO);
    shader.use();
    shader.setInt("foliage", FOLIAGE_UNIT);
    for (int kind = 0; kind < KINDS; ++kind){
        const float reach = REACH * WIDTH[kind];
        shader.setInt("kind", kind);
        for (int row = 0; row < HEIGHTS; ++row){
            const float up = glm::radians(STEP * row), high = 0.5f * std::cos(up) + reach * std::sin(up); // like in tree_v.glsl
            for (int i = 0; i < TURNS; ++i){
                const glm::vec3 toCamera = around(glm::two_pi<float>() * i / TURNS) * std::cos(up) + UP * std::sin(up), middle = UP * 0.5f;
                const glm::mat4 view = glm::ortho(-reach, reach, -high, high, 0.1f, 4.0f) * glm::lookAt(middle + toCamera * 2.0f, middle, UP);
                shader.setMatrix("view", glm::scale(view, glm::vec3(WIDTH[kind], 1.0f, WIDTH[kind])));
                shader.setVec3("toCamera", toCamera);
                glViewport(2 * i * PICTURE, 2 * (kind * HEIGHTS + row) * PICTURE, 2 * PICTURE, 2 * PICTURE);
                glDrawArrays(GL_TRIANGLES, first[kind], count[kind]);
            }
        }
    }
    glBindVertexArray(0);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, targets[0]);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, targets[1]);
    for (int k = 0; k < 2; ++k){
        glReadBuffer(both[k]);
        glDrawBuffers(1, &both[k]);
        if (k){ // the second one needs the first place
            glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, pictures[1], 0);
            glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, 0, 0);
            glDrawBuffer(GL_COLOR_ATTACHMENT0);
        }
        glBlitFramebuffer(0, 0, 2 * W, 2 * H, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_LINEAR);
        glBindTexture(GL_TEXTURE_2D, pictures[k]);
        glGenerateMipmap(GL_TEXTURE_2D);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(2, targets);
    glDeleteTextures(2, large);
    glDeleteRenderbuffers(1, &depth);
    glActiveTexture(GL_TEXTURE0);
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    glClearColor(clear[0], clear[1], clear[2], clear[3]);
    if (blend) glEnable(GL_BLEND);
}

void TreeModels::create(){
    std::vector<Vertex> all;
    for (int kind = 0; kind < KINDS; ++kind){
        const std::vector<Vertex> mesh = build(kind);
        first[kind] = (int)all.size();
        count[kind] = (int)mesh.size();
        all.insert(all.end(), mesh.begin(), mesh.end());
    }
    pictureFirst = (int)all.size();
    for (glm::vec2 p : {glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, -1), glm::vec2(1, 1), glm::vec2(-1, 1)})
        all.push_back({glm::vec3(p, 0.0f), UP, 1.0f, glm::vec3(0.0f)});

    glGenBuffers(1, &buffer);
    glGenVertexArrays(1, &VAO);
    glBindVertexArray(VAO);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBufferData(GL_ARRAY_BUFFER, all.size() * sizeof(Vertex), all.data(), GL_STATIC_DRAW);
    bindAttributes();
    glBindVertexArray(0);
    createFoliage();
    takePictures();
}

void TreeModels::bindAttributes() const{
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    auto attribute = [](int index, int size, size_t offset){
        glEnableVertexAttribArray(index);
        glVertexAttribPointer(index, size, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offset);
    };
    attribute(0, 3, offsetof(Vertex, position));
    attribute(1, 4, offsetof(Vertex, normal)); // and the light
    attribute(7, 3, offsetof(Vertex, look));
}

void TreeModels::bind(Shader& shader) const{
    glActiveTexture(GL_TEXTURE0 + FOLIAGE_UNIT);
    glBindTexture(GL_TEXTURE_2D_ARRAY, foliage);
    for (int k = 0; k < 2; ++k){
        glActiveTexture(GL_TEXTURE0 + PICTURE_UNIT + k);
        glBindTexture(GL_TEXTURE_2D, pictures[k]);
    }
    glActiveTexture(GL_TEXTURE0);
    shader.setInt("foliage", FOLIAGE_UNIT);
    shader.setInt("pictureNormal", PICTURE_UNIT);
    shader.setInt("pictureLook", PICTURE_UNIT + 1);
}
