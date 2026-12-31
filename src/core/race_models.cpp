#include "race_models.h"
#include "buggy.h"
#include "engine_consts.h"
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>

using V = glm::vec3;
using glm::vec2;

namespace {
    // a flat disc that looks to n
    void disc(ShapeMesh& m, V center, V n, float r, V color, float material, int sides = 16){
        n = glm::normalize(n);
        const V x = glm::normalize(glm::cross(n, std::fabs(n.y) > 0.9f ? X_AXIS : Y_AXIS)), y = glm::cross(n, x);
        for (int i = 0; i < sides; ++i){
            const float a = glm::two_pi<float>() * i / sides, b = glm::two_pi<float>() * (i + 1) / sides;
            m.triangle(center, center + (x * std::cos(a) + y * std::sin(a)) * r, center + (x * std::cos(b) + y * std::sin(b)) * r, color, material);
        }
    }

    using namespace RaceModels;
    const V BLACK(0.026f, 0.026f, 0.027f), DARK(0.055f, 0.057f, 0.062f);

    // A tire for mud: thick, with deep lugs that go on over its shoulders. rim: where it ends
    void buildTire(ShapeMesh& m, float width, float rim){
        const float R = Buggy::RADIUS - 0.050f, h = 0.5f * width, full = glm::two_pi<float>();
        m.surface(32, 14, [&](float u, float v){
            const float t = u * full, a = (v - 0.5f) * 2.0f, side = std::pow(std::fabs(a), 3.0f);
            const float x = h * std::sin(a * 1.75f) / std::sin(1.25f) * 0.95f, r = glm::mix(R, rim, side);
            return V(x, r * std::cos(t), r * std::sin(t));
        }, [](float, float){ return BLACK; }, RUBBER);
        const int LUGS = 15;
        for (int i = 0; i < LUGS; ++i) for (float s : {-1.0f, 1.0f}){
            const float t = full * (i + (s > 0.0f ? 0.5f : 0.0f)) / LUGS;
            const V out(0.0f, std::cos(t), std::sin(t)), along(0.0f, -std::sin(t), std::cos(t));
            // from the middle over the shoulder down the side: x, height, half its length, forwards
            struct Cut{ float x, r, half, ahead; };
            const float top = Buggy::RADIUS;
            const bool longer = i % 2;
            const Cut cuts[] = {{-0.02f * h, top, 0.024f, 0.050f}, {0.42f * h, top, 0.032f, 0.022f}, {0.86f * h, top - 0.014f, 0.038f, 0.0f},
                                {1.07f * h, top - 0.060f, 0.040f, 0.0f}, {1.10f * h, top - (longer ? 0.150f : 0.110f), 0.030f, 0.0f}};
            auto at = [&](const Cut& c, float k, bool bottom){
                const float deep = 0.065f, x = c.x - (bottom && c.x > h ? deep : 0.0f), r = c.r - (bottom && c.x <= h ? deep : 0.0f);
                return V(s * x, 0.0f, 0.0f) + out * r + along * (c.ahead + k * c.half * (bottom ? 1.25f : 1.0f));
            };
            auto face = [&](V a, V b, V c, V d, V color){ if (s > 0.0f) m.quad(a, b, c, d, color, RUBBER); else m.quad(d, c, b, a, color, RUBBER); };
            for (int k = 0; k < 4; ++k){
                const Cut &a = cuts[k], &b = cuts[k + 1];
                face(at(a, 1, false), at(b, 1, false), at(b, -1, false), at(a, -1, false), BLACK * 1.5f);
                face(at(a, 1, true), at(b, 1, true), at(b, 1, false), at(a, 1, false), BLACK);
                face(at(a, -1, false), at(b, -1, false), at(b, -1, true), at(a, -1, true), BLACK);
            }
            face(at(cuts[4], 1, false), at(cuts[4], 1, true), at(cuts[4], -1, true), at(cuts[4], -1, false), BLACK);
            face(at(cuts[0], 1, true), at(cuts[0], 1, false), at(cuts[0], -1, false), at(cuts[0], -1, true), BLACK);
        }
        // closed behind the rim
        for (float s : {-1.0f, 1.0f}) disc(m, {s * 0.30f * h, 0.0f, 0.0f}, {s, 0.0f, 0.0f}, rim * 1.05f, DARK * 0.5f, RUBBER, 20);
    }
}

