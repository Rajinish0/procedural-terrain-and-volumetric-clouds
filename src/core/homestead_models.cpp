#include "homestead_models.h"
#include "engine_consts.h"
#include "homestead.h"
#include "villages.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <random>

using namespace HomesteadModels;

namespace {
    using V = glm::vec3;
    using glm::vec2;

    const V WEATHERED(0.200f, 0.172f, 0.140f), BROWN(0.150f, 0.098f, 0.058f), DARK(0.060f, 0.044f, 0.032f), PALE(0.285f, 0.245f, 0.190f),
            SAILCLOTH(0.50f, 0.46f, 0.38f), ROPE(0.21f, 0.165f, 0.10f), RUST(0.105f, 0.055f, 0.032f), HAY_COLOR(0.34f, 0.26f, 0.105f),
            STONES(0.21f, 0.20f, 0.185f), WARM(1.0f, 0.60f, 0.28f), GRASS(0.085f, 0.120f, 0.038f);

    float ground(vec2 p){ return Village::height(p); }

    struct Dice{
        std::mt19937 generator;
        float operator()(float from, float to){ return from + (to - from) * (float)(generator() >> 8) / 16777216.0f; } // the same with every compiler
    };

    V vary(V color, Dice& dice, float much = 0.25f){ return color * dice(1.0f - much, 1.0f + much); }

    // a bar with a rectangular profile. side: the direction of its width
    void bar(ShapeMesh& m, V a, V b, V side, float wide, float high, V color, float material = WOOD){
        const V axis = glm::normalize(b - a), x = glm::normalize(side - axis * glm::dot(side, axis)), y = glm::cross(x, axis);
        auto p = [&](V end, float s, float t){ return end + x * (0.5f * wide * s) + y * (0.5f * high * t); };
        const float s[] = {-1, 1, 1, -1}, t[] = {-1, -1, 1, 1};
        for (int i = 0; i < 4; ++i){
            const int j = (i + 1) % 4;
            m.quad(p(a, s[i], t[i]), p(a, s[j], t[j]), p(b, s[j], t[j]), p(b, s[i], t[i]), color, material);
        }
        for (V end : {a, b}) m.quad(p(end, -1, -1), p(end, 1, -1), p(end, 1, 1), p(end, -1, 1), color, material);
    }

    // a tube with closed ends
    void log(ShapeMesh& m, V a, V b, float r0, float r1, V color, V ends, float material = WOOD, int sides = 7){
        m.tube(a, b, r0, r1, color, material, sides);
        const V axis = glm::normalize(b - a), x = glm::normalize(glm::cross(axis, std::fabs(axis.y) > 0.9f ? X_AXIS : Y_AXIS)), y = glm::cross(axis, x);
        for (int e = 0; e < 2; ++e) for (int i = 0; i < sides; ++i){
            auto p = [&](int k){ const float t = glm::two_pi<float>() * k / sides; return (e ? b : a) + (x * std::cos(t) + y * std::sin(t)) * (e ? r1 : r0); };
            m.triangle(e ? b : a, p(i), p(i + 1), ends, material);
        }
    }

    void append(ShapeMesh& to, const ShapeMesh& part, const glm::mat4& where){
        const glm::mat3 turn(where);
        for (ShapeMesh::Vertex v : part.getVertices()){
            v.position = V(where * glm::vec4(v.position, 1.0f));
            v.normal = glm::normalize(turn * v.normal);
            to.add(v);
        }
    }

    // forwards is -z there, right +x
    glm::mat4 standing(V position, vec2 forwards, float pitch, float roll){
        const float yaw = std::atan2(-forwards.x, -forwards.y);
        return glm::translate(glm::mat4(1.0f), position) * glm::rotate(glm::mat4(1.0f), yaw, Y_AXIS)
             * glm::rotate(glm::mat4(1.0f), pitch, X_AXIS) * glm::rotate(glm::mat4(1.0f), roll, Z_AXIS);
    }

    // ------------------------------------------------------------------------- the ship

    // t goes from the stern (0) to the bow (1), v from the keel (0) to the rail (1)
    const float LENGTH = 17.0f;
    float widthAt(float t){ return 2.45f * (1.0f - std::pow(std::max((t - 0.55f) / 0.45f, 0.0f), 2.4f)) * glm::mix(0.70f, 1.0f, glm::smoothstep(0.0f, 0.4f, t)); }
    float keelAt(float t){ return -1.75f * (1.0f - 0.55f * std::pow(t, 8.0f)); }
    float railAt(float t){ return 1.45f + 1.10f * t * t * t + 0.55f * (1.0f - t) * (1.0f - t); }
    float alongAt(float t, float y){ return LENGTH * (0.5f - t) - 1.3f * std::pow(t, 7.0f) * (y + 0.4f) * 0.5f; }
    V hullAt(float t, float v, float side, float inwards = 0.0f){
        const float a = v * glm::half_pi<float>(), up = std::pow(1.0f - std::cos(a), 0.85f), y = glm::mix(keelAt(t), railAt(t), up);
        const float x = std::max(widthAt(t) * std::pow(std::sin(a), glm::mix(0.55f, 1.1f, t * t)) - inwards, 0.0f);
        return {side * x, y + inwards * (1.0f - up) * 0.7f, alongAt(t, y)};
    }

    const float DECK_BELOW = 0.72f; // the rail
    // The storm broke it in two. How much is left of the planks there, 0..1
    float whole(float t){ return glm::smoothstep(0.045f, 0.125f, std::fabs(t - 0.40f)); }

