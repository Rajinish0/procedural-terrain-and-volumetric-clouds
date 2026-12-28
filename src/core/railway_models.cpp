#include "railway_models.h"
#include "engine_consts.h"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

using namespace RailwayModels;

namespace {
    using V = glm::vec3;
    using glm::vec2;

    const V STEEL(0.115f, 0.135f, 0.125f), RED(0.30f, 0.030f, 0.022f), WHITE(0.62f, 0.62f, 0.58f), PLANKS(0.21f, 0.145f, 0.085f),
            DARK(0.028f, 0.030f, 0.033f), IRON(0.20f, 0.19f, 0.18f), WARM(1.0f, 0.60f, 0.28f);

    // Everything that follows the track. x: to the right, y: above the rails, d: along
    class Builder{
    public:
        Builder(const Stretch& stretch, V origin, ShapeMesh& mesh) :s(stretch), origin(origin), mesh(mesh) {}

        V at(float d, float x, float y) const {
            const Stretch::Point p = s.at(d);
            return p.position + V(-p.along.y * x, y, p.along.x * x) - origin;
        }
        // the ground there, above the rails
        float ground(float d, float x) const {
            const V p = at(d, x, 0.0f) + origin;
            return Village::height({p.x, p.z}) - p.y;
        }

        // a surface with its own coordinates
        void patch(V a, V b, V c, V d, V ua, V ub, V uc, V ud, float material){
            V n = glm::cross(c - a, d - b);
            n = glm::length(n) > 1e-9f ? glm::normalize(n) : Y_AXIS;
            const V p[] = {a, b, c, a, c, d}, u[] = {ua, ub, uc, ua, uc, ud};
            for (int i = 0; i < 6; ++i) mesh.add({p[i], n, u[i], material});
        }

        // Between two lines along the track. e: how far they are from each other on the surface
        void strip(float from, float to, float x0, float y0, float x1, float y1, float material, V color = V(0.0f), float dark0 = 0.0f, float dark1 = 0.0f){
            const int n = std::max((int)std::ceil((to - from) / Stretch::STEP - 0.01f), 1);
            const float e = glm::distance(vec2(x0, y0), vec2(x1, y1));
            for (int i = 0; i < n; ++i){
                const float a = glm::mix(from, to, (float)i / n), b = glm::mix(from, to, (float)(i + 1) / n);
                const float da = glm::mix(dark0, dark1, (float)i / n), db = glm::mix(dark0, dark1, (float)(i + 1) / n);
                V u[4] = {color, color, color, color};
                if (material == BALLAST){ u[0] = {x0, a, da}; u[1] = {x0, b, db}; u[2] = {x1, b, db}; u[3] = {x1, a, da}; }
                if (material == STONE){ u[0] = {a, y0, da}; u[1] = {b, y0, db}; u[2] = {b, y0 - e, db}; u[3] = {a, y0 - e, da}; }
                patch(at(a, x0, y0), at(b, x0, y0), at(b, x1, y1), at(a, x1, y1), u[0], u[1], u[2], u[3], material);
            }
        }

        // four sides and the top
        void block(float d0, float d1, float x0, float x1, float bottom, float top, float material, V color = V(0.0f)){
            strip(d0, d1, x0, top, x0, bottom, material, color);
            strip(d0, d1, x1, top, x1, bottom, material, color);
            strip(d0, d1, x0, top, x1, top, material, color);
            for (float d : {d0, d1}){
                V u[4] = {color, color, color, color};
                if (material == STONE){ u[0] = {x0, top, 0}; u[1] = {x1, top, 0}; u[2] = {x1, bottom, 0}; u[3] = {x0, bottom, 0}; }
                patch(at(d, x0, top), at(d, x1, top), at(d, x1, bottom), at(d, x0, bottom), u[0], u[1], u[2], u[3], material);
            }
        }

        // a straight bar of steel or wood
        void bar(V a, V b, float thick, V color, float material){
            const V axis = glm::normalize(b - a), x = glm::normalize(glm::cross(axis, std::fabs(axis.y) > 0.9f ? X_AXIS : Y_AXIS)) * thick, y = glm::cross(axis, x);
            const V corners[] = {x + y, x - y, -x - y, -x + y};
            for (int i = 0; i < 4; ++i) patch(a + corners[i], b + corners[i], b + corners[(i + 1) % 4], a + corners[(i + 1) % 4], color, color, color, color, material);
        }

        // ------------------------------------------------------------------- parts of the track

        void rails(float from, float to, float dark0 = 0.0f, float dark1 = 0.0f){
            for (float x : {-0.75f, 0.75f}){
                strip(from, to, x - 0.035f, 0.0f, x + 0.035f, 0.0f, METAL, V(0.46f, 0.45f, 0.44f));
                for (float e : {-0.035f, 0.035f}) strip(from, to, x + e, 0.0f, x + e * 2.0f, -0.17f, METAL, V(0.060f, 0.040f, 0.030f));
            }
            strip(from, to, -1.55f, -0.15f, 1.55f, -0.15f, BALLAST, V(0.0f), dark0, dark1);
        }

        void shoulders(float from, float to, float wide, float low){
            for (float x : {-1.0f, 1.0f}) strip(from, to, 1.55f * x, -0.15f, wide * x, low, BALLAST);
        }

        // a wall of stones holds the track where the ground is lower
        void embankment(float from, float to){
            shoulders(from, to, 2.15f, -0.50f);
            const int n = std::max((int)std::round((to - from) / Stretch::STEP), 1);
            for (float side : {-1.0f, 1.0f}){
                V top(0.0f), bottom(0.0f), uTop(0.0f), uBottom(0.0f);
                bool before = true;
                for (int i = 0; i <= n; ++i){
                    const float d = glm::mix(from, to, (float)i / n);
                    float deep = std::max(-0.5f - ground(d, side * 2.2f), 0.0f);
                    deep = std::max(-0.5f - ground(d, side * (2.2f + (deep < 2.4f ? 1.8f : 0.3f) * deep)), 0.0f) + 0.2f;
                    const float out = glm::mix(1.8f, 0.3f, glm::smoothstep(2.3f, 2.9f, deep));
                    const bool grass = deep < 2.6f; // a bank that the horse can climb, or a wall
                    const V t = at(d, side * 2.15f, -0.50f), b = at(d, side * (2.15f + out * deep), -0.50f - deep);
                    const V ut(d, -0.5f, 0.0f), ub(d, -0.5f - deep, 0.0f);
                    if (i) patch(top, t, b, bottom, uTop, ut, ub, uBottom, grass && before ? TURF : STONE);
                    before = grass;
                    top = t; bottom = b; uTop = ut; uBottom = ub;
                }
            }
        }

        // arches of stone
        void viaduct(float from, float to, std::vector<Pier>& piers){
            const int n = std::max((int)std::round((to - from) / 11.5f), 1);
            const float span = (to - from) / n, radius = 0.5f * span - 1.0f, crown = -1.15f, X = 2.25f;
            shoulders(from, to, 2.0f, -0.30f);
            for (float x : {-1.0f, 1.0f}){
                block(from, to, x > 0 ? 2.0f : -2.42f, x > 0 ? 2.42f : -2.0f, -0.62f, 0.38f, STONE);
                strip(from, to, x * 2.42f, -0.62f, x * X, -0.62f, STONE);
            }
            for (int k = 0; k < n; ++k){
                const float a = from + k * span, middle = a + 0.5f * span;
                // flatter where the valley isn't deep enough for a round one
                const float room = crown - std::max(ground(middle, 0.0f), -40.0f), rise = glm::clamp(room * 0.85f, 0.25f, radius);
                auto arch = [&](float d){ const float q = glm::clamp((d - middle) / radius, -1.0f, 1.0f); return crown - rise * (1.0f - std::sqrt(std::max(1.0f - q * q, 0.0f))); };
                const int parts = 14;
                float before = a;
                for (int i = 1; i <= parts; ++i){
                    // more of them where it is steep
                    const float d = i == parts ? a + span : middle - radius * std::cos(glm::pi<float>() * (i - 1) / (parts - 2));
                    const bool open = i > 1 && i < parts;
                    const float ya = open ? arch(before) : crown - rise, yb = open ? arch(d) : crown - rise;
                    for (float x : {-X, X})
                        patch(at(before, x, -0.5f), at(d, x, -0.5f), at(d, x, yb), at(before, x, ya), V(before, -0.5f, 0), V(d, -0.5f, 0), V(d, yb, 0), V(before, ya, 0), STONE);
                    if (open){
                        const float ua = radius * std::asin(glm::clamp((before - middle) / radius, -1.0f, 1.0f)), ub = radius * std::asin(glm::clamp((d - middle) / radius, -1.0f, 1.0f));
                        patch(at(before, -X, ya), at(d, -X, yb), at(d, X, yb), at(before, X, ya), V(-X, ua, 0.25f), V(-X, ub, 0.25f), V(X, ub, 0.25f), V(X, ua, 0.25f), STONE);
                    }
                    before = d;
                }
                for (int e = 0; e < (k == n - 1 ? 2 : 1); ++e) pier(a + e * span, 1.15f, X + 0.18f, crown - rise, piers);
            }
        }

        void pier(float d, float thick, float wide, float top, std::vector<Pier>& piers){
            const float bottom = std::min({ground(d, -wide), ground(d, 0.0f), ground(d, wide)}) - 0.8f;
            if (bottom > top) return;
            const float d0 = std::max(d - thick, 0.0f), d1 = std::min(d + thick, s.length);
            block(d0, d1, -wide, wide, bottom, top, STONE);
            if (top - bottom < 2.0f) return;
            for (float x : {-0.5f * wide, 0.5f * wide}){
                const V p = at(d, x, 0.0f) + origin;
                piers.push_back({{p.x, p.z}, std::max(0.55f * wide, thick)});
            }
        }

