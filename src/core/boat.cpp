#include "boat.h"
#include "engine_consts.h"
#include "villages.h"
#include "waves.h"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <cstddef>

namespace {
    glm::vec2 cross2(glm::vec2 v){ return {-v.y, v.x}; } // to the right of v, seen from above
}

Boat::~Boat(){
    if (!VAO) return;
    glDeleteVertexArrays(1, &VAO);
    glDeleteBuffers(1, &VBO);
}

void Boat::place(glm::vec2 p, float degrees){
    position = {p.x, waterHeight, p.y};
    heading = glm::radians(degrees);
    velocity = glm::vec2(0.0f);
    turn = engine = rudder = gas = wheel = 0.0f;
    pitch = roll = lift = pitchSpeed = rollSpeed = liftSpeed = 0.0f;
    placed = true;
    chase.reset();
}

float Boat::getSpeed() const{
    return glm::dot(velocity, glm::vec2(std::sin(heading), -std::cos(heading)));
}

glm::mat4 Boat::getMatrix() const{
    glm::mat4 m = glm::translate(glm::mat4(1.0f), position);
    m = glm::rotate(m, -heading, Y_AXIS);
    m = glm::rotate(m, pitch, X_AXIS);
    return glm::rotate(m, -roll, Z_AXIS);
}

void Boat::readKeys(GLFWwindow* window){
    auto down = [window](int a, int b){ return glfwGetKey(window, a) == GLFW_PRESS || glfwGetKey(window, b) == GLFW_PRESS; };
    steer((float)down(GLFW_KEY_W, GLFW_KEY_UP) - (float)down(GLFW_KEY_S, GLFW_KEY_DOWN),
          (float)down(GLFW_KEY_D, GLFW_KEY_RIGHT) - (float)down(GLFW_KEY_A, GLFW_KEY_LEFT));

    const bool pressed = glfwGetKey(window, GLFW_KEY_L) == GLFW_PRESS;
    if (pressed && !lightKeyDown) searchlight = !searchlight;
    lightKeyDown = pressed;
}

void Boat::update(float dt, float time){
    if (!placed) return;
    // small equal steps, so it doesn't handle differently when the frame rate changes
    dt = glm::clamp(dt, 0.0f, 0.25f);
    const int steps = (int)std::ceil(dt * 60.0f);
    aground = false;
    for (int i = 0; i < steps; ++i)
        step(dt / steps, time - dt + dt * (i + 1) / steps);
    gas = wheel = 0.0f;
}

void Boat::step(float dt, float time){
    auto approach = [dt](float rate){ return 1.0f - std::exp(-rate * dt); };
    engine += (gas - engine) * approach(1.8f);
    rudder += (wheel - rudder) * approach(3.5f);

    // --- the water brakes much more to the side than forwards
    const glm::vec2 bow(std::sin(heading), -std::cos(heading)), right = cross2(bow);
    float forwards = glm::dot(velocity, bow), sideways = glm::dot(velocity, right);
    const float POWER = 4.5f, SLOW = 0.10f;
    const float push = (POWER + SLOW * MAX_SPEED) * (engine > 0.0f ? engine : engine * 0.5f);
    const float before = forwards;
    forwards += (push - POWER * forwards * std::fabs(forwards) / (MAX_SPEED * MAX_SPEED) - SLOW * forwards) * dt;
    sideways *= std::exp(-1.5f * dt);
    velocity = bow * forwards + right * sideways;
    const float acceleration = (forwards - before) / dt;

    // the rudder needs water that flows past it. At low speed that comes from the propeller
    const float propeller = 0.38f * std::max(engine, 0.0f) * glm::smoothstep(7.0f, 1.0f, std::fabs(forwards));
    const float wanted = rudder * glm::clamp(forwards / TURN_RADIUS + propeller, -0.35f, 0.62f);
    turn += (wanted - turn) * approach(2.0f);
    heading = std::remainder(heading + turn * dt, glm::two_pi<float>());

    position.x += velocity.x * dt;
    position.z += velocity.y * dt;
    collide(dt);

    // --- floats on the waves
    const glm::vec2 p(position.x, position.z);
    auto wave = [&](glm::vec2 offset){ return Waves::height(p + offset, time, waveStrength); };
    const float front = wave(bow * 2.8f), back = wave(bow * -2.8f), starboard = wave(right), port = wave(-right);
    const float speed = glm::clamp(forwards / MAX_SPEED, -0.3f, 1.0f);
    const float wantedLift = 0.25f * (front + back + starboard + port) - 0.05f * speed * std::fabs(speed);
    // the bow comes up with the speed, and it leans into the curve
    const float wantedPitch = (front - back) / 5.6f + 0.040f * speed + 0.010f * glm::clamp(acceleration, -4.0f, 5.0f);
    const float wantedRoll = (port - starboard) * 0.5f * 0.8f + 0.020f * turn * forwards;

    auto spring = [dt](float& value, float& speed, float target, float stiffness, float damping){
        speed += ((target - value) * stiffness - speed * damping) * dt;
        value += speed * dt;
    };
    spring(lift, liftSpeed, wantedLift, 40.0f, 8.0f);
    spring(pitch, pitchSpeed, wantedPitch, 22.0f, 5.5f);
    spring(roll, rollSpeed, wantedRoll, 16.0f, 3.6f);
    position.y = waterHeight + lift;
}

