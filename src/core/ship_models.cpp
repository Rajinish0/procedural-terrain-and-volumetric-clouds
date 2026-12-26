#include "ship_models.h"
#include "engine_consts.h"
#include <string>

namespace {
    using V = glm::vec3;
    constexpr float PAINT = ShapeMesh::PAINT, GLASS = ShapeMesh::GLASS, LAMP = ShapeMesh::LAMP, WOOD = ShapeMesh::WOOD, FLAG = ShapeMesh::FLAG,
                    HULL = ShapeMesh::HULL, DECK = ShapeMesh::DECK, RUBBER = ShapeMesh::RUBBER, TRIM = ShapeMesh::TRIM, SAIL = ShapeMesh::SAIL;

    // t goes from the stern (0) to the bow (1)
    struct Hull{
        float length, wide, draft;
        float narrow;         // where it begins to get narrower
        float stern;          // width at the stern
        float height, sheer;  // of the rail, and how much higher it is at the bow
        float lean;           // of the bow
        float deck;           // how far it is below the rail

        float width(float t) const { // half of it
            const float x = std::max((t - narrow) / (1.0f - narrow), 0.0f);
            return wide * 0.5f * (1.0f - std::pow(x, 2.2f)) * glm::mix(stern, 1.0f, glm::smoothstep(0.0f, narrow * 0.8f, t));
        }
        float rail(float t) const { return height + sheer * std::pow(t, 4.0f); }
        float along(float t, float up) const { return length * (0.5f - t) - lean * std::pow(t, 8.0f) * (up - 0.6f); }
        V at(float t, float v, float side) const {
            const float a = v * glm::half_pi<float>(), up = std::pow(1.0f - std::cos(a), 0.8f);
            return V(side * width(t) * std::pow(std::sin(a), glm::mix(0.40f, 1.1f, t * t)), glm::mix(-draft * (1.0f - 0.6f * std::pow(t, 8.0f)), rail(t), up), along(t, up));
        }
        void build(ShapeMesh& mesh, V inside, V planks) const {
            for (float side : {-1.0f, 1.0f})
                mesh.surface(30, 12, [&](float u, float v){ return at(side > 0 ? u : 1.0f - u, v, side); },
                             [&](float u, float v){ const float t = side > 0 ? u : 1.0f - u; return V(rail(t) - at(t, v, side).y, 0, 0); }, HULL);
            for (int i = 0; i < 12; ++i)
                mesh.quad(at(0, i / 12.0f, -1), at(0, i / 12.0f, 1), at(0, (i + 1) / 12.0f, 1), at(0, (i + 1) / 12.0f, -1), {0.4f, 0, 0}, HULL);
            for (int i = 0; i < 30; ++i){
                const float a = 0.985f * i / 30, b = 0.985f * (i + 1) / 30;
                auto inner = [&](float t){ return std::max(width(t) - 0.1f, 0.0f); };
                // the bow leans forwards, so the deck is shorter than the rail
                auto p = [&](float t, float x, float y){ return V(x, y, along(t, (y + draft) / (rail(t) + draft))); };
                mesh.quad(p(a, -inner(a), rail(a) - deck), p(a, inner(a), rail(a) - deck), p(b, inner(b), rail(b) - deck), p(b, -inner(b), rail(b) - deck), planks, DECK);
                for (float s : {-1.0f, 1.0f}){
                    mesh.quad(p(a, s * inner(a), rail(a)), p(a, s * (width(a) + 0.06f), rail(a)), p(b, s * (width(b) + 0.06f), rail(b)), p(b, s * inner(b), rail(b)), V(0.0f), TRIM);
                    mesh.quad(p(a, s * inner(a), rail(a)), p(a, s * inner(a), rail(a) - deck), p(b, s * inner(b), rail(b) - deck), p(b, s * inner(b), rail(b)), inside, PAINT);
                }
            }
        }
    };
}