        // steel over the water
        void bridge(float from, float to, std::vector<Pier>& piers){
            const int n = std::max((int)std::round((to - from) / 32.0f), 1);
            const float span = (to - from) / n, X = 2.45f, low = -0.75f, high = 5.7f;
            for (int k = 0; k <= n; ++k) pier(from + k * span, 1.4f, 3.1f, low - 0.45f, piers);
            // sleepers on beams
            for (float x : {-1.0f, 1.0f}) strip(from, to, x * 1.0f, -0.32f, x * 1.0f, -0.85f, PAINT, STEEL);
            strip(from, to, -1.0f, -0.85f, 1.0f, -0.85f, PAINT, STEEL);
            for (float x : {-1.0f, 1.0f}) strip(from, to, x * 1.45f, -0.22f, x * 2.35f, -0.22f, WOOD, PLANKS); // to walk on
            for (int k = 0; k < n; ++k){
                const int m = std::max((int)std::round(span / 5.0f), 3);
                const float a = from + k * span + 0.25f, panel = (span - 0.5f) / m;
                for (float x : {-X, X}){
                    for (int i = 0; i < m; ++i){
                        const float d0 = a + i * panel, d1 = d0 + panel;
                        const V l0 = at(d0, x, low), l1 = at(d1, x, low), h0 = at(d0, x, high), h1 = at(d1, x, high);
                        bar(l0, l1, 0.17f, STEEL, PAINT);
                        if (i == 0) bar(l0, h1, 0.17f, STEEL, PAINT);           // slanted at both ends
                        else if (i == m - 1) bar(h0, l1, 0.17f, STEEL, PAINT);
                        else {
                            bar(h0, h1, 0.17f, STEEL, PAINT);
                            i < m / 2 ? bar(h0, l1, 0.085f, STEEL, PAINT) : bar(l0, h1, 0.085f, STEEL, PAINT);
                        }
                        if (i) bar(l0, h0, 0.10f, STEEL, PAINT);
                    }
                }
                for (int i = 0; i <= m; ++i){
                    const float d = a + i * panel;
                    bar(at(d, -X, low), at(d, X, low), 0.14f, STEEL, PAINT);
                    if (i == 0 || i == m) continue;
                    bar(at(d, -X, high), at(d, X, high), 0.10f, STEEL, PAINT);
                    for (float x : {-1.0f, 1.0f}) bar(at(d, x * X, high - 1.0f), at(d, x * (X - 1.0f), high), 0.06f, STEEL, PAINT);
                    if (i < m - 1) bar(at(d, i % 2 ? -X : X, high), at(d + panel, i % 2 ? X : -X, high), 0.05f, STEEL, PAINT);
                }
            }
        }

        static constexpr int N = 8;
        static vec2 arch(int i){ // the inside of a tunnel, from the left foot over the roof to the right one
            if (i == 0) return vec2(-2.4f, -1.6f);
            if (i == N + 2) return vec2(2.4f, -1.6f);
            const float a = glm::pi<float>() * (i - 1) / N;
            return vec2(-2.4f * std::cos(a), 2.9f + 2.4f * std::sin(a));
        }

        // Earth that lies on a tunnel where the mountain doesn't cover it. t: -1 at the left foot, 1 at the right one
        vec2 mound(float d, float t) const {
            const float ROUND = 0.45f, side = t < 0.0f ? -1.0f : 1.0f, a = std::fabs(t);
            if (a <= ROUND) return vec2(3.6f * t / ROUND, 6.3f - 1.0f * (t / ROUND) * (t / ROUND));
            float reach = 0.8f;
            while (reach < 14.0f && 5.3f - 0.85f * reach > ground(d, side * (3.6f + reach)) - 0.4f) reach += 0.4f;
            const float out = reach * (a - ROUND) / (1.0f - ROUND);
            return vec2(side * (3.6f + out), 5.3f - 0.85f * out);
        }

        void roof(float from, float to){
            const int n = std::max((int)std::ceil((to - from) / Stretch::STEP), 1), M = 12;
            auto place = [&](float d, float t){ const vec2 p = mound(d, t); return at(d, p.x, p.y); };
            std::vector<ShapeMesh::Vertex> before, row;
            for (int k = 0; k <= n; ++k){
                const float d = glm::mix(from, to, (float)k / n);
                row.clear();
                for (int i = 0; i <= M; ++i){
                    const float t = 2.0f * i / M - 1.0f, e = 0.08f;
                    const V normal = glm::cross(place(d, std::min(t + e, 1.0f)) - place(d, std::max(t - e, -1.0f)), at(d + 0.5f, 0, 0) - at(d - 0.5f, 0, 0));
                    row.push_back({place(d, t), glm::normalize(normal.y < 0.0f ? -normal : normal), V(0.0f), (float)TURF});
                }
                for (int i = 0; i < M && k; ++i) for (const auto& v : {before[i], row[i], row[i + 1], before[i], row[i + 1], before[i + 1]}) mesh.add(v);
                before = row;
            }
        }

        // The inside of a tunnel with rails and lamps. from and to: with the entrances, if there are some
        void tube(float from, float to, bool open0, bool open1){
            const int n = std::max((int)std::ceil((to - from) / Stretch::STEP), 1), M = 14;
            const float around = 2.4f * glm::half_pi<float>() + 4.5f;
            auto dark = [&](float d){ return glm::smoothstep(-2.0f, 9.0f, std::min(open0 ? d - from : 1e9f, open1 ? to - d : 1e9f)); };
            auto place = [&](float d, float u, V& position, V& normal, V& color){
                const float a = std::fabs(u) / 2.4f, side = u < 0.0f ? -1.0f : 1.0f;
                const bool roof = a < glm::half_pi<float>();
                const vec2 p = roof ? vec2(2.4f * std::sin(a), 2.9f + 2.4f * std::cos(a)) : vec2(2.4f, 2.9f - (std::fabs(u) - 2.4f * glm::half_pi<float>()));
                position = at(d, side * p.x, p.y);
                normal = roof ? at(d, side * p.x * 0.5f, 2.9f + (p.y - 2.9f) * 0.5f) - position : at(d, 0.0f, p.y) - position;
                normal = glm::normalize(normal);
                color = V(d, u, dark(d));
            };
            for (int k = 0; k < n; ++k) for (int i = 0; i < M; ++i){
                const float d0 = glm::mix(from, to, (float)k / n), d1 = glm::mix(from, to, (float)(k + 1) / n), u0 = around * (2.0f * i / M - 1.0f), u1 = around * (2.0f * (i + 1) / M - 1.0f);
                ShapeMesh::Vertex v[4];
                const vec2 corners[] = {{d0, u0}, {d1, u0}, {d1, u1}, {d0, u1}};
                for (int c = 0; c < 4; ++c){ place(corners[c].x, corners[c].y, v[c].position, v[c].normal, v[c].color); v[c].material = TUBE; }
                for (int c : {0, 1, 2, 0, 2, 3}) mesh.add(v[c]);
            }
            // the ground and the rails
            for (int k = 0; k < n; ++k){
                const float a = glm::mix(from, to, (float)k / n), b = glm::mix(from, to, (float)(k + 1) / n);
                auto flat = [&](float x0, float y0, float x1, float y1, float material){
                    V u[4] = {V(x0, a, dark(a)), V(x0, b, dark(b)), V(x1, b, dark(b)), V(x1, a, dark(a))};
                    if (material == INNER_RAIL) for (V& c : u) c = V(c.y, c.x, c.z);
                    patch(at(a, x0, y0), at(b, x0, y0), at(b, x1, y1), at(a, x1, y1), u[0], u[1], u[2], u[3], material);
                };
                flat(-2.45f, -0.15f, -1.55f, -0.15f, BALLAST);
                flat(-1.55f, -0.15f, 1.55f, -0.15f, BALLAST);
                flat(1.55f, -0.15f, 2.45f, -0.15f, BALLAST);
                for (float x : {-0.75f, 0.75f}){
                    flat(x - 0.035f, 0.0f, x + 0.035f, 0.0f, INNER_RAIL);
                    for (float e : {-0.035f, 0.035f}) flat(x + e, 0.0f, x + 2.0f * e, -0.15f, INNER_RAIL);
                }
            }
            for (int k = (int)std::ceil(from / 9.0f - 0.5f); (k + 0.5f) * 9.0f < to - 0.3f; ++k){
                const float d = (k + 0.5f) * 9.0f;
                if (d < from + 0.3f) continue;
                bar(at(d - 0.32f, 0, 5.12f), at(d + 0.32f, 0, 5.12f), 0.09f, V(1.0f, 0.74f, 0.42f), GLOW);
                bar(at(d - 0.38f, 0, 5.24f), at(d + 0.38f, 0, 5.24f), 0.06f, DARK, PAINT);
            }
        }

        // where the ground would be in the tunnel
        void findCuts(float from, float to, std::vector<Cut>& cuts) const {
            const int n = std::max((int)std::round((to - from) / 4.0f), 1);
            for (int k = 0; k < n; ++k){
                const float a = glm::mix(from, to, (float)k / n), b = glm::mix(from, to, (float)(k + 1) / n);
                float lowest = 1e9f, highest = -1e9f;
                for (float d : {a, 0.5f * (a + b), b}) for (float x : {-2.5f, 0.0f, 2.5f}){
                    lowest = std::min(lowest, ground(d, x));
                    highest = std::max(highest, ground(d, x));
                }
                if (highest > -3.5f && lowest < 7.0f) cuts.push_back({at(a, 0, 0) + origin, at(b, 0, 0) + origin});
            }
        }

