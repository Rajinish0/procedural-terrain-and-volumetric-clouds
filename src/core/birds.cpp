#include "birds.h"
#include "engine_consts.h"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <cstddef>

namespace {
    constexpr float CRUISE = 13.0f, MIN_SPEED = 9.0f, MAX_SPEED = 18.0f, PANIC_SPEED = 27.0f;
    constexpr float SEPARATION = 4.0f;     // they don't like to be closer than this
    constexpr float MAX_HEIGHT = 118.0f;   // just below the clouds
    constexpr float TERRAIN_SIZE = 200.0f; // world units per unit of noise, see generateChunkData

    glm::vec2 fromAngle(float a){ return {std::cos(a), std::sin(a)}; }

    float approach(float value, float target, float rate, float dt){
        return target + (value - target) * std::exp(-rate * dt);
    }
}

Birds::Birds(float waterHeight, unsigned int seed)
    :waterHeight(waterHeight), generator(seed), flocks(FLOCKS)
{
    for (int i = 0; i < FLOCKS; ++i)
        flocks[i].bedtime = glm::mix(0.03f, 0.11f, (float)i / (FLOCKS - 1));
}

Birds::~Birds(){
    if (!VAO) return;
    glDeleteVertexArrays(1, &VAO);
    glDeleteBuffers(1, &meshBuffer);
    glDeleteBuffers(1, &instanceBuffer);
}

float Birds::random(float from, float to){
    return std::uniform_real_distribution<float>(from, to)(generator);
}

float Birds::ground(glm::vec2 world) const{
    return perlin.terrainHeight(world.x / TERRAIN_SIZE, world.y / TERRAIN_SIZE, 5) * REngine::MAX_TERRAIN_HEIGHT;
}

void Birds::spawn(Flock& flock, glm::vec3 airplane){
    // in front of the airplane, it is faster than the birds
    const bool moving = glm::length(glm::vec2(airplaneVel.x, airplaneVel.z)) > 1.0f;
    const float ahead = std::atan2(airplaneVel.z, airplaneVel.x);

    // look for a place over a valley or the water
    glm::vec2 place(0.0f);
    float lowest = 1e9f;
    for (int i = 0; i < 6; ++i){
        const float angle = moving ? ahead + random(-0.8f, 0.8f) : random(0.0f, glm::two_pi<float>());
        const float distance = started ? random(210.0f, 310.0f) : random(60.0f, 300.0f);
        const glm::vec2 p = glm::vec2(airplane.x, airplane.z) + fromAngle(angle) * distance;
        const float h = ground(p);
        if (h < lowest){ lowest = h; place = p; }
    }

    flock.kind = lowest < 25.0f && random(0.0f, 1.0f) < 0.7f ? GULL : RAVEN;
    flock.clearance = flock.kind == GULL ? random(9.0f, 26.0f) : random(16.0f, 40.0f);
    flock.heading = random(0.0f, glm::two_pi<float>());
    flock.turn = 0.0f;
    flock.fade = 0.0f;
    flock.present = true;

    const glm::vec2 dir = fromAngle(flock.heading);
    flock.birds.resize(flock.kind == GULL ? (int)random(10.0f, 19.0f) : (int)random(5.0f, 11.0f));
    for (Bird& b : flock.birds){
        const glm::vec2 p = place + glm::vec2(random(-9.0f, 9.0f), random(-9.0f, 9.0f));
        b.pos = glm::vec3(p.x, std::max(ground(p), waterHeight) + flock.clearance + random(-3.0f, 3.0f), p.y);
        b.vel = glm::vec3(dir.x, 0.0f, dir.y) * CRUISE;
        b.bank = 0.0f;
        b.phase = random(0.0f, glm::two_pi<float>());
        b.flapping = 1.0f;
        b.size = (flock.kind == GULL ? 1.10f : 0.95f) * random(0.88f, 1.12f);
        b.seed = random(0.0f, 100.0f);
    }
}