    void hull(ShapeMesh& m, float from, float to, Dice& dice){
        const int ROWS = 12;
        for (float side : {-1.0f, 1.0f}) for (int row = 0; row < ROWS; ++row){
            const float v0 = (row + 0.04f) / ROWS, v1 = (row + 0.97f) / ROWS;
            const float worn = dice(0.0f, 1.0f);
            float t = std::max(from - dice(0.0f, 0.05f), 0.0f);
            while (t < to){
                const float end = std::min(t + dice(0.12f, 0.26f), to), out = dice(0.0f, 0.022f), chance = whole(0.5f * (t + end));
                const bool gone = dice(0.0f, 1.0f) > 0.96f * chance;
                // dark paint above, a pale line below the rail, and bare wood where the water was
                const V paint = row == ROWS - 1 ? V(0.36f, 0.34f, 0.29f) : V(0.052f, 0.068f, 0.078f);
                const V color = vary(glm::mix(WEATHERED, paint, row >= 6 ? 0.62f + 0.22f * worn + dice(-0.12f, 0.12f) : 0.0f), dice, 0.10f);
                if (!gone){
                    const int parts = 4;
                    for (int i = 0; i < parts; ++i){
                        const float a = glm::mix(t, end, (float)i / parts), b = glm::mix(t, end, (float)(i + 1) / parts);
                        m.quad(hullAt(a, v0, side, -out), hullAt(b, v0, side, -out), hullAt(b, v1, side, -out), hullAt(a, v1, side, -out), color, WOOD);
                        m.quad(hullAt(a, v0, side, 0.07f), hullAt(b, v0, side, 0.07f), hullAt(b, v1, side, 0.07f), hullAt(a, v1, side, 0.07f), DARK, WOOD);
                    }
                    for (float e : {t, end}) m.quad(hullAt(e, v0, side, -out), hullAt(e, v1, side, -out), hullAt(e, v1, side, 0.07f), hullAt(e, v0, side, 0.07f), PALE, WOOD);
                }
                t = end + 0.0012f;
            }
        }
        // the ribs, some of them stand alone in the air
        for (float t = 0.03f; t < 0.97f; t += 0.05f){
            if (t < from - 0.03f || t > to + 0.03f) continue;
            const float left = whole(t) > 0.9f ? 1.0f : dice(0.62f, 1.03f);
            for (float side : {-1.0f, 1.0f}){
                const V color = vary(BROWN, dice) * 0.8f;
                for (int i = 0; i < 9; ++i){
                    const float a = left * i / 9, b = left * (i + 1) / 9;
                    bar(m, hullAt(t, a, side, 0.14f), hullAt(t, b, side, 0.14f), Z_AXIS, 0.15f, 0.13f, color);
                }
            }
        }
        // keel
        for (int i = 0; i < 12; ++i){
            const float a = glm::mix(from, to, i / 12.0f), b = glm::mix(from, to, (i + 1) / 12.0f);
            bar(m, {0, keelAt(a) - 0.08f, alongAt(a, keelAt(a))}, {0, keelAt(b) - 0.08f, alongAt(b, keelAt(b))}, X_AXIS, 0.22f, 0.32f, DARK);
        }
        // deck with a hatch in the middle, planks along the ship
        for (int lane = -8; lane <= 8; ++lane){
            const float x = lane * 0.29f;
            float t = from + dice(0.0f, 0.05f);
            while (t < to){
                const float end = std::min(t + dice(0.08f, 0.17f), to), middle = 0.5f * (t + end);
                auto p = [&](float s){ const float y = railAt(s) - DECK_BELOW; return V(x, y, alongAt(s, y)); };
                const bool hatch = std::fabs(middle - 0.56f) < 0.055f && std::abs(lane) < 4;
                const bool room = std::fabs(x) + 0.12f < std::min(hullAt(t, 0.86f, 1).x, hullAt(end, 0.86f, 1).x) - 0.06f;
                if (room && !hatch && dice(0.0f, 1.0f) < 0.93f * whole(middle)) bar(m, p(t), p(end - 0.001f), X_AXIS, 0.275f, 0.06f, vary(PALE, dice, 0.22f));
                t = end;
            }
        }
        // the beams below it, and the rail on top
        for (float t = from + 0.03f; t < to - 0.06f; t += 0.075f){
            const float y = railAt(t) - DECK_BELOW - 0.12f, w = hullAt(t, 0.84f, 1).x - 0.1f;
            bar(m, {-w, y, alongAt(t, y)}, {w, y, alongAt(t, y)}, Z_AXIS, 0.14f, 0.16f, vary(BROWN, dice));
        }
        for (float side : {-1.0f, 1.0f}) for (float t = from; t < to - 0.01f; t += 0.047f){
            if (dice(0.0f, 1.0f) > 0.95f * whole(t + 0.02f)) continue;
            const float e = std::min(t + 0.047f, to);
            bar(m, hullAt(t, 1, side) + Y_AXIS * 0.03f, hullAt(e, 1, side) + Y_AXIS * 0.03f, X_AXIS, 0.24f, 0.07f, vary(BROWN, dice, 0.12f));
        }
    }

    // a piece of a sail that hangs from a line and is torn at the end
    void tornSail(ShapeMesh& m, V a, V b, V down, V out, float longest, Dice& dice){
        const int N = 15, ROWS = 7;
        std::vector<float> longs(N + 1);
        for (float& l : longs) l = longest * dice(0.35f, 1.0f);
        auto at = [&](int i, int j){
            const float u = (float)i / N, w = (float)j / ROWS;
            return glm::mix(a, b, u) + down * (w * longs[i]) + out * (0.45f * w * std::sin(u * 7.0f + 2.0f * w) + 0.35f * w * w);
        };
        for (int i = 0; i < N; ++i){
            if (i % 5 == 4 && dice(0.0f, 1.0f) < 0.7f) continue; // a rip
            for (int j = 0; j < ROWS; ++j) m.quad(at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1), vary(SAILCLOTH, dice, 0.05f), CANVAS);
        }
    }

    void barrel(ShapeMesh& m, V at, V axis, Dice& dice){
        const V a = at - axis * 0.42f, b = at + axis * 0.42f, color = vary(BROWN, dice) * 1.2f;
        log(m, a, at, 0.24f, 0.31f, color, color * 0.7f, WOOD, 12);
        log(m, at, b, 0.31f, 0.24f, color, color * 0.7f, WOOD, 12);
        for (float h : {-0.36f, -0.17f, 0.17f, 0.36f}){
            const float r = glm::mix(0.32f, 0.255f, std::fabs(h) / 0.42f);
            m.tube(at + axis * (h - 0.025f), at + axis * (h + 0.025f), r, r, RUST, IRON, 12);
        }
    }

    void crate(ShapeMesh& m, const glm::mat4& where, float size, bool open, Dice& dice){
        ShapeMesh c;
        const float s = 0.5f * size;
        c.box({-s * 0.94f, -s * 0.94f, -s * 0.94f}, {s * 0.94f, open ? s * 0.2f : s * 0.94f, s * 0.94f}, DARK, WOOD);
        for (int axis = 0; axis < 3; ++axis) for (float side : {-1.0f, 1.0f}){
            if (open && axis == 1 && side > 0) continue;
            V n(0.0f), u(0.0f), w(0.0f);
            n[axis] = side; u[(axis + 1) % 3] = 1.0f; w[(axis + 2) % 3] = 1.0f;
            for (int i = 0; i < 4; ++i) bar(c, n * s * 0.96f + u * s * (-0.75f + 0.5f * i) - w * s, n * s * 0.96f + u * s * (-0.75f + 0.5f * i) + w * s, u, s * 0.46f, 0.03f, vary(PALE, dice));
            for (float e : {-0.86f, 0.86f}) bar(c, n * s * 1.02f + w * s * e - u * s, n * s * 1.02f + w * s * e + u * s, w, s * 0.26f, 0.04f, vary(BROWN, dice) * 1.3f);
        }
        append(m, c, where);
    }

    void haystack(ShapeMesh& m, V middle, V along, float length, float wide, float high, Dice& dice){
        const V side = glm::normalize(glm::cross(along, Y_AXIS));
        const float phase = dice(0.0f, 6.0f);
        m.surface(18, 12, [&](float u, float v){
            const float a = v * glm::pi<float>(), end = std::sqrt(std::max(1.0f - std::pow(std::fabs(2.0f * u - 1.0f), 4.0f), 0.0f));
            const float lump = 1.0f + 0.09f * std::sin(u * 17.0f + phase + 3.0f * v) + 0.07f * std::sin(v * 13.0f + u * 9.0f + phase);
            V p = middle + along * ((u - 0.5f) * length) + side * (std::cos(a) * 0.5f * wide * end * lump);
            const float low = ground({p.x, p.z}) - 0.1f;
            p.y = low + std::pow(std::max(std::sin(a), 0.0f), 0.8f) * high * end * lump;
            return p;
        }, [&](float u, float v){ return HAY_COLOR * (0.85f + 0.3f * std::fabs(std::sin(u * 40.0f + v * 23.0f))); }, HAY);
    }
}