        // The entrance of a tunnel: a wall of stone that holds the earth. inwards: 1 or -1
        void portal(float d, float inwards, float until){
            const float begin = d - 3.0f * inwards, black = d + 1.2f * inwards, back = begin + 0.6f * inwards;
            auto top = [&](int i){ const vec2 p = mound(begin, 2.0f * i / (N + 2) - 1.0f); return p + vec2(0.12f * glm::sign(p.x), 0.35f); };
            float along = 0.0f;
            for (int i = 0; i < N + 2; ++i){
                const vec2 a = arch(i), b = arch(i + 1), A = top(i), B = top(i + 1);
                const vec2 c = a + 0.75f * glm::normalize(a - vec2(0.0f, a.y < 2.9f ? a.y : 2.9f)), e = b + 0.75f * glm::normalize(b - vec2(0.0f, b.y < 2.9f ? b.y : 2.9f));
                const float wide = glm::distance(a, b), edge = begin - 0.12f * inwards;
                // a ring of stones around the opening, and the wall
                patch(at(edge, a.x, a.y), at(edge, b.x, b.y), at(edge, e.x, e.y), at(edge, c.x, c.y), V(along, 0.0f, 0), V(along + wide, 0.0f, 0), V(along + wide, 0.8f, 0), V(along, 0.8f, 0), STONE);
                patch(at(edge, c.x, c.y), at(edge, e.x, e.y), at(begin, e.x, e.y), at(begin, c.x, c.y), V(along, 0, 0.2f), V(along + wide, 0, 0.2f), V(along + wide, 0.12f, 0.2f), V(along, 0.12f, 0.2f), STONE);
                patch(at(begin, c.x, c.y), at(begin, e.x, e.y), at(begin, B.x, B.y), at(begin, A.x, A.y), V(c, 0), V(e, 0), V(B, 0), V(A, 0), STONE);
                // its upper side, and the back that looks out of the earth
                const float far = glm::distance(A, B), u = 0.7f * i;
                patch(at(begin, A.x, A.y), at(begin, B.x, B.y), at(back, B.x, B.y), at(back, A.x, A.y), V(u, 0, 0), V(u + far, 0, 0), V(u + far, 0.4f, 0), V(u, 0.4f, 0), STONE);
                patch(at(back, A.x, A.y), at(back, B.x, B.y), at(back, B.x, B.y - 0.8f), at(back, A.x, A.y - 0.8f), V(A, 0), V(B, 0), V(B.x, B.y - 0.8f, 0), V(A.x, A.y - 0.8f, 0), STONE);
                mesh.triangle(at(black, a.x, a.y), at(black, b.x, b.y), at(black, 0.0f, 1.5f), at(begin, 0.0f, 2.0f), BLACK);
                along += wide;
            }
            mesh.triangle(at(black, -2.4f, -1.6f), at(black, 2.4f, -1.6f), at(black, 0.0f, 1.5f), at(begin, 0.0f, 2.0f), BLACK);
            roof(std::min(begin + 0.3f * inwards, until), std::max(begin + 0.3f * inwards, until));
        }

        // --- platform with a small waiting room, lamps and a bench
        void station(const Stop& stop, const RailwayModels::Platform& platform, float from, float to, float middle){
            const float side = stop.side;
            auto x = [&](float v){ return side * v; };
            auto box = [&](float d0, float d1, float x0, float x1, float y0, float y1, V color, float material){
                block(d0, d1, std::min(x(x0), x(x1)), std::max(x(x0), x(x1)), y0, y1, material, color);
                strip(d0, d1, x(x0), y0, x(x1), y0, material, color);
            };
            float lowest = 0.0f;
            for (float d = from; d <= to; d += 2.0f) lowest = std::min({lowest, ground(d, x(1.8f)), ground(d, x(5.0f))});
            block(from, to, std::min(x(1.75f), x(5.0f)), std::max(x(1.75f), x(5.0f)), lowest - 0.6f, 0.62f, STONE);
            strip(from, to, x(1.72f), 0.66f, x(5.02f), 0.66f, WOOD, PLANKS);
            strip(from, to, x(1.72f), 0.665f, x(1.95f), 0.665f, PAINT, WHITE); // the edge
            strip(from, to, x(1.72f), 0.66f, x(1.72f), 0.48f, WOOD, PLANKS);

            // --- ramp at the end, and a fence at the back
            using RailwayModels::Platform;
            auto place = [&](float d, float x, float y){ return platform.middle + V(platform.along.x * d + platform.right.x * x, y, platform.along.y * d + platform.right.y * x) - origin; };
            auto below = [&](float d, float x){ const V p = place(d, x, 0.0f) + origin; return std::min(Village::height({p.x, p.z}) - p.y, platform.top(d)) - 0.5f; };
            const int pieces = platform.ramp ? 8 : 0;
            for (int i = 0; i < pieces; ++i){
                const float a = Platform::HALF + platform.length * i / pieces, b = Platform::HALF + platform.length * (i + 1) / pieces, y0 = platform.top(a), y1 = platform.top(b);
                patch(place(a, 1.72f, y0), place(b, 1.72f, y1), place(b, 5.02f, y1), place(a, 5.02f, y0), PLANKS, PLANKS, PLANKS, PLANKS, WOOD);
                for (float w : {1.75f, 5.0f})
                    patch(place(a, w, y0 - 0.02f), place(b, w, y1 - 0.02f), place(b, w, below(b, w)), place(a, w, below(a, w)), V(a, y0, 0.0f), V(b, y1, 0.0f), V(b, below(b, w), 0.0f), V(a, below(a, w), 0.0f), STONE);
            }
            if (platform.ramp){
                const float d = Platform::HALF + platform.length, y = platform.low - 0.02f, y0 = below(d, 1.75f), y1 = below(d, 5.0f);
                patch(place(d, 1.75f, y), place(d, 5.0f, y), place(d, 5.0f, y1), place(d, 1.75f, y0), V(1.75f, y, 0.0f), V(5.0f, y, 0.0f), V(5.0f, y1, 0.0f), V(1.75f, y0, 0.0f), STONE);
            }
            for (int k = 0; k <= Platform::PANELS; ++k){
                if (!platform.fences[k]) continue;
                const float a = k * 3.0f, b = k < Platform::PANELS ? a + 3.0f : a + platform.length;
                const V foot0 = place(a, 4.95f, platform.top(a)), foot1 = place(b, 4.95f, platform.top(b)), up(0, 1, 0);
                for (float h : {0.55f, 1.05f}) bar(foot0 + up * h, foot1 + up * h, 0.035f, WHITE, PAINT);
                for (V foot : {foot0, 0.5f * (foot0 + foot1), foot1}) bar(foot, foot + up * 1.12f, 0.045f, WHITE, PAINT);
            }

            auto within = [&](float d, float half){ return d - half >= from && d + half <= to; };
            if (within(middle + 3.0f, 3.0f)){ // red like the boathouses, open to the track
                const float a = middle + 0.4f, b = middle + 5.6f, y = 0.66f;
                box(a, b, 4.75f, 4.88f, y, y + 2.5f, RED, WOOD);
                for (float d : {a, b - 0.12f}) box(d, d + 0.12f, 3.2f, 4.8f, y, y + 2.5f, RED, WOOD);
                box(a, a + 1.5f, 3.2f, 3.3f, y, y + 2.5f, RED, WOOD);
                box(b - 1.5f, b, 3.2f, 3.3f, y, y + 2.5f, RED, WOOD);
                for (float d : {a + 0.35f, b - 1.15f}) box(d, d + 0.8f, 3.16f, 3.2f, y + 1.0f, y + 1.9f, WARM, GLASS);
                for (float d : {a - 0.03f, a + 1.44f, b - 1.53f, b - 0.09f}) box(d, d + 0.12f, 3.14f, 3.22f, y, y + 2.5f, WHITE, PAINT);
                box(a + 1.2f, b - 1.2f, 4.2f, 4.7f, y + 0.42f, y + 0.50f, PLANKS, WOOD); // bench
                // roof
                const V slate(0.050f, 0.054f, 0.062f);
                const float ridge = y + 3.75f, eaves = y + 2.35f;
                for (float e : {2.75f, 5.25f}){
                    strip(a - 0.45f, b + 0.45f, x(4.02f), ridge, x(e), eaves, ROOF, slate);
                    strip(a - 0.45f, b + 0.45f, x(4.02f), ridge - 0.1f, x(e), eaves - 0.1f, WOOD, WHITE);
                    strip(a - 0.45f, b + 0.45f, x(e), eaves, x(e), eaves - 0.12f, PAINT, WHITE);
                    for (float d : {a - 0.45f, b + 0.45f}) patch(at(d, x(4.02f), ridge), at(d, x(e), eaves), at(d, x(e), eaves - 0.18f), at(d, x(4.02f), ridge - 0.18f), WHITE, WHITE, WHITE, WHITE, PAINT);
                }
                for (float d : {a + 0.05f, b - 0.05f}) mesh.triangle(at(d, x(3.2f), y + 2.5f), at(d, x(4.88f), y + 2.5f), at(d, x(4.02f), ridge - 0.15f), RED, WOOD);
                box((a + b) * 0.5f - 0.1f, (a + b) * 0.5f + 0.1f, 4.0f, 4.2f, y + 2.35f, y + 2.5f, WARM, LAMP);
            }
            for (float d : {middle - 17.0f, middle - 6.0f, middle + 12.0f}){
                if (!within(d, 0.5f)) continue;
                const V foot = at(d, x(4.5f), 0.66f), top = at(d, x(4.5f), 3.9f), arm = at(d, x(3.7f), 4.05f);
                bar(foot, top, 0.05f, DARK, PAINT);
                bar(top, arm, 0.035f, DARK, PAINT);
                bar(arm - V(0, 0.03f, 0), arm - V(0, 0.26f, 0), 0.13f, WARM, LAMP);
                bar(arm + V(0, 0.05f, 0), arm - V(0, 0.03f, 0), 0.20f, DARK, PAINT);
            }
            for (float d : {middle - 12.0f, middle - 2.5f}) if (within(d, 1.2f)){
                box(d - 1.0f, d + 1.0f, 4.1f, 4.55f, 1.08f, 1.15f, PLANKS, WOOD);
                box(d - 1.0f, d + 1.0f, 4.55f, 4.62f, 1.25f, 1.55f, PLANKS, WOOD);
                for (float e : {-0.8f, 0.7f}) box(d + e, d + e + 0.1f, 4.15f, 4.55f, 0.66f, 1.08f, DARK, PAINT);
            }
        }