/*
The parts of the car: the word BUGY, the number of materials and for each a color and the Material. Then the
body, the steering wheel, the rim of a front and of a back wheel: the number of corners, and for each its
position (three shorts, 1/8192 m), normal (three signed bytes) and material (one byte), three make a triangle.
*/
bool RaceModels::buildCar(Car& car, const std::string& directory){
    std::ifstream file(directory + "/buggy.mesh", std::ios::binary);
    char magic[4] = {};
    std::uint32_t count = 0;
    file.read(magic, 4);
    file.read((char*)&count, 4);
    if (!file || std::memcmp(magic, "BUGY", 4) != 0 || count == 0 || count > 256) return false;
    std::vector<glm::vec4> materials(count);
    file.read((char*)materials.data(), count * sizeof(glm::vec4));
    for (ShapeMesh* part : {&car.body, &car.steering, &car.front, &car.back}){
        file.read((char*)&count, 4);
        if (!file || count > 1000000) return false;
        struct Corner{ std::int16_t p[3]; std::int8_t n[3]; std::uint8_t material; };
        static_assert(sizeof(Corner) == 10);
        std::vector<Corner> corners(count);
        file.read((char*)corners.data(), count * sizeof(Corner));
        if (!file) return false;
        for (const Corner& c : corners){
            if (c.material >= materials.size()) return false;
            const glm::vec4& m = materials[c.material];
            part->add({V(c.p[0], c.p[1], c.p[2]) / 8192.0f, glm::normalize(V(c.n[0], c.n[1], c.n[2]) + V(0.0f, 1e-4f, 0.0f)), V(m), m.w});
        }
    }
    buildTire(car.front, 0.27f, 0.225f);
    buildTire(car.back, 0.37f, 0.232f);
    // what carries the wheels, they are further apart than in the original
    const float y = Buggy::MOUNT - 0.23f, x = 0.5f * Buggy::TRACK, f = 0.5f * Buggy::BASE;
    for (float s : {-1.0f, 1.0f}){
        car.body.tube({s * 0.40f, -0.20f, -f - 0.10f}, {s * (x - 0.06f), y, -f}, 0.026f, 0.026f, DARK, STEEL, 6);
        car.body.tube({s * 0.40f, -0.20f, -f + 0.22f}, {s * (x - 0.06f), y, -f}, 0.026f, 0.026f, DARK, STEEL, 6);
        car.body.tube({0.0f, y, f}, {s * (x - 0.06f), y, f}, 0.045f, 0.040f, DARK, STEEL, 8);
    }
    return true;
}

// ------------------------------------------------------------------------- along the track