// stops at the shore, at piers and at other boats
void Boat::collide(float dt){
    const glm::vec2 bow(std::sin(heading), -std::cos(heading)), right = cross2(bow);

    bool touched = false;
    auto pushBack = [&](glm::vec2 offset, glm::vec2 normal, float depth){
        position.x += normal.x * depth;
        position.z += normal.y * depth;
        const float into = glm::dot(velocity, normal);
        if (into < 0.0f) velocity -= normal * into;
        touched = true;
        // and turns away from what it has touched
        turn += glm::clamp(offset.x * normal.y - offset.y * normal.x, -3.0f, 3.0f) * std::min(-into, 4.0f) * 0.02f;
    };

    const glm::vec2 hull[] = {{0.0f, 3.6f}, {0.0f, -3.5f}, {1.0f, 1.8f}, {-1.0f, 1.8f}, {1.2f, -1.5f}, {-1.2f, -1.5f}};
    for (glm::vec2 h : hull){
        const glm::vec2 offset = right * h.x + bow * h.y, p = glm::vec2(position.x, position.z) + offset;
        const float excess = Village::height(p) - (waterHeight - DRAFT);
        if (excess <= 0.0f) continue;
        aground = true;
        const float r = 1.5f;
        const glm::vec2 uphill = glm::vec2(Village::height(p + glm::vec2(r, 0.0f), 6) - Village::height(p - glm::vec2(r, 0.0f), 6),
                                           Village::height(p + glm::vec2(0.0f, r), 6) - Village::height(p - glm::vec2(0.0f, r), 6)) / (2.0f * r);
        const float slope = glm::length(uphill);
        if (slope < 1e-4f) continue;
        pushBack(offset, -uphill / slope, std::min(excess / std::max(slope, 0.2f), 0.5f));
    }

    for (const Obstacle& o : obstacles){
        for (float along : {-2.8f, -1.4f, 0.0f, 1.4f, 2.8f}){
            const glm::vec2 offset = bow * along, p = glm::vec2(position.x, position.z) + offset;
            const glm::vec2 line = o.b - o.a;
            const float t = glm::clamp(glm::dot(p - o.a, line) / std::max(glm::dot(line, line), 1e-4f), 0.0f, 1.0f);
            const glm::vec2 away = p - (o.a + line * t);
            const float distance = glm::length(away), closest = o.radius + (std::fabs(along) > 2.0f ? 0.7f : 1.2f);
            if (distance < closest && distance > 1e-4f)
                pushBack(offset, away / distance, std::min(closest - distance, 0.5f));
        }
    }
    if (touched) velocity *= std::exp(-0.8f * dt); // it scrapes along
}