    private:
        const Stretch& s;
        const V origin;
        ShapeMesh& mesh;
    };
}

std::vector<RailwayModels::Platform> RailwayModels::platformsOf(const Stretch& s){
    std::vector<Platform> platforms;
    for (bool forwards : {true, false}){
        const Stop& stop = forwards ? s.from : s.to;
        const float begin = forwards ? 0.0f : s.length, e = forwards ? 1.0f : -1.0f;
        if (!stop.station || s.at(begin).kind == Stretch::TUNNEL) continue;
        Platform p;
        p.middle = stop.position;
        p.along = stop.along * e;
        p.right = vec2(-stop.along.y, stop.along.x) * stop.side;
        p.forwards = forwards;
        p.ramp = s.at(begin + e * (Platform::HALF + 9.5f)).kind != Stretch::TUNNEL; // its entrance is 3 m outside
        auto ground = [&](float d, float x){ return Village::height(vec2(p.middle.x, p.middle.z) + p.along * d + p.right * x) - p.middle.y; };
        // as long as it needs to be until it comes to the ground, but not into the way of the train
        p.length = 4.5f;
        p.low = -0.20f;
        p.reaches = false;
        for (float length = 4.5f; p.ramp && length <= 13.0f; length += 0.5f){
            const float d = Platform::HALF + length;
            const V rails = s.at(begin + e * d).position;
            const float aside = glm::dot(vec2(rails.x - p.middle.x, rails.z - p.middle.z), p.right);
            if (aside > 0.12f || s.at(begin + e * (d + 5.0f)).kind == Stretch::TUNNEL) break;
            const float low = std::min(std::min(ground(d, 2.2f), ground(d, 3.4f)), ground(d, 4.6f)), down = Platform::HIGH - low;
            if (down > 0.52f * length) continue;
            p.length = length;
            p.low = std::min(low + 0.05f, 0.5f);
            p.reaches = true;
            break;
        }
        for (int k = 0; k <= Platform::PANELS; ++k){
            const float d = k < Platform::PANELS ? k * 3.0f + 1.5f : Platform::HALF + 0.5f * p.length;
            p.fences[k] = (k < Platform::PANELS || p.ramp) && p.top(d) - ground(d, 5.7f) > 0.75f;
        }
        platforms.push_back(p);
    }
    return platforms;
}

float RailwayModels::Platform::top(float d) const{ return glm::mix(HIGH, low, glm::clamp((d - HALF) / length, 0.0f, 1.0f)); }

float RailwayModels::Platform::heightAt(vec2 p) const{
    const vec2 q = p - vec2(middle.x, middle.z);
    const float d = glm::dot(q, along), x = glm::dot(q, right);
    if (d < -0.01f || d > HALF + (ramp ? length + 0.3f : 0.0f) || x < IN - 0.45f || x > OUT + 0.30f) return -1000.0f;
    const float y = top(d);
    if (x < IN) return glm::mix(std::min(-0.17f, y), y, glm::smoothstep(IN - 0.45f, IN, x));
    return y - 2.5f * std::max(x - OUT, 0.0f);
}

std::vector<RailwayModels::Platform::Thing> RailwayModels::Platform::things() const{
    std::vector<Thing> result;
    // the same places as in Builder::station
    const float e = forwards ? 1.0f : -1.0f;
    auto at = [&](float d, float x){ return vec2(middle.x, middle.z) + along * (d * e) + right * x; };
    auto add = [&](float d0, float d1, float x, float radius){ if (0.5f * (d0 + d1) * e > 0.0f) result.push_back({at(d0, x), at(d1, x), radius}); };
    add(1.25f, 4.75f, 4.0f, 0.86f); // waiting room
    for (float d : {-17.0f, -6.0f, 12.0f}) add(d, d, 4.5f, 0.08f);
    for (float d : {-12.0f, -2.5f}) add(d - 0.8f, d + 0.8f, 4.4f, 0.25f);
    for (int k = 0; k <= PANELS; ++k) if (fences[k]) add(e * k * 3.0f, e * (k < PANELS ? k * 3.0f + 3.0f : HALF + length), 4.95f, 0.08f);
    return result;
}

void RailwayModels::buildTrack(const Stretch& s, V origin, ShapeMesh& mesh, std::vector<Pier>& piers, std::vector<Cut>& cuts){
    Builder builder(s, origin, mesh);
    const int count = (int)s.points.size();
    const float step = s.length / (count - 1);
    std::vector<ShapeMesh::Vertex>& vertices = mesh.getVertices();
    size_t done = vertices.size();
    // where along the stretch everything is that has been added
    auto mark = [&]{
        for (; done < vertices.size(); ++done){
            const V p = vertices[done].position + origin;
            float closest = 1e18f, where = 0.0f;
            for (int i = 0; i < count; i += 4){
                const V v = s.points[i].position - p;
                const float d = v.x * v.x + v.z * v.z;
                if (d < closest){ closest = d; where = (float)i / (count - 1); }
            }
            vertices[done].material += 0.49f * where;
        }
    };

    for (int i = 0; i < count - 1;){
        const Stretch::Kind kind = s.points[i].kind;
        int j = i;
        while (j < count - 1 && s.points[j].kind == kind) ++j;
        const float from = i * step, to = j * step;
        if (kind == Stretch::TUNNEL){
            // how far the roof goes until the mountain is above it
            auto covered = [&](int k){ return std::min({builder.ground(k * step, -3.6f), builder.ground(k * step, 0.0f), builder.ground(k * step, 3.6f)}) > 6.6f; };
            int a = i, b = j;
            while (a < j && !covered(a)) ++a;
            while (b > i && !covered(b)) --b;
            if (i > 0) builder.portal(from, 1.0f, std::min(a * step + 2.0f, to + 3.0f));
            if (j < count - 1) builder.portal(to, -1.0f, std::max(b * step - 2.0f, from - 3.0f));
            // it goes on in the next stretch
            if (i == 0 && a > i) builder.roof(from, std::min(a * step + 2.0f, to));
            if (j == count - 1 && b < j) builder.roof(std::max(b * step - 2.0f, from), to);
            // the entrance stands 3 m outside
            builder.tube(i > 0 ? from - 3.1f : from, j < count - 1 ? to + 3.1f : to, i > 0, j < count - 1);
            builder.findCuts(i > 0 ? from - 3.0f : from, j < count - 1 ? to + 3.0f : to, cuts);
        }
        else {
            builder.rails(from, to);
            if (kind == Stretch::GROUND) builder.embankment(from, to);
            else if (kind == Stretch::VIADUCT) builder.viaduct(from, to, piers);
            else builder.bridge(from, to, piers);
        }
        mark();
        i = j;
    }
    // half of each station belongs to this stretch
    for (const Platform& p : platformsOf(s)){
        if (p.forwards) builder.station(s.from, p, 0.0f, Platform::HALF, 0.0f);
        else            builder.station(s.to, p, s.length - Platform::HALF, s.length, s.length);
    }
    mark();
}

// ------------------------------------------------------------------------- the train

namespace {
    void wheels(ShapeMesh& mesh, float middle, float radius){
        const V frame(0.030f, 0.030f, 0.032f), steel(0.30f, 0.29f, 0.28f);
        for (float z : {middle - 1.15f, middle + 1.15f}){
            for (float x : {-1.0f, 1.0f}){
                mesh.tube({x * 0.68f, radius, z}, {x * 0.82f, radius, z}, radius, radius, steel, METAL, 18);
                for (float side : {0.68f, 0.82f}) for (int i = 0; i < 18; ++i){ // closed
                    const float a = glm::two_pi<float>() * i / 18, b = glm::two_pi<float>() * (i + 1) / 18;
                    mesh.triangle({x * side, radius, z}, {x * side, radius + radius * std::sin(a), z + radius * std::cos(a)}, {x * side, radius + radius * std::sin(b), z + radius * std::cos(b)}, side > 0.7f ? frame * 1.3f : frame, METAL);
                }
                mesh.box({std::min(x * 0.84f, x * 1.02f), radius - 0.17f, z - 0.17f}, {std::max(x * 0.84f, x * 1.02f), radius + 0.17f, z + 0.17f}, frame * 1.5f, PAINT);
            }
            mesh.tube({-0.7f, radius, z}, {0.7f, radius, z}, 0.07f, 0.07f, frame, METAL, 8);
        }
        for (float x : {-0.93f, 0.93f}){
            mesh.box({x - 0.06f, radius + 0.05f, middle - 1.65f}, {x + 0.06f, radius + 0.30f, middle + 1.65f}, frame, PAINT);
            for (float z : {-0.22f, 0.0f, 0.22f}) mesh.tube({x, radius - 0.12f, middle + z}, {x, radius + 0.42f, middle + z}, 0.09f, 0.09f, frame * 1.7f, METAL, 8); // springs
        }
        mesh.box({-0.9f, radius + 0.1f, middle - 0.25f}, {0.9f, radius + 0.5f, middle + 0.25f}, frame, PAINT);
    }