void HomesteadModels::buildWreck(ShapeMesh& mesh, V origin, Obstacles& obstacles){
    Dice dice{std::mt19937(11)};
    ShapeMesh all; // in the world

    // A part of the ship lies on the ground. sunk: how deep it is in the sand
    auto lay = [&](const ShapeMesh& part, vec2 at, vec2 forwards, float pitch, float roll, float sunk){
        glm::mat4 m = standing({at.x, 0.0f, at.y}, forwards, pitch, roll);
        float up = -1e9f;
        for (const ShapeMesh::Vertex& v : part.getVertices()){
            if (v.position.y > 0.0f) continue;
            const V p = V(m * glm::vec4(v.position, 1.0f));
            up = std::max(up, ground({p.x, p.z}) - p.y);
        }
        m = glm::translate(glm::mat4(1.0f), Y_AXIS * (up - sunk)) * m;
        append(all, part, m);
        return m;
    };
    auto block = [&](const glm::mat4& m, float from, float to, float radius){
        const V a = V(m * glm::vec4(0, 0, LENGTH * (0.5f - from), 1)), b = V(m * glm::vec4(0, 0, LENGTH * (0.5f - to), 1));
        obstacles.push_back({{a.x, a.z}, {b.x, b.z}, radius});
    };

    // --- the larger half: its bow is on the beach
    {
        ShapeMesh bow;
        hull(bow, 0.40f, 1.0f, dice);
        const float keel = keelAt(1.0f), top = railAt(1.0f);
        bar(bow, {0, keel - 0.1f, alongAt(1, keel)}, {0, top + 0.55f, alongAt(1, top) - 0.35f}, X_AXIS, 0.24f, 0.34f, BROWN);
        log(bow, {0, top - 0.25f, alongAt(1, top) + 1.6f}, {0.1f, top + 1.0f, alongAt(1, top) - 2.7f}, 0.15f, 0.10f, vary(BROWN, dice), PALE); // the bowsprit
        for (int i = 0; i < 5; ++i){ // and its splinters
            const V e(0.1f, top + 1.0f, alongAt(1, top) - 2.7f);
            bow.tube(e + V(dice(-0.05f, 0.05f), dice(-0.05f, 0.05f), 0), e + V(dice(-0.1f, 0.1f), dice(-0.02f, 0.15f), -dice(0.2f, 0.6f)), 0.03f, 0.004f, PALE, WOOD, 4);
        }
        // around the hatch
        const float y = railAt(0.56f) - DECK_BELOW + 0.12f, z0 = alongAt(0.505f, y), z1 = alongAt(0.615f, y);
        for (float s : {-1.05f, 1.05f}) bar(bow, {s, y, z0}, {s, y, z1}, X_AXIS, 0.1f, 0.3f, vary(BROWN, dice));
        for (float z : {z0, z1}) bar(bow, {-1.05f, y, z}, {1.05f, y, z}, Z_AXIS, 0.1f, 0.3f, vary(BROWN, dice));
        // the foremast still stands, with what is left of its sail
        const float mz = alongAt(0.74f, 1.0f), my = railAt(0.74f) - DECK_BELOW;
        const V foot(0, my - 1.0f, mz), head(0.15f, my + 9.4f, mz + 0.9f);
        auto mast = [&](float h){ return glm::mix(foot, head, (h + 1.0f) / 10.4f); };
        log(bow, foot, head, 0.17f, 0.10f, V(0.20f, 0.135f, 0.080f), PALE, WOOD, 9);
        const V yardA = mast(6.7f) + V(-2.9f, 0.55f, -0.2f), yardB = mast(6.7f) + V(2.7f, -0.75f, -0.2f);
        log(bow, yardA, yardB, 0.075f, 0.075f, BROWN, PALE);
        tornSail(bow, yardA + V(0.2f, -0.08f, 0), yardB + V(-0.2f, -0.05f, 0), {0.10f, -1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, 3.9f, dice);
        for (float s : {-1.0f, 1.0f}) for (int i = 0; i < 3; ++i){
            if (s > 0 && i == 1) continue;
            bow.tube(mast(7.9f), hullAt(0.66f + 0.035f * i, 1, s), 0.018f, 0.018f, ROPE, WOOD, 4);
        }
        bow.tube(mast(8.6f), {0.1f, top + 0.8f, alongAt(1, top) - 2.0f}, 0.018f, 0.018f, ROPE, WOOD, 4);
        // a torn rope
        for (int i = 0; i < 8; ++i){
            auto p = [&](int k){ const float t = k / 8.0f; return mast(7.9f) + V(1.4f * t + 0.12f * std::sin(t * 9.0f), -5.6f * t, 0.5f * std::sin(t * 2.0f)); };
            bow.tube(p(i), p(i + 1), 0.018f, 0.018f, ROPE, WOOD, 4);
        }
        // the main mast is broken off
        const float bz = alongAt(0.53f, 1.0f), by = railAt(0.53f) - DECK_BELOW;
        bow.tube({0, by - 1.0f, bz}, {0.05f, by + 1.5f, bz + 0.05f}, 0.20f, 0.19f, BROWN, WOOD, 9);
        for (int i = 0; i < 9; ++i){
            const float a = i * 0.7f;
            const V e(0.05f + 0.11f * std::cos(a), by + 1.45f, bz + 0.05f + 0.11f * std::sin(a));
            bow.tube(e, e + V(dice(-0.04f, 0.04f), dice(0.2f, 0.8f), dice(-0.04f, 0.04f)), 0.065f, 0.006f, PALE, WOOD, 4);
        }
        // the anchor winch
        log(bow, {-0.7f, railAt(0.88f) - DECK_BELOW + 0.4f, alongAt(0.88f, 1.5f)}, {0.7f, railAt(0.88f) - DECK_BELOW + 0.4f, alongAt(0.88f, 1.5f)}, 0.17f, 0.17f, BROWN, RUST);
        const glm::mat4 m = lay(bow, {134.0f, -337.5f}, glm::normalize(vec2(-0.72f, -0.70f)), 0.10f, -0.36f, 0.95f);
        block(m, 0.46f, 0.80f, 2.3f);
        block(m, 0.80f, 0.97f, 1.3f);
    }
    // --- the stern drifted a little and lies in the shallow water
    {
        ShapeMesh stern;
        hull(stern, 0.0f, 0.40f, dice);
        for (int i = 0; i < 9; ++i){ // the flat back
            const float v0 = 0.34f + 0.073f * i, v1 = v0 + 0.069f;
            const V a = hullAt(0, v0, -1), b = hullAt(0, v0, 1), c = hullAt(0, v1, 1), d = hullAt(0, v1, -1);
            if (i != 4) stern.quad(a, b, c, d, vary(glm::mix(WEATHERED, V(0.05f, 0.07f, 0.08f), i > 3 ? 0.7f : 0.1f), dice), WOOD);
        }
        const float rz = alongAt(0, 0);
        bar(stern, {0, keelAt(0) - 0.15f, rz + 0.45f}, {0, 0.9f, rz + 0.2f}, X_AXIS, 0.10f, 0.75f, BROWN); // the rudder
        // the cabin
        const float y = railAt(0.15f) - DECK_BELOW, z0 = alongAt(0.27f, y), z1 = alongAt(0.07f, y);
        for (int i = 0; i < 6; ++i) for (int s = 0; s < 4; ++s){
            const float h = y + 0.14f + 0.27f * i;
            const V c[] = {{-1.15f, h, z0}, {1.15f, h, z0}, {1.15f, h, z1}, {-1.15f, h, z1}};
            if (dice(0.0f, 1.0f) < 0.12f) continue;
            bar(stern, c[s], c[(s + 1) % 4], Y_AXIS, 0.26f, 0.06f, vary(V(0.36f, 0.33f, 0.27f), dice, 0.2f));
        }
        for (int i = 0; i < 10; ++i) if (i != 3 && i != 4 && i != 7){
            const float z = glm::mix(z0 - 0.15f, z1 + 0.15f, (i + 0.5f) / 10);
            bar(stern, {-1.3f, y + 1.74f, z}, {1.3f, y + 1.74f, z}, Z_AXIS, 0.35f, 0.06f, vary(BROWN, dice));
        }
        const glm::mat4 m = lay(stern, {135.9f, -327.1f}, glm::normalize(vec2(0.38f, -0.92f)), -0.05f, -0.30f, 0.9f);
        block(m, 0.02f, 0.36f, 2.4f);
    }

    // --- what the sea brought to the beach
    const vec2 mastFoot(129.6f, -325.6f), mastEnd(121.8f, -319.8f);
    auto onGround = [](vec2 p, float up){ return V(p.x, ground(p) + up, p.y); };
    log(all, onGround(mastFoot, 0.10f), onGround(mastEnd, 0.12f), 0.19f, 0.11f, V(0.20f, 0.135f, 0.080f), PALE, WOOD, 9);
    obstacles.push_back({mastFoot, mastEnd, 0.25f});
    {   // its sail lies next to it, half in the sand
        const vec2 along = glm::normalize(mastEnd - mastFoot), side(-along.y, along.x);
        auto cloth = [&](float u, float v){
            const float ragged = 1.0f - 0.22f * std::fabs(std::sin(u * 11.0f + 0.6f)) * v;
            const vec2 p = glm::mix(mastFoot, mastEnd, 0.18f + 0.72f * u) - side * (0.05f + 3.6f * v * ragged) + along * (0.3f * std::sin(v * 5.0f));
            const float folds = 0.045f * std::sin(u * 31.0f + 4.0f * v) * std::sin(v * 9.0f) + 0.05f * std::sin(u * 13.0f - v * 17.0f);
            return onGround(p, 0.06f + std::max(folds, -0.09f) + 0.22f * std::exp(-9.0f * v));
        };
        all.surface(30, 18, cloth, [&](float u, float v){ return SAILCLOTH * (0.80f + 0.25f * std::fabs(std::sin(u * 9.0f + v * 6.0f))); }, CANVAS);
    }
    const struct{ vec2 at; float turn; bool lies; } barrels[] = {{{126.6f, -329.0f}, 0.4f, true}, {{122.6f, -340.8f}, 1.9f, false}, {{135.4f, -347.4f}, 2.5f, true}, {{121.2f, -341.6f}, 0.9f, true}, {{125.4f, -312.6f}, 1.2f, true}};
    for (const auto& b : barrels){
        const V axis = b.lies ? glm::normalize(V(std::cos(b.turn), 0.10f, std::sin(b.turn))) : glm::normalize(V(0.05f, 1.0f, 0.08f));
        barrel(all, onGround(b.at, b.lies ? 0.20f : 0.36f), axis, dice);
        obstacles.push_back({b.at, b.at, 0.42f});
    }
    const struct{ vec2 at; float turn, size; bool open; } crates[] = {{{123.6f, -337.6f}, 0.5f, 0.95f, false}, {{122.3f, -337.0f}, 1.1f, 0.75f, true}, {{131.0f, -348.6f}, 0.2f, 0.85f, false}, {{129.8f, -330.6f}, 0.8f, 0.80f, true}};
    for (const auto& c : crates){
        const glm::mat4 m = glm::rotate(glm::rotate(glm::translate(glm::mat4(1.0f), onGround(c.at, 0.36f * c.size)), c.turn, Y_AXIS), 0.13f, Z_AXIS);
        crate(all, m, c.size, c.open, dice);
        obstacles.push_back({c.at, c.at, 0.62f * c.size});
    }
    haystack(all, onGround({120.0f, -335.6f}, 0.0f), glm::normalize(V(0.8f, 0, 0.6f)), 2.3f, 1.5f, 0.42f, dice); // food of the horses
    for (int i = 0; i < 34; ++i){ // planks along the line of the tide
        const float z = dice(-352.0f, -312.0f);
        float x = 142.0f;
        while (x > 100.0f && ground({x, z}) < 5.0f + (i % 3 ? 0.35f : 0.9f)) x -= 0.25f;
        const vec2 p(x - dice(0.0f, i % 3 ? 2.5f : 7.0f), z);
        const float a = dice(0.0f, 3.1f), l = dice(0.6f, 1.9f);
        const vec2 d = 0.5f * l * vec2(std::cos(a), std::sin(a));
        bar(all, onGround(p - d, 0.03f), onGround(p + d, 0.05f), Y_AXIS, 0.045f, dice(0.14f, 0.24f), vary(i % 4 ? WEATHERED : V(0.06f, 0.075f, 0.085f), dice, 0.3f));
    }
    append(mesh, all, glm::translate(glm::mat4(1.0f), -origin));
}

void HomesteadModels::buildPrints(ShapeMesh& mesh, V origin){
    Dice dice{std::mt19937(5)};
    // out of the water, over the beach and to the meadow behind it
    const vec2 trails[][4] = {{{129.4f, -316.4f}, {124.0f, -315.0f}, {115.0f, -315.0f}, {101.0f, -311.0f}},
                              {{127.5f, -313.5f}, {120.0f, -314.0f}, {112.0f, -310.0f}, {99.0f, -304.0f}},
                              {{139.4f, -347.5f}, {129.0f, -352.0f}, {115.0f, -343.0f}, {104.0f, -319.0f}},
                              {{139.6f, -351.0f}, {130.0f, -357.0f}, {116.0f, -352.0f}, {101.0f, -322.0f}},
                              {{132.8f, -328.6f}, {124.0f, -330.0f}, {112.0f, -327.0f}, {98.0f, -314.0f}}};
    for (const auto& c : trails){
        auto at = [&](float t){ const float s = 1.0f - t; return s*s*s * c[0] + 3.0f*s*s*t * c[1] + 3.0f*s*t*t * c[2] + t*t*t * c[3]; };
        float gone = 0.0f, next = 0.0f;
        int foot = 0;
        vec2 before = at(0.0f);
        for (int i = 1; i <= 600; ++i){
            const vec2 p = at(i / 600.0f), d = p - before;
            gone += glm::length(d);
            before = p;
            if (gone < next || glm::length(d) < 1e-5f) continue;
            const vec2 along = glm::normalize(d), side(-along.y, along.x);
            // the hind hoof steps next to the place where the front one was
            for (int k = 0; k < 2; ++k){
                const vec2 q = p + side * ((foot % 2 ? 0.17f : -0.17f) + dice(-0.04f, 0.04f)) + along * (k * 0.24f + dice(-0.05f, 0.05f));
                const float r = k ? 0.135f : 0.15f, turn = dice(-0.15f, 0.15f);
                const vec2 a = (along + side * turn) * r, b = vec2(-a.y, a.x);
                auto corner = [&](float u, float v){ const vec2 w = q + b * u + a * v; return V(w.x, ground(w) + 0.022f, w.y) - origin; };
                const V n = glm::normalize(glm::cross(corner(1, 1) - corner(-1, -1), corner(-1, 1) - corner(1, -1)));
                const float uv[][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
                for (const auto& e : uv) mesh.add({corner(e[0], e[1]), n.y < 0 ? -n : n, {e[0], e[1], 1.0f}, PRINT});
            }
            ++foot;
            next = gone + dice(0.72f, 0.88f);
        }
    }
}

// ------------------------------------------------------------------------- the home

void HomesteadModels::buildHome(ShapeMesh& mesh, V origin, Obstacles& obstacles, V& chimney){
    Dice dice{std::mt19937(3)};
    ShapeMesh all;
    auto onGround = [](vec2 p, float up){ return V(p.x, ground(p) + up, p.y); };

    // --- the fence: posts with three rails
    const std::vector<vec2>& corners = Homestead::fence();
    std::vector<vec2> posts;
    for (size_t i = 0; i + 1 < corners.size(); ++i){
        const int n = std::max((int)std::round(glm::distance(corners[i], corners[i + 1]) / 2.7f), 1);
        for (int k = 0; k < n; ++k) posts.push_back(glm::mix(corners[i], corners[i + 1], (float)k / n));
        obstacles.push_back({corners[i], corners[i + 1], 0.12f});
    }
    posts.push_back(corners.back());
    for (size_t i = 0; i < posts.size(); ++i){
        const V color = vary(WEATHERED, dice, 0.18f), lean(dice(-0.05f, 0.05f), 0.0f, dice(-0.05f, 0.05f));
        if (i > 0 && i + 1 < posts.size()) log(all, onGround(posts[i], -0.5f), onGround(posts[i], dice(1.32f, 1.48f)) + lean, 0.075f, 0.062f, color, PALE, WOOD, 7);
        if (i + 1 == posts.size()) break;
        const vec2 along = glm::normalize(posts[i + 1] - posts[i]), side(-along.y, along.x);
        for (float h : {0.42f, 0.80f, 1.17f}){
            // the one after the other, in front of the posts and behind them
            const V aside = V(side.x, 0.0f, side.y) * (i % 2 ? 0.095f : -0.095f), a = V(along.x, 0.0f, along.y);
            log(all, onGround(posts[i], h + dice(-0.04f, 0.04f)) + aside - a * 0.2f, onGround(posts[i + 1], h + dice(-0.04f, 0.04f)) + aside + a * 0.2f,
                0.052f, 0.042f, vary(WEATHERED, dice, 0.22f), PALE, WOOD, 6);
        }
    }

    // --- the gate, always open
    const vec2 g0 = corners.back(), g1 = corners.front(), across = glm::normalize(g1 - g0), in = glm::normalize(Homestead::INSIDE - Homestead::OUTSIDE);
    const float beam = std::max(ground(g0), ground(g1)) + 3.35f;
    for (vec2 p : {g0, g1}){
        log(all, onGround(p, -0.7f), {p.x, beam + 0.1f, p.y}, 0.145f, 0.125f, V(0.165f, 0.122f, 0.082f), PALE, WOOD, 9);
        obstacles.push_back({p, p, 0.2f});
        // a foot of stones
        for (int i = 0; i < 6; ++i) all.ball(onGround(p + 0.24f * vec2(std::cos(i * 1.05f), std::sin(i * 1.05f)), 0.04f), dice(0.11f, 0.17f), vary(STONES, dice), STONE);
    }
    const V OLD(0.165f, 0.122f, 0.082f), a3(across.x, 0, across.y), out3(-in.x, 0, -in.y);
    bar(all, V(g0.x, beam, g0.y) - a3 * 0.6f, V(g1.x, beam, g1.y) + a3 * 0.6f, Y_AXIS, 0.26f, 0.16f, OLD);
    for (vec2 p : {g0, g1}){
        const V top(p.x, beam - 0.1f, p.y), way = p == g0 ? a3 : -a3;
        bar(all, top - Y_AXIS * 0.75f, top + way * 0.75f, out3, 0.10f, 0.09f, OLD); // braces
        const vec2 hinge = p + in * 0.05f, leaf = glm::normalize(in * 0.94f - vec2(way.x, way.z) * 0.34f), end = hinge + leaf * 2.05f;
        for (float h : {0.32f, 0.62f, 0.92f, 1.22f}) bar(all, onGround(hinge, h), onGround(end, h), Y_AXIS, 0.11f, 0.04f, vary(WEATHERED, dice, 0.15f));
        bar(all, onGround(hinge, 0.32f), onGround(end, 1.22f), Y_AXIS, 0.10f, 0.05f, vary(WEATHERED, dice, 0.15f));
        for (vec2 q : {glm::mix(hinge, end, 0.04f), end}) bar(all, onGround(q, 0.20f), onGround(q, 1.36f), {leaf.x, 0, leaf.y}, 0.10f, 0.07f, vary(BROWN, dice));
        obstacles.push_back({hinge, end, 0.1f});
    }
    {   // the head of a horse, cut out of a board, stands on it
        static const vec2 head[] = {{-0.02f, -1.0f}, {0.10f, -0.70f}, {0.34f, -0.52f}, {0.62f, -0.10f}, {0.90f, 0.14f}, {0.92f, 0.34f}, {0.74f, 0.48f}, {0.52f, 0.38f}, {0.22f, 0.24f},
                                    {0.06f, 0.36f}, {0.14f, 0.62f}, {0.34f, 0.95f}, {-0.86f, 0.95f}, {-0.80f, 0.40f}, {-0.66f, -0.12f}, {-0.44f, -0.52f}, {-0.24f, -0.70f}, {-0.20f, -0.88f}};
        const int n = (int)std::size(head), SLICES = 40;
        const V middle = V(0.5f * (g0.x + g1.x), beam + 0.13f + 0.95f * 0.52f, 0.5f * (g0.y + g1.y));
        auto at = [&](float x, float y, float z){ return middle + a3 * (x * 0.52f) - Y_AXIS * (y * 0.52f) + out3 * z; };
        for (int s = 0; s < SLICES; ++s){
            const float y0 = glm::mix(-1.0f, 0.95f, (float)s / SLICES), y1 = glm::mix(-1.0f, 0.95f, (s + 1.0f) / SLICES), y = 0.5f * (y0 + y1);
            std::vector<float> x;
            for (int i = 0; i < n; ++i){
                const vec2 p = head[i], q = head[(i + 1) % n];
                if ((p.y > y) != (q.y > y)) x.push_back(p.x + (q.x - p.x) * (y - p.y) / (q.y - p.y));
            }
            std::sort(x.begin(), x.end());
            for (size_t i = 0; i + 1 < x.size(); i += 2){
                for (float z : {-0.03f, 0.03f}) all.quad(at(x[i], y0, z), at(x[i + 1], y0, z), at(x[i + 1], y1, z), at(x[i], y1, z), BROWN * 0.55f, WOOD);
                for (float e : {x[i], x[i + 1]}) all.quad(at(e, y0, -0.03f), at(e, y0, 0.03f), at(e, y1, 0.03f), at(e, y1, -0.03f), PALE, WOOD);
            }
        }
    }
    auto lantern = [&](V p){ // it hangs there
        all.tube(p, p - Y_AXIS * 0.12f, 0.01f, 0.01f, RUST, IRON, 4);
        all.box(p - V(0.075f, 0.36f, 0.075f), p - V(-0.075f, 0.14f, -0.075f), WARM, LAMP);
        for (float h : {0.13f, 0.37f}) all.box(p - V(0.10f, h + 0.02f, 0.10f), p - V(-0.10f, h - 0.02f, -0.10f), RUST, IRON);
        for (float x : {-0.08f, 0.08f}) for (float z : {-0.08f, 0.08f}) all.tube(p + V(x, -0.36f, z), p + V(x, -0.14f, z), 0.009f, 0.009f, RUST, IRON, 4);
    };
    for (vec2 p : {g0, g1}){
        const V q = V(p.x, beam - 0.55f, p.y);
        bar(all, q, q + out3 * 0.42f, a3, 0.05f, 0.05f, BROWN);
        lantern(q + out3 * 0.36f);
    }

    // --- an open stable: the wind comes from behind it
    {
        const vec2 c = Homestead::STABLE;
        const float W = 5.2f, D = 2.1f, floor = ground(c);
        auto p = [&](float x, float y, float z){ return V(c.x + x, floor + y, c.y + z); }; // open to +z
        for (int i = 0; i <= 3; ++i) for (float z : {-D, D}){
            const float x = -W + 2.0f * W * i / 3;
            log(all, {c.x + x, ground({c.x + x, c.y + z}) - 0.5f, c.y + z}, p(x, z > 0 ? 3.05f : 2.35f, z), 0.11f, 0.10f, vary(BROWN, dice), PALE, WOOD, 8);
            obstacles.push_back({{c.x + x, c.y + z}, {c.x + x, c.y + z}, 0.16f});
        }
        for (float z : {-D, D}) bar(all, p(-W - 0.3f, z > 0 ? 3.05f : 2.35f, z), p(W + 0.3f, z > 0 ? 3.05f : 2.35f, z), Y_AXIS, 0.18f, 0.14f, BROWN);
        for (int i = 0; i < 36; ++i){ // walls of standing boards
            const float x = glm::mix(-W, W, (i + 0.5f) / 36);
            bar(all, {c.x + x, ground({c.x + x, c.y - D}) - 0.2f, c.y - D - 0.12f}, p(x, 2.32f, -D - 0.12f), X_AXIS, 0.285f, 0.035f, vary(V(0.215f, 0.052f, 0.028f), dice, 0.28f));
        }
        for (float s : {-1.0f, 1.0f}) for (int i = 0; i < 14; ++i){
            const float z = glm::mix(-D, D, (i + 0.5f) / 14), x = s * (W + 0.12f);
            bar(all, {c.x + x, ground({c.x + x, c.y + z}) - 0.2f, c.y + z}, p(x, glm::mix(2.35f, 3.0f, (i + 0.5f) / 14), z), Z_AXIS, 0.285f, 0.035f, vary(V(0.215f, 0.052f, 0.028f), dice, 0.28f));
        }
        const V r0 = p(-W - 0.55f, 2.26f, -D - 0.75f), r1 = p(W + 0.55f, 2.26f, -D - 0.75f), r2 = p(W + 0.55f, 3.34f, D + 0.75f), r3 = p(-W - 0.55f, 3.34f, D + 0.75f), up = Y_AXIS * 0.17f;
        all.quad(r0, r1, r2, r3, DARK, WOOD);
        for (int i = 0; i < 8; ++i) for (int k = 0; k < 4; ++k){ // earth and grass on top
            auto q = [&](int x, int y){ return glm::mix(glm::mix(r0, r1, x / 8.0f), glm::mix(r3, r2, x / 8.0f), y / 4.0f) + up * (x % 8 && y % 4 ? 1.35f : 1.0f); };
            all.quad(q(i, k), q(i + 1, k), q(i + 1, k + 1), q(i, k + 1), GRASS, TURF);
        }
        const V edge[] = {r0, r1, r2, r3};
        for (int i = 0; i < 4; ++i) all.quad(edge[i], edge[(i + 1) % 4], edge[(i + 1) % 4] + up, edge[i] + up, DARK * 1.5f, WOOD);
        obstacles.push_back({{c.x - W, c.y - D - 0.1f}, {c.x + W, c.y - D - 0.1f}, 0.15f});
        for (float s : {-1.0f, 1.0f}) obstacles.push_back({{c.x + s * (W + 0.1f), c.y - D}, {c.x + s * (W + 0.1f), c.y + D}, 0.15f});
        haystack(all, onGround(c + vec2(-3.4f, -1.2f), 0.0f), X_AXIS, 3.0f, 1.7f, 1.05f, dice);
        obstacles.push_back({c + vec2(-4.4f, -1.2f), c + vec2(-2.4f, -1.2f), 0.6f});
        haystack(all, onGround(c + vec2(2.0f, -1.3f), 0.0f), X_AXIS, 2.6f, 1.2f, 0.5f, dice);
    }
    // --- hay in the middle, on poles to keep it dry, and water
    {
        const vec2 a(207.5f, -551.0f), b(213.0f, -548.0f);
        haystack(all, onGround(0.5f * (a + b), 0.0f), glm::normalize(V(b.x - a.x, 0, b.y - a.y)), 5.8f, 1.5f, 1.55f, dice);
        for (int i = 0; i < 4; ++i){ const vec2 q = glm::mix(a, b, i / 3.0f); log(all, onGround(q, -0.4f), onGround(q, 1.95f) + V(dice(-0.1f, 0.1f), 0, dice(-0.1f, 0.1f)), 0.05f, 0.04f, WEATHERED, PALE, WOOD, 6); }
        obstacles.push_back({a, b, 0.75f});

        const vec2 t(179.5f, -537.5f), d = glm::normalize(vec2(0.95f, 0.3f)), s(-d.y, d.x);
        const float y = ground(t) + 0.1f;
        auto q = [&](float u, float w, float h){ return V(t.x + d.x * u + s.x * w, y + h, t.y + d.y * u + s.y * w); };
        for (float w : {-0.36f, 0.36f}) bar(all, q(-1.5f, w, 0.32f), q(1.5f, w, 0.32f), Y_AXIS, 0.62f, 0.07f, BROWN);
        for (float u : {-1.46f, 1.46f}) bar(all, q(u, -0.36f, 0.32f), q(u, 0.36f, 0.32f), Y_AXIS, 0.62f, 0.07f, BROWN);
        for (float u : {-1.0f, 1.0f}) bar(all, q(u, -0.5f, -0.02f), q(u, 0.5f, -0.02f), Y_AXIS, 0.16f, 0.16f, DARK);
        all.quad(q(-1.45f, -0.35f, 0.54f), q(1.45f, -0.35f, 0.54f), q(1.45f, 0.35f, 0.54f), q(-1.45f, 0.35f, 0.54f), V(0.02f, 0.03f, 0.03f), WATER);
        obstacles.push_back({t - d * 1.3f, t + d * 1.3f, 0.45f});
    }

    // --- the cabin: logs, and grass on the roof. The door looks to the sea
    {
        ShapeMesh c;
        const float W = 2.9f, D = 2.2f, H = 2.35f, R = 0.13f, ridge = H + 1.55f;
        c.box({-W - 0.15f, -1.1f, -D - 0.15f}, {W + 0.15f, 0.12f, D + 0.15f}, STONES, STONE);
        c.box({-W + 0.05f, 0.1f, -D + 0.05f}, {W - 0.05f, H, D - 0.05f}, DARK, WOOD);
        const V tar(0.120f, 0.072f, 0.040f);
        for (int i = 0; i < 9; ++i){
            const float y = 0.12f + R + i * 0.256f;
            for (float s : {-1.0f, 1.0f}){
                log(c, {-W - 0.32f, y, s * D}, {W + 0.32f, y, s * D}, R, R, vary(tar, dice, 0.15f), PALE, WOOD, 8);
                log(c, {s * W, y + 0.12f, -D - 0.32f}, {s * W, y + 0.12f, D + 0.32f}, R, R, vary(tar, dice, 0.15f), PALE, WOOD, 8);
            }
        }
        for (float s : {-1.0f, 1.0f}) for (int i = 0; i < 16; ++i){ // the gables, standing boards
            const float z = glm::mix(-D, D, (i + 0.5f) / 16), top = H + 0.1f + (ridge - H - 0.1f) * (1.0f - std::fabs(z) / D);
            bar(c, {s * (W + 0.02f), H - 0.05f, z}, {s * (W + 0.02f), top, z}, Z_AXIS, 0.268f, 0.05f, vary(tar, dice, 0.2f) * 1.2f);
        }
        const float ex = W + 0.55f, ez = D + 0.65f, low = H - 0.28f;
        for (float s : {-1.0f, 1.0f}){
            const V a(-ex, low, s * ez), b(ex, low, s * ez), e(ex, ridge + 0.12f, 0), f(-ex, ridge + 0.12f, 0), up(0, 0.20f, s * 0.06f);
            c.quad(a, b, e, f, DARK, WOOD);
            for (int i = 0; i < 6; ++i) for (int k = 0; k < 3; ++k){
                auto q = [&](int x, int y){ return glm::mix(glm::mix(a, b, x / 6.0f), glm::mix(f, e, x / 6.0f), y / 3.0f) + up * (x % 6 && y % 3 ? 1.4f : 1.0f); };
                c.quad(q(i, k), q(i + 1, k), q(i + 1, k + 1), q(i, k + 1), GRASS, TURF);
            }
            bar(c, a + V(0, 0.12f, 0), b + V(0, 0.12f, 0), Y_AXIS, 0.26f, 0.06f, vary(BROWN, dice));
            for (float x : {-ex, ex}) bar(c, V(x, low + 0.10f, s * ez), V(x, ridge + 0.24f, 0), Y_AXIS, 0.26f, 0.05f, vary(BROWN, dice));
        }
        // door, windows and what stands in front of it
        const float f = D + R;
        c.box({-0.50f, 0.12f, f - 0.04f}, {0.50f, 2.05f, f + 0.03f}, V(0.045f, 0.105f, 0.100f), WOOD);
        for (float x : {-0.55f, 0.55f}) c.box({x - 0.06f, 0.12f, f - 0.05f}, {x + 0.06f, 2.12f, f + 0.07f}, PALE * 1.3f, WOOD);
        c.box({-0.61f, 2.05f, f - 0.05f}, {0.61f, 2.17f, f + 0.07f}, PALE * 1.3f, WOOD);
        c.box({-0.75f, -0.6f, f}, {0.75f, 0.10f, f + 0.85f}, STONES * 0.9f, STONE);
        auto window = [&](V m, V x){
            const V z = glm::cross(x, Y_AXIS);
            c.quad(m - x * 0.42f - Y_AXIS * 0.42f, m + x * 0.42f - Y_AXIS * 0.42f, m + x * 0.42f + Y_AXIS * 0.42f, m - x * 0.42f + Y_AXIS * 0.42f, WARM, GLASS);
            for (float s : {-0.45f, 0.0f, 0.45f}){
                bar(c, m + x * s - Y_AXIS * 0.5f, m + x * s + Y_AXIS * 0.5f, x, s == 0.0f ? 0.04f : 0.10f, 0.07f, PALE * 1.3f);
                bar(c, m + Y_AXIS * s - x * 0.5f, m + Y_AXIS * s + x * 0.5f, z, 0.07f, s == 0.0f ? 0.04f : 0.10f, PALE * 1.3f);
            }
        };
        window({-1.75f, 1.35f, f + 0.03f}, X_AXIS);
        window({1.75f, 1.35f, f + 0.03f}, X_AXIS);
        window({W + R + 0.03f, 1.45f, 0.3f}, -Z_AXIS);
        bar(c, {1.0f, 0.46f, f + 0.42f}, {2.6f, 0.46f, f + 0.42f}, Y_AXIS, 0.06f, 0.36f, WEATHERED); // a bench
        for (float x : {1.2f, 2.4f}) bar(c, {x, -0.4f, f + 0.42f}, {x, 0.44f, f + 0.42f}, X_AXIS, 0.08f, 0.30f, WEATHERED);
        // the chimney, and wood for the stove
        c.box({-1.75f, H, -1.05f}, {-1.05f, ridge + 0.95f, -0.35f}, STONES * 0.9f, STONE);
        c.box({-1.82f, ridge + 0.90f, -1.12f}, {-0.98f, ridge + 1.05f, -0.28f}, STONES, STONE);
        for (int row = 0; row < 5; ++row) for (int i = 0; i < 9 - row % 2; ++i){
            const float z = -1.35f + 0.24f * i + 0.12f * (row % 2), y = -0.05f + 0.21f * row;
            log(c, {-W - 0.95f, y, z}, {-W - 0.40f, y, z}, 0.115f, 0.115f, vary(BROWN, dice), vary(PALE, dice), WOOD, 7);
        }
        const vec2 at = Homestead::CABIN, front = glm::normalize(vec2(0.80f, 0.60f));
        const float floor = ground(at) + 0.12f, yaw = std::atan2(front.x, front.y);
        const glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), {at.x, floor, at.y}), yaw, Y_AXIS);
        append(all, c, m);
        lantern(V(m * glm::vec4(-0.85f, 2.35f, f + 0.30f, 1.0f)));
        chimney = V(m * glm::vec4(-1.40f, ridge + 1.15f, -0.70f, 1.0f));
        const vec2 side(front.y, -front.x);
        for (float s : {-0.9f, 0.9f}) obstacles.push_back({at + front * s - side * 1.75f, at + front * s + side * 1.75f, 1.45f});
        obstacles.push_back({at - side * 3.6f - front * 1.2f, at - side * 3.6f + front * 0.6f, 0.4f});
        obstacles.push_back({at + side * 1.1f + front * 2.75f, at + side * 2.5f + front * 2.75f, 0.25f});
    }
    append(mesh, all, glm::translate(glm::mat4(1.0f), -origin));
}

void HomesteadModels::buildHorseshoe(ShapeMesh& mesh){
    const float R = 0.105f;
    auto at = [&](float t, float r){ return V(r * std::sin(t) * 0.92f, -R + r * std::cos(t) * 1.08f, 0.0f); }; // open at the bottom
    const int N = 14;
    for (int i = 0; i < N; ++i){
        const float a = glm::mix(-2.55f, 2.55f, (float)i / N), b = glm::mix(-2.55f, 2.55f, (i + 1.0f) / N);
        const V z(0, 0, 0.018f), color(0.24f, 0.23f, 0.22f);
        mesh.quad(at(a, R + 0.02f) + z, at(b, R + 0.02f) + z, at(b, R - 0.02f) + z, at(a, R - 0.02f) + z, color, IRON);
        mesh.quad(at(a, R + 0.02f), at(b, R + 0.02f), at(b, R + 0.02f) + z, at(a, R + 0.02f) + z, color, IRON);
        mesh.quad(at(a, R - 0.02f), at(b, R - 0.02f), at(b, R - 0.02f) + z, at(a, R - 0.02f) + z, color, IRON);
    }
}