void Birds::scare(glm::vec3 from){
    for (Flock& flock : flocks){
        if (!flock.present || flock.birds.empty() || glm::distance(flock.birds[0].pos, from) > 220.0f) continue;
        flock.scared = random(3.5f, 5.5f);
        flock.danger = {from.x, from.z};
        for (Bird& b : flock.birds) b.vel += glm::vec3(random(-3.0f, 3.0f), random(1.0f, 5.0f), random(-3.0f, 3.0f));
    }
}

void Birds::move(Flock& flock, float dt, glm::vec3 airplane, bool leaving){
    glm::vec3 middle(0.0f);
    for (const Bird& b : flock.birds) middle += b.pos;
    middle /= (float)flock.birds.size();

    // wander around, but turn towards the lower side: this way they follow the valleys
    const glm::vec2 here(middle.x, middle.z);
    float turn = 0.22f * std::sin(time * 0.13f + flock.bedtime * 400.0f);
    const bool scared = flock.scared > 0.0f;
    flock.scared = std::max(flock.scared - dt, 0.0f);
    if (leaving || scared){
        const glm::vec2 away = here - (scared ? flock.danger : glm::vec2(airplane.x, airplane.z));
        turn = (scared ? 1.7f : 0.6f) * std::sin(std::atan2(away.y, away.x) - flock.heading);
    }
    else {
        // most of them like to have a look at the airplane, and cross its way
        const glm::vec2 way = glm::vec2(airplane.x + airplaneVel.x * 2.0f, airplane.z + airplaneVel.z * 2.0f) - here;
        turn += 0.25f * glm::smoothstep(50.0f, 140.0f, glm::length(way)) * std::sin(std::atan2(way.y, way.x) - flock.heading);
    }
    const float front = ground(here + fromAngle(flock.heading) * 32.0f);
    const float left  = ground(here + fromAngle(flock.heading - 0.7f) * 30.0f);
    const float right = ground(here + fromAngle(flock.heading + 0.7f) * 30.0f);
    turn += glm::clamp((left - right) * 0.025f, -0.7f, 0.7f) * glm::smoothstep(10.0f, 50.0f, std::max(front, std::max(left, right)));
    flock.turn = approach(flock.turn, turn, 1.5f, dt);
    flock.heading += flock.turn * dt;
    const glm::vec2 dir = fromAngle(flock.heading);
    const float lowest = std::max(std::max(front, ground(here)), waterHeight);
    const float height = std::min((scared ? 16.0f : 0.0f) + std::max(lowest + flock.clearance, glm::mix(lowest + flock.clearance, airplane.y, 0.65f)), MAX_HEIGHT);

    for (Bird& b : flock.birds){
        glm::vec3 wanted(dir.x * CRUISE, glm::clamp((height - middle.y) * 0.35f, -4.0f, 5.0f), dir.y * CRUISE);
        if (scared) wanted *= 1.5f;
        glm::vec3 acc = (wanted - b.vel) * 0.9f + (middle - b.pos) * 0.16f;

        for (const Bird& other : flock.birds){
            const glm::vec3 d = b.pos - other.pos;
            const float dist2 = glm::dot(d, d);
            if (&other != &b && dist2 < SEPARATION * SEPARATION)
                acc += d / (dist2 + 0.05f) * (SEPARATION - std::sqrt(dist2)) * 4.0f;
        }

        // everyone has an own mind
        acc += glm::vec3(std::sin(time * 0.71f + b.seed), 0.6f * std::sin(time * 0.53f + b.seed * 1.7f),
                         std::sin(time * 0.62f + b.seed * 2.3f)) * 2.2f;

        // get out of the way of the airplane before it is there
        bool panic = scared;
        const glm::vec3 toBird = b.pos - airplane, relative = b.vel - airplaneVel;
        const float meeting = -glm::dot(toBird, relative) / (glm::dot(relative, relative) + 0.01f);
        if (meeting > -0.3f && meeting < 2.2f){
            glm::vec3 miss = toBird + relative * std::max(meeting, 0.0f);
            const float distance = glm::length(miss);
            if (distance < 13.0f){
                miss = distance > 0.1f ? miss / distance : glm::vec3(0.0f, 1.0f, 0.0f);
                acc += miss * (13.0f - distance) * 7.0f;
                panic = true;
            }
        }

        const float floor = std::max(ground({b.pos.x, b.pos.z}), waterHeight);
        if (b.pos.y < floor + 6.0f) acc.y += (floor + 6.0f - b.pos.y) * 7.0f;

        b.vel += acc * dt;
        const float speed = glm::length(b.vel);
        b.vel *= glm::clamp(speed, MIN_SPEED, panic ? PANIC_SPEED : std::max(MAX_SPEED, speed - 12.0f * dt)) / speed;
        b.vel.y = glm::clamp(b.vel.y, -0.6f * speed, 0.6f * speed);
        b.pos += b.vel * dt;
        b.pos.y = std::max(b.pos.y, std::max(ground({b.pos.x, b.pos.z}), waterHeight) + 1.0f);

        // lean into the turn
        const glm::vec3 side = glm::normalize(glm::vec3(-b.vel.z, 0.0f, b.vel.x));
        b.bank = approach(b.bank, glm::clamp(std::atan(glm::dot(acc, side) / 9.81f), -1.1f, 1.1f), 4.0f, dt);

        // the wings beat when it climbs, in between it glides for a while
        const float often = flock.kind == GULL ? 0.0f : 0.35f;
        const bool flap = panic || b.vel.y > 1.2f || std::sin(time * 0.8f + b.seed * 3.1f) > often;
        b.flapping = approach(b.flapping, flap ? 1.0f : 0.06f, 3.0f, dt);
        b.phase += dt * glm::two_pi<float>() * (panic ? 4.6f : 3.0f + 0.5f * std::sin(b.seed));
        if (b.phase > glm::two_pi<float>()) b.phase -= glm::two_pi<float>();
    }
}