    void coupling(ShapeMesh& mesh, float end){ // buffers
        const float s = end < 0.0f ? -1.0f : 1.0f;
        for (float x : {-0.88f, 0.88f}){
            mesh.tube({x, 1.05f, end - s * 0.95f}, {x, 1.05f, end + s * 0.38f}, 0.09f, 0.09f, DARK, METAL, 10);
            mesh.tube({x, 1.05f, end + s * 0.38f}, {x, 1.05f, end + s * 0.44f}, 0.23f, 0.23f, DARK * 2.0f, METAL, 14);
            mesh.surface(14, 1, [&](float u, float v){ const float t = u * glm::two_pi<float>(); return V(x + 0.23f * v * std::cos(t), 1.05f + 0.23f * v * std::sin(t), end + s * 0.44f); },
                         [&](float, float){ return DARK * 3.0f; }, METAL);
        }
        mesh.box({-0.09f, 0.92f, std::min(end - s * 0.3f, end + s * 0.42f)}, {0.09f, 1.10f, std::max(end - s * 0.3f, end + s * 0.42f)}, DARK, METAL);
    }

    // a round plate or a ring, that looks along the axis (1, 0, 0) or (0, 0, 1)
    void plate(ShapeMesh& mesh, V middle, bool sideways, float r0, float r1, V color, float material, int n = 24){
        mesh.surface(n, 1, [&](float u, float v){
            const float t = u * glm::two_pi<float>(), r = glm::mix(r0, r1, v);
            return middle + (sideways ? V(0.0f, r * std::cos(t), r * std::sin(t)) : V(r * std::sin(t), r * std::cos(t), 0.0f));
        }, [&](float, float){ return color; }, material);
    }

    // a pane on the flat side of a car, with a frame
    void window(ShapeMesh& mesh, float side, float wide, float z0, float z1, float y0, float y1, V glow, V frame){
        const float x = side * (wide + 0.012f), X = side * (wide + 0.028f), e = 0.05f;
        mesh.quad({x, y0 - e, z0 - e}, {x, y0 - e, z1 + e}, {x, y1 + e, z1 + e}, {x, y1 + e, z0 - e}, frame, PAINT);
        mesh.quad({X, y0, z0}, {X, y0, z1}, {X, y1, z1}, {X, y1, z0}, glow, GLASS);
    }

    // the same at the front or the back of something
    void windowAcross(ShapeMesh& mesh, float s, float z, float x0, float x1, float y0, float y1, V glow, V frame){
        const float e = 0.05f, a = z + s * 0.012f, b = z + s * 0.028f;
        mesh.quad({x0 - e, y0 - e, a}, {x1 + e, y0 - e, a}, {x1 + e, y1 + e, a}, {x0 - e, y1 + e, a}, frame, PAINT);
        mesh.quad({x0, y0, b}, {x1, y0, b}, {x1, y1, b}, {x0, y1, b}, glow, GLASS);
    }

    // a curved roof along z
    void archedRoof(ShapeMesh& mesh, float wide, float y, float high, float z0, float z1, V color){
        auto at = [&](float u, float z, float lift){ const float a = glm::mix(-1.0f, 1.0f, u); return V(wide * a, y + lift + high * (1.0f - a * a), z); };
        mesh.surface(18, 1, [&](float u, float v){ return at(u, glm::mix(z0, z1, v), 0.06f); }, [&](float, float){ return color; }, PAINT);
        mesh.surface(18, 1, [&](float u, float v){ return at(u, glm::mix(z0, z1, v), 0.0f); }, [&](float, float){ return color * 0.6f; }, PAINT);
        for (float z : {z0, z1}) for (int i = 0; i < 18; ++i) mesh.quad(at(i / 18.0f, z, 0.0f), at((i + 1) / 18.0f, z, 0.0f), at((i + 1) / 18.0f, z, 0.06f), at(i / 18.0f, z, 0.06f), color * 1.3f, PAINT);
        for (float s : {-1.0f, 1.0f}) mesh.quad({s * wide, y, z0}, {s * wide, y, z1}, {s * wide, y + 0.06f, z1}, {s * wide, y + 0.06f, z0}, color * 1.3f, PAINT);
    }

    const V COAL(0.022f, 0.023f, 0.025f), CRIMSON(0.165f, 0.014f, 0.011f), BRASS(0.40f, 0.215f, 0.055f), SHINE(0.21f, 0.21f, 0.215f);

    // A pair of wheels with spokes around (0, 0, 0). crank: how far the pins of the rods are from the middle, 0 for none
    void spokedWheels(ShapeMesh& mesh, float r, int spokes, float crank){
        for (float s : {-1.0f, 1.0f}){
            const float in = s * 0.69f, out = s * 0.82f;
            mesh.tube({in, 0, 0}, {out, 0, 0}, r, r, SHINE, METAL, 36);
            mesh.tube({in, 0, 0}, {out, 0, 0}, r * 0.84f, r * 0.84f, CRIMSON * 0.7f, PAINT, 36); // the inside of the rim
            mesh.tube({in - s * 0.03f, 0, 0}, {in, 0, 0}, r + 0.03f, r + 0.03f, SHINE, METAL, 36); // the flange
            for (float x : {in, out}){
                plate(mesh, {x, 0, 0}, true, r * 0.92f, r, SHINE * 0.8f, METAL, 36);
                plate(mesh, {x + s * 0.002f, 0, 0}, true, r * 0.82f, r * 0.93f, CRIMSON, PAINT, 36);
                plate(mesh, {x + s * 0.03f, 0, 0}, true, 0.0f, r * 0.17f, CRIMSON * 0.8f, PAINT, 16);
            }
            mesh.tube({in, 0, 0}, {out + s * 0.03f, 0, 0}, r * 0.17f, r * 0.17f, CRIMSON * 0.8f, PAINT, 16);
            for (int i = 0; i < spokes; ++i){
                const float a = glm::two_pi<float>() * (i + 0.5f) / spokes;
                const V d(0, std::cos(a), std::sin(a)), t(0, -std::sin(a), std::cos(a));
                const float w0 = 0.036f, w1 = 0.024f, x0 = s * 0.725f, x1 = s * 0.79f;
                auto p = [&](float x, float along, float w){ return V(x, 0, 0) + d * (along * r) + t * w; };
                for (float x : {x0, x1}) mesh.quad(p(x, 0.12f, -w0), p(x, 0.12f, w0), p(x, 0.86f, w1), p(x, 0.86f, -w1), CRIMSON, PAINT);
                for (float e : {-1.0f, 1.0f}) mesh.quad(p(x0, 0.12f, e * w0), p(x1, 0.12f, e * w0), p(x1, 0.86f, e * w1), p(x0, 0.86f, e * w1), CRIMSON * 0.7f, PAINT);
            }
            if (crank <= 0.0f) continue;
            // the pin, on the left side a quarter of a turn later, and the weight on the other side of the wheel
            const float turn = s > 0.0f ? 0.0f : glm::half_pi<float>();
            const V pin(0, crank * std::cos(turn), crank * std::sin(turn));
            mesh.tube(V(s * 0.76f, 0, 0) + pin, V(s * 0.86f, 0, 0) + pin, 0.13f, 0.12f, CRIMSON * 0.8f, PAINT, 16);
            plate(mesh, V(s * 0.86f, 0, 0) + pin, true, 0.0f, 0.12f, CRIMSON * 0.8f, PAINT, 16);
            mesh.tube(V(s * 0.86f, 0, 0) + pin, V(s * 1.10f, 0, 0) + pin, 0.05f, 0.05f, SHINE, METAL, 12);
            for (int i = 0; i < 10; ++i){
                auto p = [&](int k, float along){ const float a = turn + glm::pi<float>() + 1.7f * (k / 10.0f - 0.5f); return V(s * 0.825f, along * r * std::cos(a), along * r * std::sin(a)); };
                mesh.quad(p(i, 0.56f), p(i + 1, 0.56f), p(i + 1, 0.86f), p(i, 0.86f), CRIMSON * 0.85f, PAINT);
            }
        }
        mesh.tube({-0.7f, 0, 0}, {0.7f, 0, 0}, 0.08f, 0.08f, COAL, METAL, 10);
    }