void Boat::moveCamera(Camera& camera, GLFWwindow* window, float dt){
    const glm::vec3 bow = getDirection();
    const glm::vec3 target = glm::vec3(position.x, waterHeight + 2.3f + lift * 0.5f, position.z);
    chase.follow(camera, window, target, std::atan2(bow.z, bow.x), glm::radians(-9.0f),
                 12.0f, glm::clamp(getSpeed() * 0.16f, 0.0f, 2.4f), 1.9f, dt);
    if (window && glfwGetKey(window, GLFW_KEY_C) == GLFW_PRESS)
        ChaseCamera::lookFrom(camera, target - Y_AXIS * 0.6f, bow * 8.5f - glm::cross(bow, Y_AXIS) * 4.5f + Y_AXIS * 1.0f);

    // not below the waves and not inside of a hill
    const float ground = std::max(Village::height({camera.position.x, camera.position.z}), waterHeight);
    camera.position.y = std::max(camera.position.y, ground + 0.9f);
}

void Boat::addLights(Lighting& lighting) const{
    const float on = glm::smoothstep(0.35f, 0.75f, std::max(lighting.night, lighting.storm));
    const glm::mat4 model = getMatrix();
    auto at = [&model](glm::vec3 p){ return glm::vec3(model * glm::vec4(p, 1.0f)); };

    // red on the left and green on the right like on the airplane, and a white one on the mast
    lighting.lampPos[0]   = at({-0.86f, 2.62f, -0.55f});
    lighting.lampColor[0] = on * 0.6f * glm::vec3(1.0f, 0.06f, 0.03f);
    lighting.lampPos[1]   = at({ 0.86f, 2.62f, -0.55f});
    lighting.lampColor[1] = on * 0.6f * glm::vec3(0.04f, 1.0f, 0.22f);
    lighting.lampPos[2]   = at({ 0.0f, 4.42f, 0.55f});
    lighting.lampColor[2] = on * glm::vec3(1.5f, 1.2f, 0.8f);

    lighting.beamPos = at({0.0f, 2.95f, -0.75f});
    lighting.beamDir = glm::normalize(glm::mat3(model) * glm::vec3(0.0f, -0.10f, -1.0f));
    lighting.beamStrength = searchlight ? 5.0f * on : 0.0f;
}