// a small ferry with a saloon, an upper deck and a bridge
void ShipModels::buildFerry(ShapeMesh& ferry){
    const V white(0.64f, 0.64f, 0.61f), dark(0.035f, 0.038f, 0.042f), orange(0.80f, 0.17f, 0.02f), steel(0.42f, 0.43f, 0.44f),
            wood(0.17f, 0.080f, 0.032f), planks(0.20f, 0.125f, 0.065f), warm(1.0f, 0.60f, 0.28f), none(0.0f);
    const float L = FERRY.length;

    const Hull hull{L, FERRY.width, 1.0f, 0.62f, 0.90f, 1.55f, 0.95f, 1.3f, 0.45f};
    hull.build(ferry, white, planks);
    auto width = [&](float t){ return hull.width(t); };
    auto rail  = [&](float t){ return hull.rail(t); };
    auto along = [&](float t, float up){ return hull.along(t, up); };

    auto railing = [&](std::vector<V> corners, float height){
        for (size_t i = 0; i + 1 < corners.size(); ++i){
            const V a = corners[i], b = corners[i + 1], up(0, height, 0);
            const int posts = std::max((int)(glm::distance(a, b) / 1.3f), 1);
            for (float h : {0.5f, 1.0f}) ferry.tube(a + up * h, b + up * h, 0.028f, 0.028f, white, PAINT, 5);
            for (int k = 0; k <= posts; ++k){ const V p = glm::mix(a, b, (float)k / posts); ferry.tube(p, p + up, 0.028f, 0.028f, white, PAINT, 5); }
        }
    };

    // --- saloon with a row of windows
    const float X = 2.05f, F = -4.6f, B = 6.4f, Y0 = 1.05f, Y1 = 3.55f;
    ferry.box({-X, Y0, F}, {X, Y1, B}, white, PAINT);
    for (float s : {-1.0f, 1.0f})
        for (int i = 0; i < 8; ++i){
            const float z = F + 0.55f + i * 1.28f;
            ferry.box({s * X - 0.02f, Y0 + 1.15f, z}, {s * X + 0.02f, Y0 + 2.00f, z + 0.98f}, warm, GLASS);
        }
    for (int i = 0; i < 3; ++i) ferry.box({-1.75f + i * 1.22f, Y0 + 1.15f, F - 0.02f}, {-0.70f + i * 1.22f, Y0 + 2.00f, F + 0.02f}, warm, GLASS);
    ferry.box({-0.55f, Y0, B}, {0.55f, Y0 + 2.05f, B + 0.05f}, wood, WOOD);
    ferry.box({-X - 0.01f, Y0 + 0.62f, F - 0.01f}, {X + 0.01f, Y0 + 0.74f, B + 0.01f}, none, TRIM);

    // --- upper deck
    ferry.box({-X - 0.30f, Y1, F - 0.35f}, {X + 0.30f, Y1 + 0.12f, B + 1.2f}, white, PAINT);
    ferry.quad({-X - 0.2f, Y1 + 0.125f, B + 1.1f}, {X + 0.2f, Y1 + 0.125f, B + 1.1f}, {X + 0.2f, Y1 + 0.125f, F - 0.25f}, {-X - 0.2f, Y1 + 0.125f, F - 0.25f}, planks, DECK);
    railing({{-X - 0.2f, Y1 + 0.12f, -1.6f}, {-X - 0.2f, Y1 + 0.12f, B + 1.1f}, {X + 0.2f, Y1 + 0.12f, B + 1.1f}, {X + 0.2f, Y1 + 0.12f, -1.6f}}, 0.95f);
    for (float s : {-1.0f, 1.0f}) ferry.tube({s * (X + 0.15f), rail(0.05f) - 0.4f, B + 1.0f}, {s * (X + 0.15f), Y1, B + 1.0f}, 0.05f, 0.05f, white, PAINT);
    for (int i = 0; i < 3; ++i) // benches
        ferry.box({-0.9f, Y1 + 0.45f, 2.9f + i * 1.3f}, {0.9f, Y1 + 0.53f, 3.3f + i * 1.3f}, wood, WOOD);

    // --- bridge, slanted at the front
    {
        const float x = 1.55f, f = F + 0.35f, b = F + 3.0f, y = Y1 + 0.12f, top = y + 2.15f, lean = 0.35f;
        const V A(-x, y, b), C(x, y, b), D(x, y, f - lean * 0.2f), E(-x, y, f - lean * 0.2f), a(-x, top, b), c(x, top, b), d(x, top, f + lean), e(-x, top, f + lean);
        ferry.quad(A, C, c, a, white, PAINT);
        ferry.quad(D, E, e, d, white, PAINT);
        ferry.quad(C, D, d, c, white, PAINT);
        ferry.quad(E, A, a, e, white, PAINT);
        const V n = glm::normalize(glm::cross(E - D, d - D)) * 0.02f;
        for (int i = 0; i < 4; ++i){
            auto p = [&](float u, float v){ return glm::mix(glm::mix(D, E, u), glm::mix(d, e, u), v) + n; };
            const float u = 0.03f + i * 0.243f;
            ferry.quad(p(u, 0.48f), p(u + 0.215f, 0.48f), p(u + 0.215f, 0.90f), p(u, 0.90f), warm * 0.4f, GLASS);
        }
        for (float s : {-1.0f, 1.0f})
            for (int i = 0; i < 2; ++i)
                ferry.box({s * x - 0.02f, y + 1.03f, f + 0.5f + i * 1.1f}, {s * x + 0.02f, y + 1.93f, f + 1.4f + i * 1.1f}, warm * 0.4f, GLASS);
        ferry.box({-x - 0.2f, top, f - 0.05f}, {x + 0.2f, top + 0.12f, b + 0.25f}, none, TRIM);
        // position lights, mast and radar
        for (float s : {-1.0f, 1.0f})
            ferry.box({s * (x + 0.12f) - 0.08f, top - 0.35f, f + 0.55f}, {s * (x + 0.12f) + 0.08f, top - 0.15f, f + 0.8f}, s < 0 ? V(1.0f, 0.05f, 0.03f) : V(0.04f, 1.0f, 0.2f), LAMP);
        ferry.tube({0, top, -1.9f}, {0, 7.85f, -1.9f}, 0.08f, 0.05f, white, PAINT);
        ferry.box({-0.07f, 7.85f, -1.97f}, {0.07f, 8.0f, -1.83f}, {1.0f, 0.75f, 0.45f}, LAMP);
        ferry.box({-0.65f, 7.0f, -2.02f}, {0.65f, 7.12f, -1.88f}, white, PAINT);
    }

    // --- funnel, and a small lifeboat on each side
    ferry.tube({0, Y1 + 0.1f, 1.3f}, {0, Y1 + 2.1f, 1.55f}, 0.62f, 0.52f, none, TRIM, 14);
    ferry.tube({0, Y1 + 1.35f, 1.45f}, {0, Y1 + 1.65f, 1.49f}, 0.575f, 0.565f, white, PAINT, 14);
    ferry.tube({0, Y1 + 2.08f, 1.55f}, {0, Y1 + 2.3f, 1.57f}, 0.55f, 0.55f, dark, RUBBER, 14);
    for (float s : {-1.0f, 1.0f}){
        ferry.surface(10, 8, [&](float u, float v){
            const float t = u * glm::two_pi<float>(), h = (v * 0.98f + 0.01f) * glm::pi<float>();
            return V(s * 1.62f, Y1 + 0.95f, 0.9f) + V(0.42f * std::sin(h) * std::cos(t), 0.38f * std::sin(h) * std::sin(t), -1.35f * std::cos(h));
        }, [&](float, float){ return orange; }, PAINT);
        for (float z : {0.1f, 1.7f}) ferry.tube({s * 1.62f, Y1 + 0.1f, z}, {s * 1.62f, Y1 + 0.7f, z}, 0.05f, 0.05f, steel, PAINT);
    }
    for (float s : {-1.0f, 1.0f})
        for (float t : {0.15f, 0.35f, 0.55f})
            ferry.ring({s * (width(t) + 0.10f), rail(t) - 0.55f, along(t, 1)}, Z_AXIS, Y_AXIS, 0.26f, 0.11f, dark, dark, RUBBER);

    ferry.tube({0, rail(0) - 0.4f, L * 0.5f - 0.1f}, {0, rail(0) + 2.0f, L * 0.5f + 0.35f}, 0.035f, 0.028f, white, PAINT, 6);
    ferry.surface(12, 6, [&](float u, float v){ return V(0, rail(0) + 1.95f - v * 0.8f, L * 0.5f + 0.35f - v * 0.15f + u * 1.2f); },
                  [](float u, float v){ return V(u, v, 0); }, FLAG);
}