    // a flat steel rod with an eye at both ends
    void rod(ShapeMesh& mesh, V a, V b, float high){
        const V up(0, high, 0), x(0.028f, 0, 0);
        for (float s : {-1.0f, 1.0f}) mesh.quad(a - up + x * s, b - up + x * s, b + up + x * s, a + up + x * s, SHINE, METAL);
        for (float s : {-1.0f, 1.0f}) mesh.quad(a + up * s - x, b + up * s - x, b + up * s + x, a + up * s + x, SHINE * 0.8f, METAL);
        for (V p : {a, b}){
            mesh.tube(p - x * 1.4f, p + x * 1.4f, 0.095f, 0.095f, SHINE * 0.8f, METAL, 16);
            for (float s : {-1.4f, 1.4f}) plate(mesh, p + x * s, true, 0.0f, 0.095f, SHINE, METAL, 16);
        }
    }

    void lantern(ShapeMesh& mesh, V p, float s, float r, V color){ // looks to s along z
        mesh.tube(p - V(0, 0, s * 0.20f), p, r * 1.15f, r * 1.2f, COAL * 1.5f, METAL, 16);
        plate(mesh, p - V(0, 0, s * 0.20f), false, 0.0f, r * 1.15f, COAL * 1.5f, METAL, 16);
        mesh.tube(p - V(0, 0, s * 0.02f), p + V(0, 0, s * 0.02f), r * 1.25f, r * 1.25f, BRASS, METAL, 16);
        mesh.tube(p + V(0, r, -s * 0.10f), p + V(0, r * 1.7f, -s * 0.10f), r * 0.45f, r * 0.3f, COAL * 1.5f, METAL, 10);
        mesh.surface(16, 1, [&](float u, float v){ const float t = u * glm::two_pi<float>(); return p + V(r * v * std::cos(t), r * v * std::sin(t), s * (0.022f + 0.05f * (1.0f - v * v))); }, [&](float, float){ return color; }, LAMP);
    }
}