void Birds::update(float dt, glm::vec3 airplane, float sunHeight){
    instances.clear();
    dt = glm::clamp(dt, 0.0f, 0.1f);
    if (dt <= 0.0f) return;
    time += dt;

    if (started){
        const glm::vec3 vel = (airplane - lastAirplane) / dt;
        if (glm::length(vel) < 200.0f) airplaneVel = vel; // it was moved to another place otherwise
    }
    lastAirplane = airplane;

    for (Flock& flock : flocks){
        const bool leaving = !enabled || sunHeight < flock.bedtime;
        if (!flock.present){
            flock.wait -= dt;
            if (leaving || flock.wait > 0.0f) continue;
            spawn(flock, airplane);
        }
        move(flock, dt, airplane, leaving);

        const glm::vec3 d = flock.birds[0].pos - airplane;
        const float distance = glm::length(d);
        const bool passed = distance > 190.0f && glm::dot(d, airplaneVel) < 0.0f && glm::length(airplaneVel) > 1.0f;
        const bool gone = distance > VIEW_DISTANCE || passed || !enabled
                          || (leaving && (distance > 230.0f || sunHeight < -0.10f));
        flock.fade = glm::clamp(flock.fade + (gone ? -dt : dt) / 1.5f, 0.0f, 1.0f);
        if (flock.fade <= 0.0f){
            flock.present = false;
            flock.wait = random(0.0f, 3.0f);
            continue;
        }

        for (const Bird& b : flock.birds)
            instances.push_back({b.pos, b.size * flock.fade, glm::normalize(b.vel), b.bank,
                                 b.phase, b.flapping, (float)flock.kind});
    }
    started = true;
}