// a coaster: the bridge is at the back, containers and timber lie in front of it
void ShipModels::buildFreighter(ShapeMesh& mesh){
    const V white(0.60f, 0.60f, 0.56f), dark(0.035f, 0.038f, 0.042f), steel(0.30f, 0.31f, 0.32f), yellow(0.62f, 0.36f, 0.03f), wood(0.17f, 0.080f, 0.032f),
            floor(0.13f, 0.055f, 0.040f), warm(1.0f, 0.60f, 0.28f), orange(0.80f, 0.17f, 0.02f), none(0.0f);
    const float L = FREIGHTER.length;
    const Hull hull{L, FREIGHTER.width, 1.2f, 0.72f, 0.88f, 1.75f, 1.35f, 1.6f, 0.55f};
    hull.build(mesh, white * 0.8f, floor);
    const float D = 1.20f; // deck

    // --- cargo in three rows
    const V colors[] = {{0.30f, 0.045f, 0.030f}, {0.045f, 0.13f, 0.24f}, {0.55f, 0.28f, 0.04f}, {0.06f, 0.18f, 0.12f}, {0.36f, 0.36f, 0.34f}, {0.045f, 0.22f, 0.26f}};
    auto container = [&](float x, float y, float z, V c){
        const float w = 1.75f, h = 1.55f, l = 3.9f;
        mesh.box({x, y, z}, {x + w, y + h, z + l}, c, PAINT);
        for (int i = 0; i < 9; ++i){ // corrugated
            const float q = z + 0.22f + i * 0.41f;
            mesh.box({x - 0.03f, y + 0.12f, q}, {x + w + 0.03f, y + h - 0.12f, q + 0.17f}, c * 0.8f, PAINT);
        }
        for (float e : {z - 0.02f, z + l - 0.04f}) mesh.box({x + 0.84f, y + 0.08f, e}, {x + 0.91f, y + h - 0.08f, e + 0.06f}, dark, RUBBER);
    };
    container(-1.85f, D, 1.0f, colors[0]);  container(0.10f, D, 1.0f, colors[1]);
    container(-1.85f, D, -3.3f, colors[2]); container(0.10f, D, -3.3f, colors[4]);
    container(-0.9f, D + 1.57f, 1.0f, colors[3]);
    container(-1.75f, D + 1.57f, -3.3f, colors[5]);
    for (int layer = 0; layer < 3; ++layer) // logs
        for (int i = 0; i < 6 - layer; ++i)
            mesh.tube({-1.25f + 0.25f * layer + i * 0.5f, D + 0.25f + layer * 0.43f, -7.4f}, {-1.25f + 0.25f * layer + i * 0.5f, D + 0.25f + layer * 0.43f, -3.9f}, 0.24f, 0.22f, wood * (1.0f + 0.25f * ((i + layer) % 3)), WOOD, 8);

    // --- crane
    mesh.tube({0, D, 5.15f}, {0, 6.4f, 5.15f}, 0.20f, 0.15f, yellow, PAINT, 10);
    mesh.tube({0, 5.2f, 5.0f}, {0, 6.3f, -1.6f}, 0.13f, 0.08f, yellow, PAINT);
    mesh.tube({0, 6.35f, 5.15f}, {0, 6.3f, -1.5f}, 0.02f, 0.02f, dark, RUBBER, 4);
    mesh.tube({0, 6.25f, -1.5f}, {0, 5.0f, -1.5f}, 0.02f, 0.02f, dark, RUBBER, 4);

    // --- deckhouse with two floors and the bridge
    const float X = 2.0f, F = 5.9f, B = 9.4f;
    mesh.box({-X, D, F}, {X, 3.7f, B}, white, PAINT);
    mesh.box({-X - 0.35f, 3.7f, F - 0.3f}, {X + 0.35f, 3.8f, B + 0.35f}, white, PAINT);
    mesh.box({-X + 0.15f, 3.8f, F}, {X - 0.15f, 5.7f, B - 0.9f}, white, PAINT);
    mesh.box({-X - 0.1f, 5.7f, F - 0.25f}, {X + 0.1f, 5.82f, B - 0.7f}, none, TRIM);
    for (int i = 0; i < 4; ++i) mesh.box({-1.68f + i * 0.86f, 4.65f, F - 0.02f}, {-0.90f + i * 0.86f, 5.45f, F + 0.02f}, warm * 0.4f, GLASS);
    for (float s : {-1.0f, 1.0f}){
        for (int i = 0; i < 2; ++i) mesh.box({s * (X - 0.15f) - 0.02f, 4.65f, F + 0.2f + i * 1.15f}, {s * (X - 0.15f) + 0.02f, 5.45f, F + 1.2f + i * 1.15f}, warm * 0.4f, GLASS);
        for (int i = 0; i < 3; ++i) mesh.box({s * X - 0.02f, 2.45f, F + 0.4f + i * 1.0f}, {s * X + 0.02f, 3.05f, F + 0.95f + i * 1.0f}, warm, GLASS);
        mesh.box({s * (X + 0.2f) - 0.08f, 5.35f, F + 0.1f}, {s * (X + 0.2f) + 0.08f, 5.55f, F + 0.3f}, s < 0 ? V(1.0f, 0.05f, 0.03f) : V(0.04f, 1.0f, 0.2f), LAMP);
        for (float h : {0.45f, 0.85f}) mesh.tube({s * (X + 0.28f), 3.8f + h, F - 0.2f}, {s * (X + 0.28f), 3.8f + h, B + 0.3f}, 0.025f, 0.025f, white, PAINT, 5);
        for (int i = 0; i < 5; ++i) mesh.tube({s * (X + 0.28f), 3.8f, F - 0.2f + i * 0.97f}, {s * (X + 0.28f), 4.65f, F - 0.2f + i * 0.97f}, 0.025f, 0.025f, white, PAINT, 5);
        mesh.ring({s * (X + 0.05f), 2.0f, B - 0.4f}, Z_AXIS, Y_AXIS, 0.28f, 0.07f, orange, white, PAINT);
    }
    // funnel and mast
    mesh.box({-0.75f, 3.8f, B - 0.8f}, {0.75f, 6.2f, B + 0.1f}, none, TRIM);
    mesh.box({-0.77f, 5.3f, B - 0.82f}, {0.77f, 5.7f, B + 0.12f}, white, PAINT);
    mesh.tube({0, 6.2f, B - 0.35f}, {0, 6.6f, B - 0.35f}, 0.22f, 0.22f, dark, RUBBER);
    mesh.tube({0, 5.8f, 7.0f}, {0, 8.2f, 7.0f}, 0.07f, 0.05f, white, PAINT);
    mesh.box({-0.07f, 8.2f, 6.93f}, {0.07f, 8.34f, 7.07f}, {1.0f, 0.75f, 0.45f}, LAMP);
    mesh.box({-0.7f, 7.2f, 6.92f}, {0.7f, 7.32f, 7.06f}, white, PAINT);
    // foremast
    mesh.tube({0, hull.rail(0.9f) - 0.5f, hull.along(0.9f, 1)}, {0, 5.6f, hull.along(0.9f, 1)}, 0.07f, 0.05f, steel, PAINT);
    mesh.box({-0.07f, 5.6f, hull.along(0.9f, 1) - 0.07f}, {0.07f, 5.74f, hull.along(0.9f, 1) + 0.07f}, {1.0f, 0.75f, 0.45f}, LAMP);

    mesh.tube({0, hull.rail(0) - 0.4f, L * 0.5f - 0.1f}, {0, hull.rail(0) + 1.8f, L * 0.5f + 0.3f}, 0.035f, 0.028f, white, PAINT, 6);
    mesh.surface(12, 6, [&](float u, float v){ return V(0, hull.rail(0) + 1.75f - v * 0.75f, L * 0.5f + 0.3f - v * 0.13f + u * 1.1f); },
                 [](float u, float v){ return V(u, v, 0); }, FLAG);
}