/*
A steam locomotive with its tender, like those that worked in the north around 1910. The wheels and rods that
move are drawn by Railway::drawLocomotive.
*/
void RailwayModels::buildLocomotive(ShapeMesh& mesh){
    const float half = LOCOMOTIVE * 0.5f - 0.45f, R = DRIVER, Y = 2.32f, r = 0.70f; // the boiler
    auto round = [&](float z0, float z1, float r0, float r1, V color, Material m){ mesh.tube({0, Y, z0}, {0, Y, z1}, r0, r1, color, m, 32); };
    // a body around the axis y at z, from points (radius, height)
    auto turned = [&](float z, std::vector<vec2> p, V color, Material m){
        for (size_t i = 0; i + 1 < p.size(); ++i) mesh.tube({0, p[i].y, z}, {0, p[i + 1].y, z}, p[i].x, p[i + 1].x, color, m, 24);
    };

    // --- frame, front beam and snow plough
    for (float x : {-0.56f, 0.56f}) mesh.box({x - 0.03f, 0.62f, -half + 0.1f}, {x + 0.03f, 1.30f, 1.9f}, CRIMSON * 0.55f, PAINT);
    mesh.box({-1.28f, 0.82f, -half}, {1.28f, 1.27f, -half + 0.13f}, CRIMSON, PAINT);
    coupling(mesh, -half);
    for (float s : {-1.0f, 1.0f}){
        const V tip(0, 0.14f, -half - 0.40f), top(0, 0.74f, -half - 0.16f), side(s * 1.30f, 0.14f, -half + 0.25f), sideTop(s * 1.30f, 0.80f, -half + 0.33f);
        mesh.quad(tip, side, sideTop, top, COAL * 1.4f, PAINT);
        mesh.quad(tip + V(0, 0.05f, -0.01f), side + V(0, 0.05f, -0.02f), side + V(0, 0.0f, -0.02f), tip + V(0, 0, -0.01f), SHINE, METAL);
        mesh.box({std::min(s * 0.7f, s * 0.8f), 0.4f, -half + 0.05f}, {std::max(s * 0.7f, s * 0.8f), 0.85f, -half + 0.15f}, COAL, PAINT);
    }
    // --- cylinders with the slide bars
    for (float s : {-1.0f, 1.0f}){
        const float x = s * 1.07f, z0 = -5.10f, z1 = -4.05f;
        mesh.tube({x, R, z0}, {x, R, z1}, 0.29f, 0.29f, COAL * 1.2f, HOT, 24);
        mesh.tube({x, R + 0.42f, z0 + 0.08f}, {x, R + 0.42f, z1 - 0.08f}, 0.17f, 0.17f, COAL * 1.2f, HOT, 18); // the valves
        mesh.box({std::min(s * 0.56f, x), R - 0.1f, z0 + 0.15f}, {std::max(s * 0.56f, x), R + 0.5f, z1 - 0.15f}, COAL * 1.2f, PAINT);
        for (float z : {z0, z1}){
            const float e = z == z0 ? -1.0f : 1.0f;
            plate(mesh, {x, R, z + e * 0.03f}, false, 0.0f, 0.25f, SHINE * 0.7f, METAL);
            mesh.tube({x, R, z}, {x, R, z + e * 0.03f}, 0.29f, 0.25f, SHINE * 0.7f, METAL, 24);
            plate(mesh, {x, R + 0.42f, z + e * -0.08f}, false, 0.0f, 0.17f, COAL * 2.0f, METAL, 18);
        }
        for (float y : {R - 0.15f, R + 0.13f}) mesh.box({x - 0.04f, y, z1}, {x + 0.04f, y + 0.035f, -2.86f}, SHINE, METAL);
        mesh.box({std::min(s * 0.56f, s * 1.12f), R + 0.1f, -2.90f}, {std::max(s * 0.56f, s * 1.12f), R + 0.5f, -2.84f}, COAL * 1.4f, PAINT);
        // steam pipe up to the smokebox
        mesh.tube({s * 1.0f, R + 0.55f, -4.6f}, {s * 0.60f, Y - 0.2f, -4.9f}, 0.10f, 0.10f, COAL * 1.4f, HOT, 12);
    }
    // --- running boards with a red edge, and what stands on them
    for (float s : {-1.0f, 1.0f}){
        mesh.box({std::min(s * 0.52f, s * 1.36f), 1.66f, -5.35f}, {std::max(s * 0.52f, s * 1.36f), 1.70f, 0.6f}, COAL * 1.6f, PAINT);
        mesh.box({std::min(s * 1.345f, s * 1.375f), 1.58f, -5.35f}, {std::max(s * 1.345f, s * 1.375f), 1.71f, 0.6f}, CRIMSON, PAINT);
        for (int i = 0; i < 4; ++i){ // steps down to the front
            const float z = -5.35f - 0.24f * i, y = 1.62f - 0.10f * i;
            mesh.box({std::min(s * 0.60f, s * 1.30f), y - 0.04f, z - 0.24f}, {std::max(s * 0.60f, s * 1.30f), y, z}, COAL * 1.6f, PAINT);
        }
        for (float z : {-3.0f, -1.3f, 0.4f}){ // splashers above the wheels
            for (int i = 0; i < 10; ++i){
                auto p = [&](int k, float x){ const float a = glm::mix(-0.62f, 0.62f, k / 10.0f); return V(x, R + 0.94f * std::cos(a) + 0.02f, z + 0.94f * std::sin(a)); };
                mesh.quad(p(i, s * 0.60f), p(i, s * 0.92f), p(i + 1, s * 0.92f), p(i + 1, s * 0.60f), COAL * 1.4f, PAINT);
                const V a = p(i, s * 0.92f), b = p(i + 1, s * 0.92f);
                mesh.quad({a.x, 1.70f, a.z}, {b.x, 1.70f, b.z}, {b.x, std::max(b.y, 1.70f), b.z}, {a.x, std::max(a.y, 1.70f), a.z}, COAL * 1.4f, PAINT);
            }
        }
        mesh.tube({s * 0.80f, Y + 0.42f, -5.6f}, {s * 0.80f, Y + 0.42f, 0.5f}, 0.022f, 0.022f, BRASS, METAL, 8); // hand rail
        for (int i = 0; i < 6; ++i) mesh.tube({s * 0.52f, Y + 0.38f, -5.4f + i * 1.12f}, {s * 0.80f, Y + 0.42f, -5.4f + i * 1.12f}, 0.018f, 0.018f, BRASS, METAL, 6);
        mesh.tube({s * 0.74f, 1.98f, -4.6f}, {s * 0.74f, 1.98f, 0.5f}, 0.035f, 0.035f, BRASS * 0.7f, METAL, 8); // pipe
    }
    mesh.tube({1.02f, 1.75f, -2.2f}, {1.02f, 2.45f, -2.2f}, 0.17f, 0.17f, COAL * 1.5f, HOT, 16); // air pump and tank
    mesh.tube({1.02f, 2.05f, -2.2f}, {1.02f, 2.13f, -2.2f}, 0.21f, 0.21f, BRASS, METAL, 16);
    plate(mesh, {1.02f, 2.45f, -2.2f}, false, 0.0f, 0.01f, COAL, METAL, 8);
    mesh.tube({-1.05f, 1.93f, -3.4f}, {-1.05f, 1.93f, -1.6f}, 0.22f, 0.22f, COAL * 1.3f, HOT, 18);
    for (float z : {-3.4f, -1.6f}) plate(mesh, {-1.05f, 1.93f, z}, false, 0.0f, 0.22f, COAL * 1.8f, METAL, 18);

    // --- boiler, with brass bands, and the door in front
    round(-5.85f, -4.72f, r + 0.03f, r + 0.03f, COAL, HOT);
    round(-4.72f, 0.6f, r, r, COAL * 1.25f, HOT);
    for (float z : {-4.70f, -3.45f, -2.15f, -0.85f, 0.42f}) round(z - 0.035f, z + 0.035f, r + 0.014f, r + 0.014f, BRASS, METAL);
    mesh.surface(32, 8, [&](float u, float v){ const float t = u * glm::two_pi<float>(), q = (r + 0.03f) * v; return V(q * std::cos(t), Y + q * std::sin(t), -5.85f - 0.16f * (1.0f - v * v)); }, [&](float, float){ return COAL; }, HOT);
    mesh.tube({0, Y, -5.86f}, {0, Y, -5.90f}, r - 0.06f, r - 0.08f, COAL * 2.2f, METAL, 32);
    mesh.tube({0, Y, -6.0f}, {0, Y, -6.09f}, 0.05f, 0.05f, SHINE, METAL, 10);
    for (float a : {0.5f, 2.3f}) mesh.tube({0, Y, -6.08f}, V(0.24f * std::cos(a), Y + 0.24f * std::sin(a), -6.07f), 0.018f, 0.014f, SHINE, METAL, 8);
    for (float y : {-0.3f, 0.3f}) mesh.box({-0.62f, Y + y - 0.03f, -6.0f}, {-0.05f, Y + y + 0.03f, -5.92f}, COAL * 2.0f, METAL); // hinges
    mesh.box({-0.62f, 1.05f, -5.7f}, {0.62f, Y - 0.45f, -4.8f}, COAL, HOT); // saddle

    // --- funnel, domes, valves and the whistle
    turned(FUNNEL.z, {{0.42f, Y + 0.56f}, {0.30f, Y + 0.72f}, {0.24f, Y + 0.86f}, {0.27f, Y + 1.42f}, {0.35f, Y + 1.50f}, {0.36f, Y + 1.58f}, {0.28f, Y + 1.61f}, {0.24f, Y + 1.40f}, {0.0f, Y + 1.38f}}, COAL * 1.1f, HOT);
    turned(FUNNEL.z, {{0.362f, Y + 1.51f}, {0.372f, Y + 1.57f}}, BRASS, METAL);
    turned(-3.55f, {{0.42f, Y + 0.52f}, {0.36f, Y + 0.70f}, {0.36f, Y + 1.00f}, {0.33f, Y + 1.12f}, {0.24f, Y + 1.21f}, {0.10f, Y + 1.26f}, {0.0f, Y + 1.27f}}, BRASS, METAL);
    turned(-1.75f, {{0.36f, Y + 0.56f}, {0.30f, Y + 0.70f}, {0.30f, Y + 0.88f}, {0.24f, Y + 0.99f}, {0.10f, Y + 1.04f}, {0.0f, Y + 1.05f}}, COAL * 1.3f, HOT);
    for (float x : {-0.12f, 0.12f}) mesh.tube({x, Y + 0.6f, -0.35f}, {x, Y + 0.98f, -0.35f}, 0.06f, 0.05f, BRASS, METAL, 10);
    mesh.tube({0.0f, Y + 0.6f, 0.15f}, {0.0f, Y + 0.92f, 0.15f}, 0.025f, 0.025f, BRASS, METAL, 8);
    mesh.tube({0.0f, Y + 0.92f, 0.15f}, {0.0f, Y + 1.12f, 0.15f}, 0.06f, 0.06f, BRASS, METAL, 10);

    // --- lamps
    lantern(mesh, {0, Y + 0.98f, -5.92f}, -1.0f, 0.17f, {1.0f, 0.86f, 0.58f});
    mesh.box({-0.10f, Y + 0.68f, -5.98f}, {0.10f, Y + 0.80f, -5.74f}, COAL * 1.5f, METAL);
    for (float s : {-1.0f, 1.0f}) lantern(mesh, {s * 0.98f, 1.50f, -half + 0.03f}, -1.0f, 0.13f, {1.0f, 0.86f, 0.58f});

    // --- cab
    const float wide = 1.36f, c0 = 0.55f, c1 = 2.05f;
    for (float s : {-1.0f, 1.0f}){
        const float a = std::min(s * (wide - 0.04f), s * wide), b = std::max(s * (wide - 0.04f), s * wide);
        mesh.box({a, 1.05f, c0}, {b, 3.18f, c1}, COAL * 1.3f, PAINT);
        for (float y : {1.22f, 2.02f}) mesh.box({std::min(s * wide, s * (wide + 0.008f)), y, c0 + 0.10f}, {std::max(s * wide, s * (wide + 0.008f)), y + 0.025f, c1 - 0.10f}, BRASS, METAL); // lining
        for (float z : {c0 + 0.10f, c1 - 0.125f}) mesh.box({std::min(s * wide, s * (wide + 0.008f)), 1.22f, z}, {std::max(s * wide, s * (wide + 0.008f)), 2.045f, z + 0.025f}, BRASS, METAL);
        mesh.box({std::min(s * wide, s * (wide + 0.015f)), 1.50f, c0 + 0.48f}, {std::max(s * wide, s * (wide + 0.015f)), 1.74f, c1 - 0.48f}, CRIMSON, PAINT); // number
        window(mesh, s, wide, c0 + 0.22f, c0 + 0.74f, 2.25f, 2.95f, WARM * 0.75f, BRASS * 0.8f);
        window(mesh, s, wide, c0 + 0.86f, c1 - 0.14f, 2.25f, 2.95f, WARM * 0.75f, BRASS * 0.8f);
        windowAcross(mesh, -1.0f, c0, s * 1.02f - 0.17f, s * 1.02f + 0.17f, 2.62f, 2.98f, WARM * 0.5f, BRASS * 0.8f);
        for (float y : {0.45f, 0.80f}) mesh.box({std::min(s * 1.02f, s * 1.38f), y, c1 - 0.45f}, {std::max(s * 1.02f, s * 1.38f), y + 0.04f, c1 + 0.05f}, COAL * 1.5f, METAL);
        mesh.tube({s * (wide + 0.05f), 1.2f, c1 + 0.05f}, {s * (wide + 0.05f), 2.9f, c1 + 0.05f}, 0.02f, 0.02f, BRASS, METAL, 8);
    }
    mesh.box({-wide + 0.04f, 1.70f, c0}, {wide - 0.04f, 3.18f, c0 + 0.05f}, COAL * 1.3f, PAINT);
    mesh.box({-wide + 0.04f, 1.05f, c0}, {wide - 0.04f, 1.35f, c1}, COAL, PAINT);
    // seen from behind: the light of the fire
    mesh.box({-wide + 0.04f, 1.35f, c1 - 0.42f}, {wide - 0.04f, 3.18f, c1 - 0.38f}, COAL, PAINT);
    windowAcross(mesh, 1.0f, c1 - 0.38f, -0.32f, 0.32f, 1.62f, 2.05f, V(1.6f, 0.55f, 0.12f), COAL);
    archedRoof(mesh, 1.50f, 3.16f, 0.40f, c0 - 0.22f, c1 + 0.42f, COAL * 1.8f);

    // --- tender
    const float t0 = 2.50f, t1 = half - 0.12f;
    mesh.box({-1.30f, 0.98f, t0 - 0.25f}, {1.30f, 1.14f, half}, COAL * 1.4f, PAINT);
    mesh.box({-1.30f, 1.14f, t0}, {1.30f, 2.46f, t1}, COAL * 1.3f, PAINT);
    for (float s : {-1.0f, 1.0f}){
        for (float y : {1.30f, 2.26f}) mesh.box({std::min(s * 1.30f, s * 1.308f), y, t0 + 0.14f}, {std::max(s * 1.30f, s * 1.308f), y + 0.028f, t1 - 0.14f}, BRASS, METAL);
        for (float z : {t0 + 0.14f, t1 - 0.168f}) mesh.box({std::min(s * 1.30f, s * 1.308f), 1.30f, z}, {std::max(s * 1.30f, s * 1.308f), 2.288f, z + 0.028f}, BRASS, METAL);
        mesh.quad({s * 1.30f, 2.46f, t0}, {s * 1.30f, 2.46f, t1 - 0.9f}, {s * 1.40f, 2.76f, t1 - 0.9f}, {s * 1.40f, 2.76f, t0}, COAL * 1.4f, PAINT); // flared rim
        mesh.box({std::min(s * 0.90f, s * 0.98f), 0.50f, t0 + 0.05f}, {std::max(s * 0.90f, s * 0.98f), 1.0f, t1 - 0.05f}, CRIMSON * 0.7f, PAINT);
        for (float z : TENDER_WHEELS){
            mesh.box({std::min(s * 0.96f, s * 1.08f), SMALL_WHEEL - 0.15f, z - 0.16f}, {std::max(s * 0.96f, s * 1.08f), SMALL_WHEEL + 0.15f, z + 0.16f}, COAL * 2.0f, PAINT);
            for (int i = 0; i < 4; ++i) mesh.box({std::min(s * 0.97f, s * 1.05f), 0.70f + i * 0.045f, z - 0.50f + i * 0.09f}, {std::max(s * 0.97f, s * 1.05f), 0.735f + i * 0.045f, z + 0.50f - i * 0.09f}, COAL * 2.2f, METAL); // springs
        }
        mesh.box({s * 1.05f - 0.07f, 1.52f, t1}, {s * 1.05f + 0.07f, 1.70f, t1 + 0.06f}, {1.0f, 0.04f, 0.02f}, LAMP);
    }
    mesh.quad({-1.30f, 2.46f, t1 - 0.9f}, {1.30f, 2.46f, t1 - 0.9f}, {1.40f, 2.76f, t1 - 0.9f}, {-1.40f, 2.76f, t1 - 0.9f}, COAL * 1.4f, PAINT);
    mesh.tube({0, 2.46f, t1 - 0.45f}, {0, 2.58f, t1 - 0.45f}, 0.26f, 0.26f, COAL * 1.6f, METAL, 18); // here comes the water in
    plate(mesh, {0, 2.52f, t1 - 0.45f}, false, 0.0f, 0.02f, COAL, METAL, 8);
    // coal: a heap of lumps
    auto lump = [](int i, int j){ const float n = std::sin(i * 12.9898f + j * 78.233f) * 43758.5453f; return n - std::floor(n); };
    const int nx = 16, nz = 20;
    auto coal = [&](int i, int j){
        const float u = (float)i / nx, v = (float)j / nz, heap = std::sin(glm::pi<float>() * u) * std::pow(std::sin(glm::pi<float>() * glm::clamp(v * 0.9f + 0.05f, 0.0f, 1.0f)), 0.6f);
        return V(glm::mix(-1.32f, 1.32f, u) + 0.06f * (lump(i, j + 50) - 0.5f), 2.52f + 0.52f * heap + 0.16f * lump(i, j) * std::min(heap * 3.0f, 1.0f), glm::mix(t0 + 0.02f, t1 - 0.92f, v) + 0.06f * (lump(i + 50, j) - 0.5f));
    };
    for (int i = 0; i < nx; ++i) for (int j = 0; j < nz; ++j){
        const V shade = V(0.020f, 0.021f, 0.024f) * (0.6f + 1.2f * lump(i + 7, j + 3));
        mesh.triangle(coal(i, j), coal(i + 1, j), coal(i + 1, j + 1), shade, METAL);
        mesh.triangle(coal(i, j), coal(i + 1, j + 1), coal(i, j + 1), shade * 1.2f, METAL);
    }
    coupling(mesh, half);
}