void RaceModels::buildProps(Props& props, const Circuit& c){
    auto rightOf = [](vec2 along){ return vec2(-along.y, along.x); };
    const V log(0.150f, 0.095f, 0.055f), pale(0.30f, 0.21f, 0.13f);
    auto random = [n = 7u]() mutable { n = n * 1664525u + 1013904223u; return (float)(n >> 8) / 16777216.0f; };

    // --- the gate over the starting line
    {
        auto part = std::make_unique<Props::Part>();
        ShapeMesh& m = part->mesh;
        const Circuit::Point& start = c.points[0];
        const vec2 r = rightOf(start.along);
        const V right(r.x, 0.0f, r.y), ahead(start.along.x, 0.0f, start.along.y);
        part->middle = start.position;
        part->radius = 8.0f;
        auto at = [&](float x, float y, float z){ return right * x + Y_AXIS * y + ahead * z; };
        auto block = [&](float x0, float y0, float z0, float x1, float y1, float z1, V color, float material){
            auto p = [&](int i){ return at(i & 1 ? x1 : x0, i & 2 ? y1 : y0, i & 4 ? z1 : z0); };
            for (const auto& q : {std::array<int, 4>{0, 1, 3, 2}, {5, 4, 6, 7}, {4, 0, 2, 6}, {1, 5, 7, 3}, {2, 3, 7, 6}, {4, 5, 1, 0}})
                m.quad(p(q[0]), p(q[1]), p(q[2]), p(q[3]), color, material);
        };
        const float wide = Circuit::HALF + 1.1f, low = 4.35f, high = 5.55f;
        for (float s : {-1.0f, 1.0f}){
            const vec2 foot = vec2(start.position.x, start.position.z) + r * s * wide;
            const float ground = Village::height(foot) - start.position.y;
            m.tube(at(s * wide, ground - 0.5f, 0.0f), at(s * wide, high + 0.45f, 0.0f), 0.19f, 0.15f, log, WOOD, 10);
            for (float z : {-1.0f, 1.0f}) m.tube(at(s * wide, ground - 0.3f, 1.35f * z), at(s * wide, 2.6f, 0.0f), 0.09f, 0.08f, log, WOOD, 8);
            props.obstacles.push_back({foot, foot, 0.25f});
            // a flag on top
            m.tube(at(s * wide, high + 0.3f, 0.0f), at(s * wide, high + 2.0f, 0.0f), 0.03f, 0.02f, pale, WOOD, 6);
            m.surface(10, 4, [&](float u, float v){ return at(s * wide + s * 1.0f * u, high + 1.95f - 0.62f * v, 0.0f); }, [&](float u, float v){ return V(u, v, s > 0.0f ? 1.0f : 2.0f); }, CLOTH);
        }
        for (float y : {low, high}) m.tube(at(-wide - 0.35f, y, 0.0f), at(wide + 0.35f, y, 0.0f), 0.12f, 0.12f, log, WOOD, 9);
        for (float z : {-0.135f, 0.135f}) // the cloth
            m.surface(24, 4, [&](float u, float v){
                return at(glm::mix(-wide + 0.2f, wide - 0.2f, u), glm::mix(low + 0.10f, high - 0.08f, v), z + 0.04f * std::sin(u * 21.0f) * (1.0f - v));
            }, [&](float u, float v){ return V(u * 2.0f * wide, v * (high - low), 0.0f); }, CHECKER);
        // the lamps, for both directions. To the right of them the place
        block(-1.45f, 3.38f, -0.16f, 1.45f, 4.22f, 0.16f, V(0.030f, 0.032f, 0.036f), WOOD);
        for (float x : {-1.1f, 1.1f}) block(x - 0.05f, 4.2f, -0.04f, x + 0.05f, 4.4f, 0.04f, log, WOOD);
        for (float z : {-1.0f, 1.0f}){
            const float s = -z; // seen from there, left is on the other side
            for (int i = 0; i < 3; ++i){
                const V p = at(s * (-1.08f + 0.58f * i), 3.80f, z * 0.165f);
                disc(m, p, ahead * z, 0.215f, V((float)i, 0.0f, 0.0f), SIGNAL, 20);
                m.surface(16, 1, [&](float u, float v){ // a roof against the sun
                    const float t = glm::pi<float>() * u;
                    return p + right * (0.235f * std::cos(t)) + Y_AXIS * (0.235f * std::sin(t)) + ahead * z * (0.17f * v);
                }, [](float, float){ return V(0.030f, 0.032f, 0.036f); }, STEEL);
            }
            const float X = s * 0.95f, Y = 3.80f, w = 0.19f, h = 0.29f, t = 0.045f, Z = z * 0.166f;
            auto bar = [&](int k, float x0, float y0, float x1, float y1){ m.quad(at(X + s * x0, Y + y0, Z), at(X + s * x1, Y + y0, Z), at(X + s * x1, Y + y1, Z), at(X + s * x0, Y + y1, Z), V((float)k, 0, 0), DIGIT); };
            bar(0, -w + t, h - t, w - t, h + t);
            bar(1, w - t, 0.02f, w + t, h);
            bar(2, w - t, -h, w + t, -0.02f);
            bar(3, -w + t, -h - t, w - t, -h + t);
            bar(4, -w - t, -h, -w + t, -0.02f);
            bar(5, -w - t, 0.02f, -w + t, h);
            bar(6, -w + t, -t, w - t, t);
        }
        props.parts.push_back(std::move(part));
    }

    // --- stakes with little flags, and straw where a curve is sharp
    const int n = (int)c.points.size(), chunk = 32;
    const float step = c.length / n;
    for (int first = 0; first < n; first += chunk){
        auto part = std::make_unique<Props::Part>();
        ShapeMesh& m = part->mesh;
        part->middle = c.points[(first + chunk / 2) % n].position;
        part->radius = 0.5f * chunk * step + 8.0f;
        for (int i = first; i < std::min(first + chunk, n); ++i){
            const Circuit::Point& p = c.points[i];
            const vec2 r = rightOf(p.along), here(p.position.x, p.position.z);
            const float fromStart = std::min(i, n - i) * step;
            auto standing = [&](vec2 q, float y){ return V(q.x, Village::height(q) + y, q.y) - part->middle; };
            if (i % 8 == 4 && fromStart > 5.0f) for (float s : {-1.0f, 1.0f}){
                const vec2 q = here + r * s * (Circuit::HALF + 1.0f + 0.3f * random());
                const V foot = standing(q, -0.3f), top = foot + V(0.06f * (random() - 0.5f), 1.65f, 0.06f * (random() - 0.5f));
                m.tube(foot, top, 0.028f, 0.022f, pale, WOOD, 5);
                const V out(r.x * s, 0.0f, r.y * s);
                const float phase = random();
                m.surface(6, 2, [&](float u, float v){ return top + out * (0.55f * u) - Y_AXIS * (0.04f + 0.34f * v + 0.17f * u * (1.0f - 2.0f * v)); },
                          [&](float u, float v){ return V(u, v + 4.0f * phase, (i / 8) % 2 ? 1.0f : 2.0f); }, CLOTH);
            }
            if (i % 2 == 0 && std::fabs(p.curve) > 1.0f / 34.0f && fromStart > 26.0f){
                const float s = p.curve > 0.0f ? -1.0f : 1.0f; // outside
                const vec2 q = here + r * s * (Circuit::HALF + 1.75f + 0.25f * random());
                const float turn = 0.30f * (random() - 0.5f);
                const vec2 along = glm::normalize(p.along + r * turn), side = rightOf(along);
                const float half = 0.62f;
                if (glm::length(vec2(Village::height(q + r) - Village::height(q - r), 0.0f)) > 1.6f) continue; // too steep
                const V a = standing(q - along * half, 0.0f), b = standing(q + along * half, 0.0f);
                auto corner = [&](int k, float lift, float scale){
                    const V base = k & 1 ? b : a;
                    return base + V(side.x, 0.0f, side.y) * ((k & 4 ? 0.29f : -0.29f) * scale) + Y_AXIS * (lift + (k & 2 ? 0.50f : -0.12f));
                };
                const V color(0.85f + 0.3f * random(), random(), 0.0f);
                for (const auto& f : {std::array<int, 4>{0, 1, 3, 2}, {5, 4, 6, 7}, {4, 0, 2, 6}, {1, 5, 7, 3}, {2, 3, 7, 6}})
                    m.quad(corner(f[0], 0.0f, 1.0f), corner(f[1], 0.0f, 1.0f), corner(f[2], 0.0f, 1.0f), corner(f[3], 0.0f, 1.0f), color, HAY);
                props.obstacles.push_back({q - along * half, q + along * half, 0.30f});
            }
        }
        if (!m.getVertices().empty()) props.parts.push_back(std::move(part));
    }
}