/*
Right is +x, up +y, the bow looks to -z and the waterline is at y = 0.
What the "color" means depends on the material, see boat_f.glsl.
*/
void Boat::createMesh(){
    enum Material {PAINT, GLASS, LAMP, WOOD, FLAG, HULL, DECK, RUBBER};
    struct Vertex{ glm::vec3 position, normal, color; float material; };
    std::vector<Vertex> mesh;
    using V = glm::vec3;
    const V white(0.62f, 0.62f, 0.58f), red(0.36f, 0.035f, 0.022f), wood(0.17f, 0.080f, 0.032f), dark(0.035f, 0.038f, 0.042f),
            orange(0.80f, 0.17f, 0.02f), steel(0.30f, 0.31f, 0.32f), yellow(0.62f, 0.36f, 0.03f);

    auto triangle = [&](V a, V b, V c, V color, float material){
        const V n = glm::normalize(glm::cross(b - a, c - a));
        for (V p : {a, b, c}) mesh.push_back({p, n, color, material});
    };
    auto quad = [&](V a, V b, V c, V d, V color, float material){
        triangle(a, b, c, color, material);
        triangle(a, c, d, color, material);
    };
    auto box = [&](V lo, V hi, V color, float material){
        auto p = [&](int x, int y, int z){ return V(x ? hi.x : lo.x, y ? hi.y : lo.y, z ? hi.z : lo.z); };
        quad(p(0,0,1), p(1,0,1), p(1,1,1), p(0,1,1), color, material);
        quad(p(1,0,0), p(0,0,0), p(0,1,0), p(1,1,0), color, material);
        quad(p(0,0,0), p(0,0,1), p(0,1,1), p(0,1,0), color, material);
        quad(p(1,0,1), p(1,0,0), p(1,1,0), p(1,1,1), color, material);
        quad(p(0,1,1), p(1,1,1), p(1,1,0), p(0,1,0), color, material);
        quad(p(0,0,0), p(1,0,0), p(1,0,1), p(0,0,1), color, material);
    };
    // a smooth surface over a grid. at(u, v) with both from 0 to 1
    auto surface = [&](int nu, int nv, auto at, auto colorAt, float material){
        auto vertex = [&](int i, int j){
            const float u = (float)i / nu, v = (float)j / nv, e = 1e-3f;
            const V a = at(std::min(u + e, 1.0f), v) - at(std::max(u - e, 0.0f), v), b = at(u, std::min(v + e, 1.0f)) - at(u, std::max(v - e, 0.0f));
            V n = glm::cross(a, b);
            n = glm::length(n) > 1e-12f ? glm::normalize(n) : V(0.0f, 1.0f, 0.0f);
            return Vertex{at(u, v), n, colorAt(u, v), material};
        };
        for (int i = 0; i < nu; ++i)
            for (int j = 0; j < nv; ++j)
                for (auto [x, y] : {std::pair(0, 0), {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}})
                    mesh.push_back(vertex(i + x, j + y));
    };
    auto tube = [&](V a, V b, float r0, float r1, V color, float material, int sides = 8){
        const V axis = glm::normalize(b - a), x = glm::normalize(glm::cross(axis, std::fabs(axis.y) > 0.9f ? X_AXIS : Y_AXIS)), y = glm::cross(axis, x);
        surface(sides, 1, [&](float u, float v){
            const float t = u * glm::two_pi<float>();
            return glm::mix(a, b, v) + (x * std::cos(t) + y * std::sin(t)) * glm::mix(r0, r1, v);
        }, [&](float, float){ return color; }, material);
    };
    auto ball = [&](V c, float r, V color, float material){
        surface(10, 7, [&](float u, float v){
            const float t = u * glm::two_pi<float>(), h = (v * 0.98f + 0.01f) * glm::pi<float>();
            return c + r * V(std::sin(h) * std::cos(t), std::cos(h), std::sin(h) * std::sin(t));
        }, [&](float, float){ return color; }, material);
    };
    auto ring = [&](V c, V x, V y, float r, float thick, V color, V stripes, float material){
        const V axis = glm::cross(x, y);
        surface(20, 8, [&](float u, float v){
            const float t = u * glm::two_pi<float>(), s = v * glm::two_pi<float>();
            const V out = x * std::cos(t) + y * std::sin(t);
            return c + out * (r + thick * std::cos(s)) + axis * (thick * std::sin(s));
        }, [&](float u, float){ return std::fmod(u * 4.0f, 1.0f) < 0.3f ? stripes : color; }, material);
    };

    // --- hull. t goes from the stern to the bow
    auto width = [](float t){ // half of it, at the rail
        const float x = std::max((t - 0.42f) / 0.58f, 0.0f);
        return WIDTH * 0.5f * (1.0f - std::pow(x, 2.4f)) * (0.88f + 0.12f * glm::smoothstep(0.0f, 0.35f, t));
    };
    auto rail = [](float t){ return 0.80f + 0.80f * std::pow(t, 2.3f) + 0.06f * (1.0f - t) * (1.0f - t); };
    auto along = [](float t, float up){ return LENGTH * (0.5f - t) - 0.55f * std::pow(t, 6.0f) * (up - 0.6f); }; // the bow leans forwards
    auto hull = [&](float t, float v, float side){
        const float keel = -DRAFT * (1.0f - 0.75f * std::pow(t, 7.0f));
        const float a = v * glm::half_pi<float>();
        const float up = std::pow(1.0f - std::cos(a), 0.9f);
        return V(side * width(t) * std::pow(std::sin(a), glm::mix(0.55f, 1.25f, t)), glm::mix(keel, rail(t), up), along(t, up));
    };
    for (float side : {-1.0f, 1.0f})
        surface(26, 14, [&](float u, float v){ return hull(side > 0 ? u : 1.0f - u, v, side); },
                [&](float u, float v){ const float t = side > 0 ? u : 1.0f - u; return V(rail(t) - hull(t, v, side).y, 0, 0); }, HULL);
    for (int i = 0; i < 14; ++i) // stern
        quad(hull(0, i / 14.0f, -1), hull(0, i / 14.0f, 1), hull(0, (i + 1) / 14.0f, 1), hull(0, (i + 1) / 14.0f, -1), {0.4f, 0, 0}, HULL);

    const float LOW = 0.42f; // the deck is that far below the rail
    auto inner = [&](float t, float down){ return std::max(width(t) - 0.13f, 0.0f) * (1.0f - 0.04f * down); };
    const int N = 26;
    for (int i = 0; i < N; ++i){
        const float a = 0.012f + 0.965f * i / N, b = 0.012f + 0.965f * (i + 1) / N;
        auto edge = [&](float t, float x, float y){ return V(x, y, along(t, 1.0f)); };
        for (float s : {-1.0f, 1.0f}){
            const float out0 = s * (width(a) + 0.05f), out1 = s * (width(b) + 0.05f), in0 = s * inner(a, 0), in1 = s * inner(b, 0);
            const float y0 = rail(a) + 0.05f, y1 = rail(b) + 0.05f;
            quad(edge(a, in0, y0), edge(a, out0, y0), edge(b, out1, y1), edge(b, in1, y1), wood, WOOD);
            quad(edge(a, out0, y0), edge(a, out0, y0 - 0.10f), edge(b, out1, y1 - 0.10f), edge(b, out1, y1), wood, WOOD);
            quad(edge(a, in0, y0), edge(a, s * inner(a, 1), y0 - LOW), edge(b, s * inner(b, 1), y1 - LOW), edge(b, in1, y1), white, PAINT);
        }
        quad(edge(a, -inner(a, 1), rail(a) - LOW + 0.05f), edge(a, inner(a, 1), rail(a) - LOW + 0.05f),
             edge(b, inner(b, 1), rail(b) - LOW + 0.05f), edge(b, -inner(b, 1), rail(b) - LOW + 0.05f), {0.20f, 0.125f, 0.065f}, DECK);
    }
    {
        const float w = width(0), z = LENGTH * 0.5f;
        box({-w - 0.05f, rail(0) - 0.05f, z - 0.13f}, {w + 0.05f, rail(0) + 0.05f, z + 0.03f}, wood, WOOD);
        quad({-w, rail(0) - LOW, z - 0.12f}, {-w, rail(0), z - 0.12f}, {w, rail(0), z - 0.12f}, {w, rail(0) - LOW, z - 0.12f}, white, PAINT);
    }

    // --- wheelhouse. boat_f.glsl knows this box for its shadow on the deck
    const float X = 0.80f, BACK = 1.05f, FRONT = -0.85f, FLOOR = 0.40f, TOP = 2.50f, SLANT = 0.22f;
    {
        const V a(-X, FLOOR, BACK), b(X, FLOOR, BACK), c(X, FLOOR, FRONT - SLANT), d(-X, FLOOR, FRONT - SLANT);
        const V e(-X, TOP, BACK), f(X, TOP, BACK), g(X, TOP, FRONT), h(-X, TOP, FRONT);
        quad(a, b, f, e, white, PAINT);
        quad(c, d, h, g, white, PAINT);
        quad(b, c, g, f, white, PAINT);
        quad(d, a, e, h, white, PAINT);
        box({-X - 0.14f, TOP, FRONT - 0.30f}, {X + 0.14f, TOP + 0.08f, BACK + 0.22f}, red, PAINT);
        box({-X - 0.015f, FLOOR + 0.92f, FRONT + 0.06f}, {X + 0.015f, FLOOR + 1.00f, BACK + 0.015f}, red, PAINT); // a line around it

        // a window with a frame. p is its lower left corner, seen from outside
        auto window = [&](V p, V right, V up){
            const V n = glm::normalize(glm::cross(right, up)), x = glm::normalize(right) * 0.045f, y = glm::normalize(up) * 0.045f;
            quad(p - x - y + n * 0.012f, p + right + x - y + n * 0.012f, p + right + up + x + y + n * 0.012f, p + up - x + y + n * 0.012f, wood, WOOD);
            quad(p + n * 0.022f, p + right + n * 0.022f, p + right + up + n * 0.022f, p + up + n * 0.022f, V(1.0f, 0.55f, 0.22f), GLASS);
        };
        const float y = FLOOR + 1.14f, tall = 0.70f;
        const float lean = SLANT / (TOP - FLOOR);
        for (int i = 0; i < 3; ++i) // front
            window({X - 0.08f - i * 0.51f, y, FRONT - SLANT + lean * 1.14f}, {-0.42f, 0, 0}, {0, tall, lean * tall});
        for (float z : {FRONT + 0.14f, FRONT + 0.98f}){
            window({X, y, z + 0.68f}, {0, 0, -0.68f}, {0, tall, 0});
            window({-X, y, z}, {0, 0, 0.68f}, {0, tall, 0});
        }
        window({-0.62f, y, BACK}, {0.42f, 0, 0}, {0, tall, 0});
        // the door
        box({0.02f, FLOOR + 0.04f, BACK}, {0.70f, FLOOR + 1.92f, BACK + 0.035f}, wood, WOOD);
        window({0.15f, y, BACK + 0.036f}, {0.42f, 0, 0}, {0, 0.60f, 0});
        ball({0.62f, FLOOR + 0.98f, BACK + 0.06f}, 0.035f, yellow, PAINT);
        ring({-0.41f, FLOOR + 0.52f, BACK + 0.05f}, X_AXIS, Y_AXIS, 0.24f, 0.062f, orange, white, PAINT);
        // lights
        for (float s : {-1.0f, 1.0f})
            box({s * 0.86f - 0.07f, TOP + 0.06f, -0.63f}, {s * 0.86f + 0.07f, TOP + 0.20f, -0.47f}, s < 0 ? V(1.0f, 0.05f, 0.03f) : V(0.04f, 1.0f, 0.2f), LAMP);
        tube({0, TOP + 0.08f, -0.66f}, {0, TOP + 0.33f, -0.66f}, 0.03f, 0.03f, steel, PAINT);
        tube({0, TOP + 0.45f, -0.52f}, {0, TOP + 0.45f, -0.78f}, 0.09f, 0.14f, steel, PAINT, 12);
        surface(12, 1, [&](float u, float v){ const float t = u * glm::two_pi<float>(); return V(0.13f * v * std::cos(t), TOP + 0.45f + 0.13f * v * std::sin(t), -0.77f); },
                [](float, float){ return V(1.0f, 0.92f, 0.76f); }, LAMP);
        // mast with a boom over the working deck
        tube({0, TOP, 0.55f}, {0, 4.35f, 0.55f}, 0.065f, 0.045f, wood, WOOD);
        box({-0.05f, 4.35f, 0.50f}, {0.05f, 4.48f, 0.60f}, {1.0f, 0.75f, 0.45f}, LAMP);
        tube({0, 2.75f, 0.62f}, {0, 3.55f, 3.15f}, 0.045f, 0.035f, wood, WOOD);
        tube({0, 4.25f, 0.55f}, {0, 3.53f, 3.12f}, 0.016f, 0.016f, dark, RUBBER, 4);
        for (float s : {-1.0f, 1.0f}) tube({0, 4.2f, 0.55f}, {s * 1.24f, 0.88f, 1.5f}, 0.016f, 0.016f, dark, RUBBER, 4);
        tube({0, 4.3f, 0.55f}, {0, rail(0.95f) + 0.1f, along(0.95f, 1)}, 0.016f, 0.016f, dark, RUBBER, 4);
        tube({0.42f, TOP, 0.75f}, {0.42f, TOP + 0.75f, 0.75f}, 0.075f, 0.075f, steel, PAINT); // exhaust
        tube({0.42f, TOP + 0.6f, 0.75f}, {0.42f, TOP + 0.78f, 0.75f}, 0.085f, 0.085f, dark, RUBBER);
    }

    // --- foredeck: hatch, bollard and a railing around the bow
    box({-0.42f, 0.4f, -2.35f}, {0.42f, 0.98f, -1.60f}, white, PAINT);
    box({-0.46f, 0.98f, -2.40f}, {0.46f, 1.04f, -1.55f}, wood, WOOD);
    tube({0, 0.8f, -2.95f}, {0, 1.32f, -2.95f}, 0.075f, 0.075f, steel, PAINT);
    tube({-0.2f, 1.2f, -2.95f}, {0.2f, 1.2f, -2.95f}, 0.045f, 0.045f, steel, PAINT);
    for (float s : {-1.0f, 1.0f}){
        V last(0.0f);
        for (int i = 0; i <= 8; ++i){
            const float t = 0.60f + 0.385f * i / 8.0f;
            const V foot(s * (width(t) - 0.04f), rail(t) + 0.04f, along(t, 1)), head = foot + V(-s * 0.03f, 0.50f, 0);
            if (i % 2 == 0) tube(foot, head, 0.018f, 0.018f, steel, PAINT, 6);
            if (i) tube(last, head, 0.020f, 0.020f, steel, PAINT, 6);
            last = head;
        }
        if (s < 0) for (float t : {0.985f}) tube({-width(t), rail(t) + 0.54f, along(t, 1)}, {width(t), rail(t) + 0.54f, along(t, 1)}, 0.020f, 0.020f, steel, PAINT, 6);
        // tyres along the hull
        for (float t : {0.12f, 0.34f, 0.56f})
            ring({s * (width(t) + 0.09f), rail(t) - 0.33f, along(t, 1)}, Z_AXIS, Y_AXIS, 0.17f, 0.075f, dark, dark, RUBBER);
    }

    // --- working deck: fish boxes, buoys, a winch and the flag
    const float D = rail(0.15f) - LOW + 0.05f;
    auto crate = [&](float x, float z, float y, V color){
        box({x, y, z}, {x + 0.62f, y + 0.26f, z + 0.42f}, color, PAINT);
        box({x + 0.05f, y + 0.262f, z + 0.05f}, {x + 0.57f, y + 0.264f, z + 0.37f}, dark, RUBBER);
    };
    const V blue(0.04f, 0.13f, 0.27f);
    crate(-1.02f, 1.35f, D, blue);
    crate(-1.02f, 1.82f, D, yellow);
    crate(-1.00f, 1.55f, D + 0.27f, blue);
    crate(-1.02f, 2.30f, D, blue);
    ball({0.86f, D + 0.22f, 3.02f}, 0.23f, orange, PAINT);
    ball({0.52f, D + 0.19f, 3.28f}, 0.20f, orange, PAINT);
    ball({0.93f, D + 0.19f, 2.55f}, 0.19f, white, PAINT);
    tube({0.35f, D + 0.32f, 1.72f}, {0.98f, D + 0.32f, 1.72f}, 0.15f, 0.15f, V(0.10f, 0.22f, 0.20f), RUBBER, 12);
    for (float x : {0.33f, 0.96f}) box({x, D, 1.50f}, {x + 0.05f, D + 0.52f, 1.94f}, steel, PAINT);
    ring({-0.25f, D + 0.06f, 3.05f}, X_AXIS, Z_AXIS, 0.26f, 0.06f, V(0.34f, 0.27f, 0.15f), V(0.34f, 0.27f, 0.15f), RUBBER);

    tube({-0.95f, 0.8f, 3.72f}, {-0.95f, 2.35f, 3.95f}, 0.022f, 0.018f, white, PAINT, 6);
    surface(12, 6, [&](float u, float v){ return V(-0.95f, 2.32f - v * 0.62f, 3.95f - v * 0.09f + u * 0.92f); },
            [](float u, float v){ return V(u, v, 0); }, FLAG);

    vertexCount = (int)mesh.size();
    glGenVertexArrays(1, &VAO);
    glGenBuffers(1, &VBO);
    glBindVertexArray(VAO);
    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(GL_ARRAY_BUFFER, mesh.size() * sizeof(Vertex), mesh.data(), GL_STATIC_DRAW);
    const int sizes[] = {3, 3, 3, 1};
    const size_t offsets[] = {offsetof(Vertex, position), offsetof(Vertex, normal), offsetof(Vertex, color), offsetof(Vertex, material)};
    for (int i = 0; i < 4; ++i){
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, sizes[i], GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsets[i]);
    }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void Boat::draw(Shader& shader){
    if (!placed) return;
    if (!VAO) createMesh();
    shader.setMatrix("model", getMatrix());
    shader.setFloat("wind", glm::clamp(getSpeed() / MAX_SPEED, 0.0f, 1.0f));
    glBindVertexArray(VAO);
    glDrawArrays(GL_TRIANGLES, 0, vertexCount);
    glBindVertexArray(0);
}