void RailwayModels::buildWheels(ShapeMesh& driver, ShapeMesh& small){
    spokedWheels(driver, DRIVER, 14, CRANK);
    spokedWheels(small, SMALL_WHEEL, 10, 0.0f);
}

void RailwayModels::buildRods(ShapeMesh& side, ShapeMesh& main, ShapeMesh& piston){
    for (int i = 0; i < 2; ++i) rod(side, {0, 0, DRIVER_WHEELS[i]}, {0, 0, DRIVER_WHEELS[i + 1]}, 0.055f);
    rod(main, {0, 0, 0}, {0, 0, -MAIN_ROD}, 0.065f);
    piston.box({-0.07f, -0.13f, -0.16f}, {0.05f, 0.13f, 0.16f}, SHINE * 0.8f, METAL); // crosshead
    piston.tube({0, 0, -0.1f}, {0, 0, -1.05f}, 0.035f, 0.035f, SHINE * 1.2f, METAL, 10);
}

// A wooden coach with an open platform at both ends and a raised roof in the middle
void RailwayModels::buildCoach(ShapeMesh& mesh){
    const float wide = 1.36f, bottom = 0.98f, eaves = 3.04f, half = COACH * 0.5f - 0.42f, body = half - 0.92f;
    const V cream(0.55f, 0.47f, 0.33f), roof(0.085f, 0.088f, 0.092f);
    for (float s : {-1.0f, 1.0f}){
        mesh.quad({s * wide, bottom, -body}, {s * wide, bottom, body}, {s * wide, eaves, body}, {s * wide, eaves, -body}, V(0.0f), BODY);
        mesh.quad({-wide, bottom, s * body}, {wide, bottom, s * body}, {wide, eaves + 0.3f, s * body}, {-wide, eaves + 0.3f, s * body}, V(0.0f), BODY);
    }
    // --- roofs
    archedRoof(mesh, 1.50f, eaves - 0.02f, 0.46f, -half - 0.02f, half + 0.02f, roof);
    const float r0 = 3.34f, r1 = 3.72f, inner = body - 0.35f;
    for (float s : {-1.0f, 1.0f}){
        mesh.quad({s * 0.62f, r0, -inner}, {s * 0.62f, r0, inner}, {s * 0.62f, r1, inner}, {s * 0.62f, r1, -inner}, CRIMSON * 0.6f, PAINT);
        mesh.quad({-0.62f, r0, s * inner}, {0.62f, r0, s * inner}, {0.62f, r1 + 0.1f, s * inner}, {-0.62f, r1 + 0.1f, s * inner}, CRIMSON * 0.6f, PAINT);
        for (int i = 0; i < 12; ++i){
            const float z = (i - 5.5f) * 0.82f, x = s * 0.63f;
            mesh.quad({x, r0 + 0.17f, z - 0.27f}, {x, r0 + 0.17f, z + 0.27f}, {x, r1 - 0.05f, z + 0.27f}, {x, r1 - 0.05f, z - 0.27f}, WARM * 0.8f, GLASS);
        }
    }
    archedRoof(mesh, 0.74f, r1, 0.17f, -inner - 0.10f, inner + 0.10f, roof);
    for (float z : {-3.0f, 0.0f, 3.0f}){ // ventilators, and the pipe of the stove
        mesh.tube({0, r1 + 0.14f, z}, {0, r1 + 0.32f, z}, 0.07f, 0.07f, DARK * 2.0f, METAL, 10);
        mesh.tube({0, r1 + 0.30f, z}, {0, r1 + 0.36f, z}, 0.13f, 0.06f, DARK * 2.0f, METAL, 10);
    }
    // --- windows
    for (float s : {-1.0f, 1.0f}) for (int i = 0; i < 8; ++i){
        const float z = (i - 3.5f) * 1.34f;
        window(mesh, s, wide, z - 0.42f, z + 0.42f, 2.08f, 2.82f, WARM, cream);
        const float x = s * (wide + 0.031f);
        mesh.quad({x, 2.60f, z - 0.42f}, {x, 2.60f, z + 0.42f}, {x, 2.635f, z + 0.42f}, {x, 2.635f, z - 0.42f}, cream, PAINT);
    }
    for (float e : {-1.0f, 1.0f}){
        // --- the platform: door, railing with a gate, posts and steps
        mesh.quad({-0.42f, 1.10f, e * (body + 0.012f)}, {0.42f, 1.10f, e * (body + 0.012f)}, {0.42f, 3.0f, e * (body + 0.012f)}, {-0.42f, 3.0f, e * (body + 0.012f)}, V(0.13f, 0.040f, 0.018f), PAINT);
        windowAcross(mesh, e, e * (body + 0.014f) , -0.26f, 0.26f, 2.05f, 2.82f, WARM * 0.8f, cream);
        for (float s : {-1.0f, 1.0f}) windowAcross(mesh, e, e * body, s * 0.88f - 0.22f, s * 0.88f + 0.22f, 2.08f, 2.82f, WARM * 0.8f, cream);
        mesh.box({-1.30f, 0.98f, std::min(e * body, e * half)}, {1.30f, 1.09f, std::max(e * body, e * half)}, DARK * 2.0f, WOOD);
        const float z = e * (half - 0.05f);
        for (float x : {-1.28f, -0.45f, 0.45f, 1.28f}) mesh.tube({x, 1.05f, z}, {x, std::fabs(x) > 1.0f ? 3.12f : 2.02f, z}, 0.03f, 0.03f, DARK * 1.4f, METAL, 8);
        for (float s : {-1.0f, 1.0f}){
            mesh.tube({s * 0.45f, 2.02f, z}, {s * 1.28f, 2.02f, z}, 0.028f, 0.028f, BRASS, METAL, 8);
            for (int i = 1; i < 6; ++i) mesh.tube({s * (0.45f + 0.83f * i / 6.0f), 1.05f, z}, {s * (0.45f + 0.83f * i / 6.0f), 2.02f, z}, 0.012f, 0.012f, DARK * 1.4f, METAL, 5);
            for (float y : {0.42f, 0.72f}) mesh.box({std::min(s * 1.08f, s * 1.42f), y, std::min(e * (body + 0.1f), e * (half - 0.12f))}, {std::max(s * 1.08f, s * 1.42f), y + 0.045f, std::max(e * (body + 0.1f), e * (half - 0.12f))}, DARK * 2.0f, WOOD);
            mesh.box({s * 1.12f - 0.07f, 1.52f, std::min(z, z + e * 0.07f)}, {s * 1.12f + 0.07f, 1.70f, std::max(z, z + e * 0.07f)}, {1.0f, 0.04f, 0.02f}, LAMP);
        }
        coupling(mesh, e * half);
        wheels(mesh, e * BOGIE, 0.46f);
    }
    mesh.quad({-1.30f, bottom, -body}, {1.30f, bottom, -body}, {1.30f, bottom, body}, {-1.30f, bottom, body}, DARK, PAINT);
    for (float s : {-1.0f, 1.0f}){ // the beam below, with its rods
        mesh.box({s * 1.18f - 0.05f, 0.80f, -body}, {s * 1.18f + 0.05f, 0.98f, body}, DARK * 1.4f, PAINT);
        for (float e : {-1.0f, 1.0f}) mesh.tube({s * 1.18f, 0.80f, e * 2.9f}, {s * 1.18f, 0.46f, e * 1.1f}, 0.022f, 0.022f, DARK * 2.0f, METAL, 6);
        mesh.tube({s * 1.18f, 0.46f, -1.1f}, {s * 1.18f, 0.46f, 1.1f}, 0.022f, 0.022f, DARK * 2.0f, METAL, 6);
    }
    mesh.box({-0.7f, 0.50f, -1.0f}, {0.7f, 0.98f, 0.9f}, DARK * 1.4f, PAINT);
}