/*
A bird that looks towards -z, with a wingspan from -1 to 1. The shader bends the wings.
Every vertex is a position, a color and whether it belongs to a wing.
*/
void Birds::createMesh(){
    std::vector<float> v;
    auto triangle = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 color, float wing){
        for (glm::vec3 p : {a, b, c})
            v.insert(v.end(), {p.x, p.y, p.z, color.r, color.g, color.b, wing});
    };
    const glm::vec3 white(0.78f, 0.78f, 0.76f), grey(0.40f, 0.43f, 0.48f), black(0.035f), beak(0.80f, 0.42f, 0.05f);

    // body and beak
    auto spindle = [&](glm::vec3 nose, glm::vec3 center, float width, float height, glm::vec3 end, glm::vec3 color){
        const glm::vec3 ring[] = {center + glm::vec3(width, 0, 0), center + glm::vec3(0, height, 0),
                                  center - glm::vec3(width, 0, 0), center - glm::vec3(0, height, 0)};
        for (int i = 0; i < 4; ++i){
            triangle(nose, ring[i], ring[(i + 1) % 4], color, 0.0f);
            triangle(end,  ring[i], ring[(i + 1) % 4], color, 0.0f);
        }
    };
    spindle({0, 0.03f, -0.46f}, {0, 0.0f, -0.12f}, 0.085f, 0.095f, {0, 0.02f, 0.36f}, white);
    spindle({0, 0.01f, -0.56f}, {0, 0.03f, -0.43f}, 0.018f, 0.022f, {0, 0.03f, -0.38f}, beak);
    triangle({0, 0.02f, 0.16f}, {-0.12f, 0.02f, 0.50f}, {0.12f, 0.02f, 0.50f}, white, 0.0f);

    // wings, cross-sections from the body to the tip
    struct Section{ float x, front, back, thickness; };
    const Section sections[] = {{0.04f, -0.20f, 0.13f, 0.032f}, {0.45f, -0.25f, 0.07f, 0.022f},
                                {0.76f, -0.13f, 0.09f, 0.012f}, {1.00f, 0.06f, 0.09f, 0.003f}};
    for (float side : {-1.0f, 1.0f}){
        for (int i = 0; i < 3; ++i){
            const Section &a = sections[i], &b = sections[i + 1];
            const glm::vec3 at(side * a.x, a.thickness, a.front), ab(side * a.x, -a.thickness, a.front), ae(side * a.x, 0, a.back);
            const glm::vec3 bt(side * b.x, b.thickness, b.front), bb(side * b.x, -b.thickness, b.front), be(side * b.x, 0, b.back);
            const glm::vec3 top = i == 2 ? black : grey, bottom = i == 2 ? black : white;
            triangle(at, bt, be, top, 1.0f);    triangle(at, be, ae, top, 1.0f);
            triangle(ab, bb, be, bottom, 1.0f); triangle(ab, be, ae, bottom, 1.0f);
            triangle(at, bt, bb, bottom, 1.0f); triangle(at, bb, ab, bottom, 1.0f);
        }
    }
    vertexCount = (int)v.size() / 7;

    glGenVertexArrays(1, &VAO);
    glGenBuffers(1, &meshBuffer);
    glGenBuffers(1, &instanceBuffer);
    glBindVertexArray(VAO);

    auto attribute = [](int index, int size, size_t stride, size_t offset, int divisor){
        glEnableVertexAttribArray(index);
        glVertexAttribPointer(index, size, GL_FLOAT, GL_FALSE, (GLsizei)stride, (void*)offset);
        glVertexAttribDivisor(index, divisor);
    };
    glBindBuffer(GL_ARRAY_BUFFER, meshBuffer);
    glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(float), v.data(), GL_STATIC_DRAW);
    attribute(0, 3, 7 * sizeof(float), 0, 0);
    attribute(1, 4, 7 * sizeof(float), 3 * sizeof(float), 0);

    glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer);
    attribute(2, 4, sizeof(Instance), offsetof(Instance, position), 1);
    attribute(3, 4, sizeof(Instance), offsetof(Instance, direction), 1);
    attribute(4, 3, sizeof(Instance), offsetof(Instance, phase), 1);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void Birds::draw(){
    if (instances.empty()) return;
    if (!VAO) createMesh();

    glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer);
    glBufferData(GL_ARRAY_BUFFER, instances.size() * sizeof(Instance), instances.data(), GL_STREAM_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(VAO);
    glDrawArraysInstanced(GL_TRIANGLES, 0, vertexCount, (GLsizei)instances.size());
    glBindVertexArray(0);
}