void ShipModels::buildSailboat(ShapeMesh& mesh){
    const V white(0.64f, 0.64f, 0.61f), dark(0.035f, 0.038f, 0.042f), steel(0.42f, 0.43f, 0.44f), wood(0.22f, 0.105f, 0.042f), teak(0.27f, 0.165f, 0.085f),
            warm(1.0f, 0.60f, 0.28f), cloth(0.80f, 0.78f, 0.71f);
    const Hull hull{SAILBOAT.length, SAILBOAT.width, 0.65f, 0.38f, 0.70f, 0.85f, 0.45f, 1.5f, 0.10f};
    hull.build(mesh, white, teak);

    // --- cabin and cockpit
    auto roof = [](float z){ return 1.42f - 0.05f * (z + 1.5f) * 0.3f; };
    const float X = 0.80f, F = -1.9f, B = 1.5f;
    mesh.quad({-X, 0.75f, B}, {X, 0.75f, B}, {X * 0.86f, roof(B), B}, {-X * 0.86f, roof(B), B}, white, PAINT);
    mesh.quad({X * 0.7f, 0.75f, F}, {-X * 0.7f, 0.75f, F}, {-X * 0.6f, roof(F), F + 0.55f}, {X * 0.6f, roof(F), F + 0.55f}, white, PAINT);
    mesh.quad({-X * 0.86f, roof(B), B}, {X * 0.86f, roof(B), B}, {X * 0.6f, roof(F), F + 0.55f}, {-X * 0.6f, roof(F), F + 0.55f}, white, PAINT);
    for (float s : {-1.0f, 1.0f}){
        const V a(s * X, 0.75f, B), b(s * X * 0.7f, 0.75f, F), c(s * X * 0.6f, roof(F), F + 0.55f), d(s * X * 0.86f, roof(B), B);
        mesh.quad(a, b, c, d, white, PAINT);
        auto p = [&](float u, float v){ return glm::mix(glm::mix(a, b, u), glm::mix(d, c, u), v) + V(s * 0.012f, 0.004f, 0); };
        for (float u : {0.10f, 0.40f, 0.66f}) mesh.quad(p(u, 0.38f), p(u + 0.20f, 0.38f), p(u + 0.20f, 0.78f), p(u, 0.78f), warm, GLASS);
        // coaming around the cockpit
        mesh.box({s * 0.85f - 0.06f, 0.75f, B}, {s * 0.85f + 0.06f, 1.12f, 3.7f}, wood, WOOD);
    }
    mesh.box({-0.32f, 0.85f, B}, {0.32f, 1.36f, B + 0.03f}, wood, WOOD);
    mesh.box({-0.79f, 0.76f, 1.9f}, {-0.42f, 0.98f, 3.6f}, teak, WOOD);
    mesh.box({0.42f, 0.76f, 1.9f}, {0.79f, 0.98f, 3.6f}, teak, WOOD);
    mesh.ring({0, 1.35f, 3.15f}, X_AXIS, Y_AXIS, 0.36f, 0.025f, steel, steel, PAINT);
    mesh.tube({0, 0.75f, 3.2f}, {0, 1.35f, 3.2f}, 0.07f, 0.05f, white, PAINT);

    // --- mast, boom and stays
    const V top(0, 12.0f, -0.55f), bow(0, hull.rail(0.97f), hull.along(0.97f, 1)), stern(0, hull.rail(0), SAILBOAT.length * 0.5f);
    const V tack(0, 2.05f, -0.45f), clew(0.42f, 2.15f, 3.35f);
    mesh.tube({0, 0.8f, -0.55f}, top, 0.075f, 0.045f, wood, WOOD);
    mesh.tube(tack, clew, 0.055f, 0.045f, wood, WOOD);
    mesh.tube(top, bow, 0.014f, 0.014f, steel, PAINT, 4);
    mesh.tube(top, stern, 0.012f, 0.012f, steel, PAINT, 4);
    for (float s : {-1.0f, 1.0f}){
        mesh.tube({s * 0.75f, 7.2f, -0.5f}, {0, 7.2f, -0.55f}, 0.025f, 0.03f, wood, WOOD, 5);
        mesh.tube(top, {s * 0.75f, 7.2f, -0.5f}, 0.012f, 0.012f, steel, PAINT, 4);
        mesh.tube({s * 0.75f, 7.2f, -0.5f}, {s * 1.36f, 0.95f, -0.4f}, 0.012f, 0.012f, steel, PAINT, 4);
        // railing
        V last(0.0f);
        for (int i = 0; i <= 9; ++i){
            const float t = 0.03f + 0.93f * i / 9.0f;
            const V foot(s * (hull.width(t) - 0.03f), hull.rail(t), hull.along(t, 1)), head = foot + V(0, 0.55f, 0);
            mesh.tube(foot, head, 0.014f, 0.014f, steel, PAINT, 5);
            if (i) mesh.tube(last, head, 0.010f, 0.010f, steel, PAINT, 4);
            last = head;
        }
    }
    mesh.box({-0.05f, 12.0f, -0.60f}, {0.05f, 12.12f, -0.50f}, {1.0f, 0.9f, 0.7f}, LAMP);

    // --- sails, filled by the wind. color.x and y are only used for the seams
    auto sail = [&](V corner, V back, V head, float belly, float roach){
        mesh.surface(12, 18, [&](float u, float v){
            const V front = glm::mix(corner, head, v), rear = glm::mix(back, head, v) + V(0, 0, roach * std::sin(v * glm::pi<float>()));
            const float deep = belly * std::sin(std::pow(u, 0.8f) * glm::pi<float>()) * (1.0f - v) * (0.35f + 0.65f * std::sin(std::min(v * 2.0f + 0.35f, 1.0f) * glm::half_pi<float>()));
            return glm::mix(front, rear, u) + V(deep, 0, 0);
        }, [&](float, float v){ return cloth * (std::fmod(v * 9.0f, 1.0f) < 0.5f ? 1.0f : 0.96f); }, SAIL);
    };
    sail(tack + V(0, 0.08f, 0.02f), clew + V(0, 0.06f, 0), {0, 11.7f, -0.48f}, 0.55f, 0.55f);
    sail(glm::mix(bow, top, 0.05f), {0.75f, 1.75f, 0.35f}, glm::mix(bow, top, 0.86f), 0.60f, -0.15f);
}
