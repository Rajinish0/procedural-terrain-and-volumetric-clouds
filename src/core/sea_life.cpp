#include "sea_life.h"
#include "engine_consts.h"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>

namespace {
    const float GRAVITY = 9.81f;
    const float CRUISE = -4.0f, BACK = -0.45f; // height of the middle of the whale: between two breaths, and at the surface
    const float BREATH = 26.0f;                // way from one breath to the next one
    const float JUMP_TIME = 3.1f;

    glm::vec2 fromHeading(float h){ return {std::sin(h), -std::cos(h)}; } // like the one of Boat
    // a body bends, but it doesn't stretch
    void keepLength(SeaLife::Animal& a, float length){
        glm::vec3 last = a.spine[0];
        for (int i = 1; i < SeaLife::SPINE; ++i){
            const glm::vec3 d = a.spine[i] - last;
            last = a.spine[i];
            a.spine[i] = a.spine[i - 1] + d / std::max(glm::length(d), 1e-4f) * (length / (SeaLife::SPINE - 1));
        }
    }
    float toHeading(glm::vec2 v){ return std::atan2(v.x, -v.y); }
}

void SeaLife::Trail::add(glm::vec3 p, float length){
    if (points.size() > 1 && glm::distance(points[1], p) < length * 0.03f) points.front() = p;
    else points.push_front(p);
    const size_t most = 60;
    while (points.size() > most) points.pop_back();
}

glm::vec3 SeaLife::Trail::at(float distance) const{
    for (size_t i = 0; i + 1 < points.size(); ++i){
        const float d = glm::distance(points[i], points[i + 1]);
        if (distance <= d && d > 1e-6f) return glm::mix(points[i], points[i + 1], distance / d);
        distance -= d;
    }
    // it is longer than its way
    if (points.size() < 2) return points.empty() ? glm::vec3(0.0f) : points[0];
    const glm::vec3 a = points[points.size() - 2], b = points.back();
    return b + (b - a) / std::max(glm::distance(a, b), 1e-4f) * distance;
}

SeaLife::SeaLife(float waterHeight, std::function<float(glm::vec2)> depth, unsigned int seed)
    :waterHeight(waterHeight), depth(std::move(depth)), generator(seed)
{
    untilDolphins = random(20.0f, 45.0f);
    untilWhale = random(50.0f, 90.0f);
}

SeaLife::~SeaLife(){
    if (!sprayVAO) return;
    glDeleteVertexArrays(1, &sprayVAO);
    glDeleteBuffers(1, &sprayBuffer);
}

void SeaLife::update(float dt, glm::vec3 player, glm::vec2 velocity, bool sailing, const std::vector<glm::vec2>& others){
    dt = glm::clamp(dt, 0.0f, 0.1f);
    animals.clear();
    if (!enabled){
        whale.state = Whale::GONE;
        dolphins.clear();
        drops.clear();
        rings.clear();
        return;
    }
    const glm::vec2 p(player.x, player.z);
    const bool low = player.y < waterHeight + 90.0f; // nobody sees them from high above

    if (whale.state != Whale::GONE) moveWhale(dt, player, others);
    else if ((untilWhale -= dt) < 0.0f){
        const glm::vec2 direction = glm::length(velocity) > 1.0f ? glm::normalize(velocity) : fromHeading(random(0.0f, 6.28f));
        untilWhale = low && callWhale(p, direction, random(0.0f, 1.0f) < 0.4f, others) ? random(80.0f, 170.0f) : 1.0f;
    }
    if (!dolphins.empty()) moveDolphins(dt, player, velocity, sailing, others);
    else if ((untilDolphins -= dt) < 0.0f)
        untilDolphins = low && callDolphins(p, velocity, sailing) ? random(60.0f, 130.0f) : 1.0f;

    // --- drops of water in the air
    for (Drop& d : drops){
        d.age += dt;
        const float t = d.t = d.age / d.life;
        if (d.water != DROP) d.velocity *= std::exp(-1.7f * dt); // the air stops it
        if (d.water == SMOKE) d.velocity.y += 0.5f * dt; // it is warm
        else if (d.water != MIST) d.velocity.y -= GRAVITY * dt;
        d.position += d.velocity * dt;
        d.size = d.start + d.growth * std::sqrt(t);
        d.alpha = glm::smoothstep(0.0f, 0.08f, t) * (1.0f - t) * d.dense;
    }
    drops.erase(std::remove_if(drops.begin(), drops.end(), [&](const Drop& d){ return d.age >= d.life || d.position.y < waterHeight - 0.4f; }), drops.end());
    for (Ring& r : rings) r.age += dt;
    rings.erase(std::remove_if(rings.begin(), rings.end(), [](const Ring& r){ return r.age > lifeOf(r); }), rings.end());
}

bool SeaLife::callWhale(glm::vec2 player, glm::vec2 direction, bool jump, const std::vector<glm::vec2>& others){
    for (int i = 0; i < 12; ++i){
        // in front of the player, and not on the way to them
        const float a = toHeading(direction) + random(-0.75f, 0.75f), away = random(55.0f, 125.0f);
        const glm::vec2 p = player + fromHeading(a) * away;
        const float heading = a + (random(0.0f, 1.0f) < 0.5f ? 1.0f : -1.0f) * random(0.9f, 1.9f);
        const glm::vec2 forwards = fromHeading(heading);
        bool deep = true;
        for (float d = -15.0f; d < 95.0f && deep; d += 10.0f){
            const glm::vec2 q = p + forwards * d;
            deep = depth(q) > 17.0f && glm::distance(q, player) > 32.0f;
            for (glm::vec2 o : others) deep = deep && glm::distance(q, o) > 32.0f;
        }
        if (!deep) continue;
        whale = Whale();
        whale.heading = heading;
        whale.breaths = 2 + (int)(generator() % 2);
        const glm::vec3 f(forwards.x, 0.0f, forwards.y);
        if (jump){
            whale.center = glm::vec3(p.x, waterHeight - 9.0f, p.y);
            whale.head = whale.center;
            begin(Whale::JUMP);
        }
        else {
            whale.head = glm::vec3(p.x, waterHeight + CRUISE - 6.0f, p.y);
            whale.trail.points = {whale.head, whale.head - f * WHALE_LENGTH * 1.5f};
            begin(Whale::SWIM);
        }
        return true;
    }
    return false;
}

void SeaLife::moveWhale(float dt, glm::vec3 player, const std::vector<glm::vec2>& others){
    Whale& w = whale;
    const float L = WHALE_LENGTH;
    w.time += dt;
    const glm::vec2 forwards = fromHeading(w.heading);
    const glm::vec3 f(forwards.x, 0.0f, forwards.y);

    Animal animal;
    animal.kind = WHALE;
    if (w.state == Whale::JUMP){
        // The whole body flies up, and then falls on its side
        const float t = w.time, before = w.center.y;
        w.center.y = waterHeight - 9.0f + 14.6f * t - 0.5f * 9.2f * t * t;
        w.center += f * 2.6f * dt;
        w.pitch = glm::mix(1.22f, 0.02f, glm::smoothstep(1.15f, 2.75f, t));
        w.roll = 1.75f * glm::smoothstep(0.7f, 2.6f, t);
        const glm::vec3 along = f * std::cos(w.pitch) + Y_AXIS * std::sin(w.pitch), up = Y_AXIS * std::cos(w.pitch) - f * std::sin(w.pitch);
        for (int i = 0; i < SPINE; ++i){
            const float s = (float)i / (SPINE - 1), bend = (s - 0.4f) * (s - 0.4f);
            animal.spine[i] = w.center + along * (0.5f - s) * L - up * bend * 2.6f * std::cos(w.roll);
        }
        w.head = animal.spine[0];
        const float surface = waterHeight;
        if (!w.blown && w.head.y > surface){
            w.blown = true;
            splash({w.head.x, surface, w.head.z}, forwards * 2.0f, 0.55f);
        }
        if (before > surface + 0.3f && w.center.y <= surface + 0.3f && !w.splashed){
            w.splashed = true;
            for (float s : {0.15f, 0.35f, 0.55f, 0.75f}){
                const glm::vec3 q = w.center + along * (0.5f - s) * L;
                splash({q.x, surface, q.z}, forwards * 1.5f, s == 0.35f ? 1.0f : s == 0.75f ? 0.35f : 0.65f); // the heaviest part
            }
            sounds.push_back({Sound::SPLASH, w.center, 1.0f});
        }
        if (t > JUMP_TIME){
            w.trail.points.clear();
            for (int i = SPINE - 1; i >= 0; --i) w.trail.points.push_front(animal.spine[i]);
            begin(Whale::SWIM);
        }
        animal.heading = w.heading;
        animal.roll = w.roll;
        animals.push_back(animal);
        return;
    }

    // --- the head
    const float speed = w.state == Whale::DIVE ? 3.2f : 3.7f;
    w.way += speed * dt;
    w.roll *= std::exp(-1.2f * dt);
    w.turn += (0.035f * std::sin(w.time * 0.3f) - w.turn) * (1.0f - std::exp(-dt));
    w.heading += w.turn * dt;

    float wantedTail = 0.0f;
    if (w.state == Whale::SWIM){
        w.head += f * speed * dt;
        w.head.y += (waterHeight + CRUISE - w.head.y) * (1.0f - std::exp(-0.9f * dt));
        if (w.time > 3.0f && std::fabs(w.head.y - waterHeight - CRUISE) < 0.15f) begin(Whale::BREATHE);
    }
    else if (w.state == Whale::BREATHE){
        w.head += f * speed * dt;
        const float up = std::sin(glm::pi<float>() * std::min(w.way / BREATH, 1.0f));
        const float wanted = waterHeight + glm::mix(CRUISE, BACK, up * up);
        w.head.y += glm::clamp(wanted - w.head.y, -2.5f * dt, 2.5f * dt);
        if (!w.blown && w.way > BREATH * 0.47f){
            w.blown = true;
            const glm::vec3 hole = w.trail.at(0.13f * L);
            sounds.push_back({Sound::BLOW, hole, 1.0f});
            if ((int)rings.size() < RINGS) rings.push_back({{hole.x, hole.z}, 0.0f, 0.25f});
        }
        if (w.blown && w.way < BREATH * 0.47f + 2.6f){ // for a moment, and it moves on meanwhile
            const glm::vec3 hole = w.trail.at(0.13f * L);
            blow({hole.x, hole.y + 0.085f * L, hole.z}, forwards, 1.0f - (w.way - BREATH * 0.47f) / 2.6f, dt);
        }
        bool close = glm::distance(glm::vec2(player.x, player.z), glm::vec2(w.head.x, w.head.z)) < 24.0f && player.y < waterHeight + 10.0f;
        for (glm::vec2 o : others) close = close || glm::distance(o, glm::vec2(w.head.x, w.head.z)) < 26.0f;
        const float ahead = depth(glm::vec2(w.head.x, w.head.z) + forwards * 30.0f);
        if (w.way > BREATH * 0.5f && (w.breaths <= 1 || close || ahead < 15.0f)){
            w.pitch = 0.0f;
            begin(Whale::DIVE);
        }
        else if (w.way >= BREATH){
            --w.breaths;
            begin(Whale::BREATHE);
        }
    }
    else { // DIVE: over the surface like over a hill, the tail comes last
        const float floor = waterHeight - depth({w.head.x, w.head.z}) + 2.0f;
        const float wanted = w.head.y < floor + 4.0f ? 0.0f : -1.22f;
        w.pitch += glm::clamp(wanted - w.pitch, -0.42f * dt, 0.8f * dt);
        w.head += (f * std::cos(w.pitch) + Y_AXIS * std::sin(w.pitch)) * speed * dt;
        w.head.y = std::max(w.head.y, floor);
        wantedTail = glm::smoothstep(L * 0.45f, L * 0.95f, w.way) * glm::smoothstep(L * 1.75f, L * 1.35f, w.way);
        if (!w.splashed && w.way > L * 1.45f){
            w.splashed = true;
            const glm::vec3 q = w.trail.at(L);
            splash({q.x, waterHeight, q.z}, glm::vec2(0.0f), 0.3f);
        }
        if (w.way > L * 2.3f){ w.state = Whale::GONE; return; }
    }
    w.tail += (wantedTail - w.tail) * (1.0f - std::exp(-3.0f * dt));
    w.trail.add(w.head, L);

    w.beat += 1.5f * dt;
    const float beat = std::sin(w.beat) * (1.0f - w.tail);
    for (int i = 0; i < SPINE; ++i){
        const float s = (float)i / (SPINE - 1), end = glm::smoothstep(0.45f, 1.0f, s);
        animal.spine[i] = w.trail.at(s * L);
        animal.spine[i].y += 0.55f * s * s * beat;
        animal.spine[i] += (Y_AXIS * 4.3f - f * 0.6f) * end * end * w.tail;
    }
    keepLength(animal, L);
    animal.heading = w.heading;
    animal.roll = w.roll;
    animals.push_back(animal);
}

bool SeaLife::callDolphins(glm::vec2 player, glm::vec2 velocity, bool sailing){
    const bool moving = sailing && glm::length(velocity) > 3.0f;
    for (int i = 0; i < 12; ++i){
        const float a = moving ? toHeading(velocity) + (generator() % 2 ? 1.0f : -1.0f) * random(0.6f, 1.6f) : random(0.0f, 6.28f);
        const glm::vec2 p = player + fromHeading(a) * random(48.0f, 80.0f);
        const glm::vec2 aim = player + glm::vec2(random(-1.0f, 1.0f), random(-1.0f, 1.0f)) * 16.0f + fromHeading(a + 1.57f) * 22.0f;
        course = glm::normalize(aim - p);
        bool deep = true;
        for (float d = -10.0f; d < 80.0f && deep; d += 10.0f) deep = depth(p + course * d) > (d < 25.0f ? 6.0f : 4.0f);
        if (!deep) continue;
        escorting = moving;
        staying = moving ? random(30.0f, 55.0f) : random(18.0f, 26.0f);
        const int count = 4 + (int)(generator() % 3);
        for (int k = 0; k < count; ++k){
            Dolphin d;
            const glm::vec2 q = p + glm::vec2(random(-6.0f, 6.0f), random(-6.0f, 6.0f));
            d.position = glm::vec3(q.x, waterHeight - 3.5f, q.y);
            d.velocity = glm::vec3(course.x, 0.0f, course.y) * 7.0f;
            // on both sides of the bow, the first ones in front
            const float side = k % 2 ? 1.0f : -1.0f;
            d.place = {side * random(4.6f, 6.0f) + side * 1.6f * (k / 2), 6.5f - 3.6f * (k / 2) + random(-1.0f, 1.0f)};
            d.heading = toHeading(course);
            d.phase = random(0.0f, 6.28f);
            d.wait = random(1.0f, 4.5f);
            d.trail.points = {d.position, d.position - glm::normalize(d.velocity) * DOLPHIN_LENGTH * 1.5f};
            dolphins.push_back(d);
        }
        return true;
    }
    return false;
}

void SeaLife::moveDolphins(float dt, glm::vec3 player, glm::vec2 boatVelocity, bool sailing, const std::vector<glm::vec2>& others){
    const glm::vec2 boat(player.x, player.z);
    const float boatSpeed = glm::length(boatVelocity), L = DOLPHIN_LENGTH;
    staying -= dt;
    const glm::vec2 first(dolphins[0].position.x, dolphins[0].position.z);
    const bool canJoin = sailing && boatSpeed > 3.0f && staying > 0.0f && depth(boat + boatVelocity * 1.5f) > 3.0f;
    if (canJoin && !escorting && glm::distance(first, boat) < 60.0f) escorting = true;
    if (escorting && !canJoin){ // they leave to the side that is deeper
        const glm::vec2 way = boatSpeed > 0.5f ? boatVelocity / boatSpeed : course, right(-way.y, way.x);
        course = glm::normalize(way * 0.5f + right * (depth(first + right * 30.0f) > depth(first - right * 30.0f) ? 1.0f : -1.0f));
        escorting = false;
        staying = std::min(staying, 0.0f);
    }
    if (staying < -14.0f || glm::distance(first, boat) > 170.0f){
        dolphins.clear();
        return;
    }
    const bool leaving = staying < -5.0f; // deeper, until nobody sees them any more

    for (Dolphin& d : dolphins){
        const glm::vec2 p(d.position.x, d.position.z);
        glm::vec2 now(d.velocity.x, d.velocity.z), wanted;
        if (escorting){
            const glm::vec2 way = boatVelocity / boatSpeed, right(-way.y, way.x);
            const glm::vec2 left = boat + right * d.place.x + way * d.place.y - p;
            wanted = boatVelocity + left * 0.9f;
        }
        else wanted = course * (7.0f + 0.8f * std::sin(d.phase * 0.31f)) + glm::vec2(std::sin(d.wait * 2.0f), std::cos(d.wait * 1.7f)) * 0.6f;

        // --- not through a boat, not through each other and not onto the land
        auto keepAway = [&](glm::vec2 from, float distance, float strength){
            const glm::vec2 v = p - from;
            const float l = glm::length(v);
            if (l < distance && l > 0.01f) wanted += v / l * (distance - l) * strength;
        };
        if (sailing) for (float at : {-2.6f, 0.0f, 2.6f}) keepAway(boat + (boatSpeed > 0.5f ? boatVelocity / boatSpeed : glm::vec2(0.0f)) * at, 4.0f, 6.0f);
        for (glm::vec2 o : others) keepAway(o, 13.0f, 3.0f);
        for (const Dolphin& o : dolphins) if (&o != &d) keepAway({o.position.x, o.position.z}, 2.4f, 2.5f);
        const glm::vec2 ahead = p + now * 1.1f;
        const float water = depth(ahead);
        if (water < 5.0f){
            const float e = 4.0f;
            const glm::vec2 deeper(depth(ahead + glm::vec2(e, 0)) - depth(ahead - glm::vec2(e, 0)), depth(ahead + glm::vec2(0, e)) - depth(ahead - glm::vec2(0, e)));
            wanted += deeper / std::max(glm::length(deeper), 0.01f) * (5.0f - water) * 4.0f;
        }
        const float most = 19.0f, speed = glm::length(wanted);
        if (speed > most) wanted *= most / speed;
        if (!d.flying) now += (wanted - now) * (1.0f - std::exp(-1.7f * dt));
        const float swim = glm::length(now);
        if (swim > 0.5f) d.heading = toHeading(now);

        // --- up and down
        float vy = d.velocity.y;
        const float level = d.position.y - waterHeight, floor = -depth(p) + 0.8f;
        d.wait -= dt;
        if (d.flying){
            vy -= GRAVITY * dt;
            if (level < -0.1f){
                d.flying = d.leaping = false;
                splash({p.x, waterHeight, p.y}, now * 0.5f, 0.15f);
                if (sounds.size() < 3) sounds.push_back({Sound::SPLASH, d.position, 0.22f});
            }
        }
        else {
            if (!d.leaping && d.wait < 0.0f){
                d.wait = random(2.2f, 5.5f);
                d.leaping = !leaving && swim > 4.5f && water > 3.5f;
            }
            if (d.leaping) vy += (6.6f - vy) * (1.0f - std::exp(-7.0f * dt));
            else {
                // the back fin cuts through the surface now and then
                const float target = std::max(leaving ? -7.0f : -0.75f + 0.55f * std::sin(d.phase * 0.23f), floor);
                vy += ((target - level) * 7.0f - vy * 3.6f) * dt;
            }
            if (level > 0.0f && d.leaping){
                d.flying = true;
                vy = random(5.2f, 6.6f);
                splash({p.x, waterHeight, p.y}, now * 0.5f, 0.08f);
            }
        }
        d.phase += dt * (5.0f + 0.55f * swim);
        d.velocity = {now.x, vy, now.y};
        d.position += d.velocity * dt;
        d.position.y = std::max(d.position.y, waterHeight + floor - 0.4f);
        d.trail.add(d.position, L);

        Animal animal;
        animal.kind = DOLPHIN;
        for (int i = 0; i < SPINE; ++i){
            const float s = (float)i / (SPINE - 1);
            animal.spine[i] = d.trail.at(s * L);
            animal.spine[i].y += 0.17f * s * s * std::sin(d.phase - 2.5f * s);
        }
        keepLength(animal, L);
        animal.heading = d.heading;
        animal.roll = 0.0f;
        animals.push_back(animal);
    }
}

void SeaLife::add(Drop d, Water water, float dense){
    if ((int)drops.size() >= MAX_DROPS) return;
    d.water = (float)water;
    d.dense = dense;
    d.seed = (float)(added++ % 61);
    drops.push_back(d);
}

void SeaLife::step(glm::vec3 p, glm::vec2 velocity, float strength, bool inWater){
    const int count = (int)((inWater ? 46.0f : 7.0f) * strength + random(0.0f, 1.0f));
    for (int i = 0; i < count; ++i){
        Drop d{};
        const float a = random(0.0f, glm::two_pi<float>()), out = random(0.2f, 1.0f);
        d.position = p + glm::vec3(std::cos(a), 0.0f, std::sin(a)) * 0.08f;
        if (inWater){
            d.velocity = glm::vec3(std::cos(a) * out * 1.3f + velocity.x * 0.35f, random(0.8f, 2.8f) * (0.5f + 0.7f * strength), std::sin(a) * out * 1.3f + velocity.y * 0.35f);
            d.life = 0.9f;
            const bool sheet = i % 4 == 0;
            d.start = sheet ? random(0.03f, 0.07f) : random(0.004f, 0.012f);
            d.growth = sheet ? 0.14f : 0.0f;
            if (sheet) d.life = 0.45f;
            add(d, sheet ? SHEET : DROP, 0.6f);
        }
        else {
            d.velocity = glm::vec3(std::cos(a) * out * 0.7f + velocity.x * 0.12f, random(0.3f, 1.0f), std::sin(a) * out * 0.7f + velocity.y * 0.12f);
            d.start = 0.08f;
            d.growth = random(0.30f, 0.60f);
            d.life = random(0.7f, 1.5f);
            add(d, DUST, 0.26f * strength);
        }
    }
}

void SeaLife::dust(glm::vec3 p, glm::vec2 velocity, float strength){
    if ((int)drops.size() > MAX_DROPS * 2 / 3) return; // the water is more important
    Drop d{};
    d.position = p + glm::vec3(random(-0.15f, 0.15f), 0.05f, random(-0.15f, 0.15f));
    d.velocity = glm::vec3(velocity.x * 0.22f + random(-0.7f, 0.7f), random(0.5f, 1.5f), velocity.y * 0.22f + random(-0.7f, 0.7f));
    d.start = 0.28f;
    d.growth = random(1.0f, 1.9f);
    d.life = random(1.0f, 2.2f);
    add(d, DUST, 0.95f * std::min(strength, 1.0f));
}

void SeaLife::smoke(glm::vec3 p, glm::vec3 velocity, float strength){
    if ((int)drops.size() > MAX_DROPS * 2 / 3) return;
    Drop d{};
    d.position = p;
    d.velocity = velocity + glm::vec3(random(-0.25f, 0.25f), random(0.0f, 0.35f), random(-0.25f, 0.25f));
    d.start = 0.07f;
    d.growth = random(0.45f, 0.85f);
    d.life = random(0.7f, 1.4f);
    add(d, SMOKE, 0.55f * std::min(strength, 1.0f));
}

void SeaLife::flame(glm::vec3 p, glm::vec3 way, float strength){
    const float length = (0.35f + 0.95f * strength) * random(0.75f, 1.15f), bend = random(-0.12f, 0.12f);
    const int count = 16;
    for (int i = 0; i < count; ++i){
        const float t = (float)i / (count - 1), wide = 0.02f + 0.05f * t;
        Drop d{};
        d.position = p + way * (length * t) + glm::vec3(random(-wide, wide) + bend * t * t, random(-wide, wide) + 0.12f * t * t, random(-wide, wide));
        d.velocity = way;
        d.size = (0.055f + 0.32f * t * (1.0f - t) * (1.0f - 0.6f * t)) * (0.7f + 0.5f * strength) * random(0.75f, 1.25f); // thickest before its middle
        d.alpha = glm::mix(0.70f, 0.35f, t) * glm::smoothstep(0.0f, 0.25f, strength);
        d.t = t; // the color
        d.life = 1e-4f;
        add(d, FLAME, 1.0f);
    }
}

// warm breath in the cold air
void SeaLife::blow(glm::vec3 p, glm::vec2 forwards, float strength, float dt){
    const int count = (int)(260.0f * strength * dt + random(0.0f, 1.0f));
    for (int i = 0; i < count && (int)drops.size() < MAX_DROPS; ++i){
        Drop d{};
        const float up = std::sqrt(random(0.0f, 1.0f)) * (0.35f + 0.65f * strength), a = random(0.0f, glm::two_pi<float>()), wide = random(0.0f, 1.5f) * up;
        d.position = p + glm::vec3(random(-0.12f, 0.12f), 0.0f, random(-0.12f, 0.12f));
        d.velocity = glm::vec3(forwards.x * 2.6f + wide * std::cos(a) + 0.5f, 8.5f * up, forwards.y * 2.6f + wide * std::sin(a) - 0.3f);
        d.start = 0.10f;
        d.growth = random(0.35f, 0.75f) + 0.75f * up;
        d.life = random(1.2f, 3.0f);
        add(d, MIST, 0.34f);
    }
}

void SeaLife::splash(glm::vec3 p, glm::vec2 velocity, float strength){
    const int count = (int)(20.0f + 260.0f * strength);
    const float wide = 0.25f + 1.9f * strength;
    for (int i = 0; i < count && (int)drops.size() < MAX_DROPS; ++i){
        Drop d{};
        const float a = random(0.0f, glm::two_pi<float>()), r = random(0.2f, 1.0f);
        const glm::vec2 out(std::cos(a), std::sin(a));
        d.position = p + glm::vec3(out.x, 0.0f, out.y) * wide * r;
        const float up = (1.6f + 7.5f * std::sqrt(strength)) * random(0.2f, 1.0f) * (1.15f - 0.65f * r); // highest in the middle
        d.velocity = glm::vec3(velocity.x + out.x * up * 0.42f, up, velocity.y + out.y * up * 0.42f);
        d.life = 3.0f;
        d.start = random(0.012f, 0.030f) + 0.05f * strength * random(0.2f, 1.0f);
        if (i % 3 == 0){ // and a cloud of fine spray
            d.growth = 0.25f + 1.9f * strength;
            d.life = random(0.7f, 1.0f) + 0.9f * strength;
            d.velocity *= 0.8f;
        }
        add(d, i % 3 == 0 ? MIST : DROP, i % 3 == 0 ? 0.34f : 0.8f);
    }
    addRing({p.x, p.z}, strength);
}

void SeaLife::addRing(glm::vec2 p, float strength){
    if ((int)rings.size() >= RINGS) rings.erase(std::min_element(rings.begin(), rings.end(), [](const Ring& a, const Ring& b){ return a.strength < b.strength; }));
    rings.push_back({p, 0.0f, strength});
}

void SeaLife::sip(glm::vec3 p){ addRing({p.x, p.z}, 0.05f); }

void SeaLife::drip(glm::vec3 p, float wet, float dt){
    if (random(0.0f, 1.0f) > 16.0f * wet * wet * dt) return;
    Drop d{};
    d.position = p + glm::vec3(random(-0.04f, 0.04f), -0.02f, random(-0.04f, 0.04f));
    d.velocity = glm::vec3(0.0f, -0.2f, 0.0f);
    d.start = random(0.007f, 0.012f);
    d.life = 1.2f;
    add(d, DROP, 0.9f);
    if (random(0.0f, 1.0f) < 0.35f) addRing({p.x, p.z}, 0.03f);
}

// A low, flat fan: most of the water goes out to the side, some of it is pulled along
void SeaLife::spray(const Jet& jet){
    const float fast = std::min(glm::length(jet.velocity), 24.0f);
    if (fast < 0.1f) return;
    const glm::vec3 along = glm::normalize(jet.velocity);
    auto thrown = [&](float amount, auto make){
        for (int i = (int)(amount * jet.strength * jet.seconds + random(0.0f, 1.0f)); i > 0; --i){
            // spread over the way since the last frame, otherwise it would come in puffs
            const float ago = random(0.0f, jet.seconds), high = random(0.0f, 1.0f);
            Drop d{};
            d.position = jet.position - jet.velocity * ago + along * random(-0.35f, 0.25f);
            d.velocity = jet.out * (fast * random(0.10f, 0.26f)) + along * (fast * random(0.05f, 0.30f));
            d.velocity.y = fast * (0.03f + 0.11f * high * high) * (0.7f + 0.5f * jet.strength);
            d.position += d.velocity * ago;
            d.age = ago;
            make(d);
        }
    };
    thrown(260.0f, [&](Drop& d){
        d.start = random(0.05f, 0.10f);
        d.growth = random(0.10f, 0.30f) * (0.6f + 0.6f * jet.strength);
        d.life = random(0.35f, 0.80f);
        add(d, SHEET, 0.62f);
    });
    thrown(420.0f, [&](Drop& d){
        d.velocity *= random(0.9f, 1.45f);
        d.start = random(0.003f, 0.008f);
        d.life = 1.6f;
        add(d, DROP, 0.6f);
    });
    thrown(24.0f, [&](Drop& d){
        d.start = 0.12f;
        d.growth = random(0.3f, 0.6f);
        d.life = random(0.6f, 1.2f);
        add(d, MIST, 0.10f);
    });
}

bool SeaLife::hear(Sound& sound){
    if (sounds.empty()) return false;
    sound = sounds.back();
    sounds.pop_back();
    return true;
}

void SeaLife::draw(Shader& shader, const std::function<float(glm::vec3)>& sunlit){
    if (animals.empty()) return;
    if (!meshes[0].isReady()) createMeshes();
    glDisable(GL_BLEND); // the alpha channel is a mark for the water
    for (const Animal& a : animals){
        for (int i = 0; i < SPINE; ++i) shader.setVec3("spine[" + std::to_string(i) + "]", a.spine[i]);
        shader.setFloat("size", a.kind == WHALE ? WHALE_LENGTH : DOLPHIN_LENGTH);
        shader.setFloat("roll", a.roll);
        shader.setFloat("whale", a.kind == WHALE ? 1.0f : 0.0f);
        shader.setVec3("side", {std::cos(a.heading), 0.0f, std::sin(a.heading)});
        shader.setFloat("sunlit", sunlit({a.spine[0].x, waterHeight, a.spine[0].z}));
        meshes[a.kind].draw();
    }
    glEnable(GL_BLEND);
}

void SeaLife::drawSpray(){
    if (drops.empty()) return;
    if (!sprayVAO){
        glGenVertexArrays(1, &sprayVAO);
        glGenBuffers(1, &sprayBuffer);
        glBindVertexArray(sprayVAO);
        glBindBuffer(GL_ARRAY_BUFFER, sprayBuffer);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(Drop), (void*)offsetof(Drop, position));
        glVertexAttribDivisor(0, 1);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, sizeof(Drop), (void*)offsetof(Drop, alpha));
        glVertexAttribDivisor(1, 1);
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(Drop), (void*)offsetof(Drop, t));
        glVertexAttribDivisor(2, 1);
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(Drop), (void*)offsetof(Drop, velocity));
        glVertexAttribDivisor(3, 1);
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 2, GL_FLOAT, GL_FALSE, sizeof(Drop), (void*)offsetof(Drop, water));
        glVertexAttribDivisor(4, 1);
    }
    glBindVertexArray(sprayVAO);
    glBindBuffer(GL_ARRAY_BUFFER, sprayBuffer);
    glBufferData(GL_ARRAY_BUFFER, drops.size() * sizeof(Drop), drops.data(), GL_STREAM_DRAW);
    glDepthMask(GL_FALSE);
    glDrawArraysInstanced(GL_TRIANGLES, 0, 6, (GLsizei)drops.size());
    glDepthMask(GL_TRUE);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void SeaLife::apply(Shader& shader) const{
    for (int i = 0; i < RINGS; ++i)
        shader.setVec4("rings[" + std::to_string(i) + "]", i < (int)rings.size()
            ? glm::vec4(rings[i].position, rings[i].age, rings[i].strength) : glm::vec4(0.0f));
}

/*
Right is +x, up +y, and z goes from the nose (0) to the tail (1). The shader bends it along the spine.
*/
void SeaLife::createMeshes(){
    using V = glm::vec3;
    // half the width along the body, smooth between the points
    struct Point{ float s, r; };
    auto profile = [](const std::vector<Point>& points, float s){
        size_t i = 0;
        while (i + 2 < points.size() && s > points[i + 1].s) ++i;
        const Point a = points[i], b = points[i + 1], before = points[i ? i - 1 : 0], after = points[std::min(i + 2, points.size() - 1)];
        const float w = b.s - a.s, t = glm::clamp((s - a.s) / w, 0.0f, 1.0f), t2 = t * t, t3 = t2 * t;
        const float ma = (b.r - before.r) / (b.s - before.s) * w, mb = (after.r - a.r) / (after.s - a.s) * w;
        return std::max((2*t3 - 3*t2 + 1) * a.r + (t3 - 2*t2 + t) * ma + (3*t2 - 2*t3) * b.r + (t3 - t2) * mb, 0.001f);
    };
    const std::vector<Point> shapes[2] = {
        {{0.0f, 0.004f}, {0.02f, 0.030f}, {0.08f, 0.060f}, {0.18f, 0.090f}, {0.32f, 0.108f}, {0.46f, 0.100f}, {0.62f, 0.072f}, {0.78f, 0.040f}, {0.90f, 0.020f}, {0.97f, 0.011f}},
        {{0.0f, 0.004f}, {0.015f, 0.014f}, {0.085f, 0.021f}, {0.115f, 0.044f}, {0.19f, 0.070f}, {0.36f, 0.090f}, {0.50f, 0.084f}, {0.68f, 0.052f}, {0.86f, 0.021f}, {0.97f, 0.010f}}};

    for (int kind : {WHALE, DOLPHIN}){
        const bool whale = kind == WHALE;
        ShapeMesh& mesh = meshes[kind];
        const V top = whale ? V(0.030f, 0.037f, 0.045f) : V(0.085f, 0.11f, 0.14f), belly = whale ? V(0.42f, 0.44f, 0.44f) : V(0.50f, 0.52f, 0.53f);
        const V flank = whale ? top * 1.15f : V(0.20f, 0.235f, 0.27f);

        mesh.surface(44, 20, [&](float u, float v){
            const float s = u * 0.97f, r = profile(shapes[kind], s), a = v * glm::two_pi<float>();
            // the tail is higher than wide, the head of the whale is flat
            const float wide = glm::mix(1.0f, 0.55f, glm::smoothstep(0.55f, 0.95f, s));
            const float tall = whale ? glm::mix(0.72f, 1.02f, glm::smoothstep(0.0f, 0.30f, s)) : 1.0f;
            const float beak = whale ? 0.0f : -0.022f * glm::smoothstep(0.17f, 0.05f, s);
            const float throat = whale && std::cos(a) < 0.0f ? 1.0f + 0.16f * glm::smoothstep(0.02f, 0.14f, s) * glm::smoothstep(0.50f, 0.26f, s) : 1.0f;
            return V(std::sin(a) * r * wide, std::cos(a) * r * tall * throat + beak, s);
        }, [&](float u, float v){
            const float s = u * 0.97f, up = std::cos(v * glm::two_pi<float>());
            const float line = whale ? glm::mix(-0.42f, -0.98f, glm::smoothstep(0.35f, 0.70f, s)) : -0.30f - 0.35f * glm::smoothstep(0.55f, 0.9f, s);
            V c = glm::mix(top, flank, glm::smoothstep(0.55f, 0.15f, up));
            return glm::mix(c, belly, glm::smoothstep(line + 0.14f, line - 0.14f, up));
        }, ShapeMesh::PAINT);

        // a fin with a round front and a thin back edge
        auto fin = [&](V root, V span, V normal, float chord, float tip, float sweep, float curve, V upper, V lower){
            mesh.surface(10, 10, [&](float u, float v){
                const float a = v * glm::two_pi<float>(), c = glm::mix(chord, tip, u) * std::sqrt(std::max(1.0f - std::pow(u, 6.0f), 0.0f)) + 0.001f;
                const float x = 0.5f - 0.5f * std::cos(a);
                return root + span * u + V(0, 0, sweep * std::pow(u, curve) + c * x) + normal * (std::sin(a) * c * 0.11f * (1.2f - x));
            }, [&](float, float v){ return v < 0.5f ? upper : lower; }, ShapeMesh::PAINT);
        };
        for (float side : {-1.0f, 1.0f}){
            // flukes and flippers
            if (whale){
                fin({0, 0, 0.945f}, {side * 0.165f, 0.004f, 0}, Y_AXIS, 0.085f, 0.022f, 0.075f, 1.5f, top, belly * 0.85f);
                fin({side * 0.075f, -0.050f, 0.235f}, {side * 0.20f, -0.105f, 0.0f}, glm::normalize(V(side * 0.45f, 0.9f, 0)), 0.062f, 0.030f, 0.15f, 1.15f, top * 1.6f, belly);
            }
            else {
                fin({0, 0, 0.945f}, {side * 0.125f, 0.0f, 0}, Y_AXIS, 0.080f, 0.015f, 0.075f, 1.5f, top, flank);
                fin({side * 0.055f, -0.050f, 0.245f}, {side * 0.075f, -0.075f, 0.0f}, glm::normalize(V(side * 0.7f, 0.7f, 0)), 0.066f, 0.014f, 0.085f, 1.4f, top, flank);
            }
        }
        if (whale) fin({0, 0.062f, 0.60f}, {0, 0.040f, 0}, X_AXIS, 0.085f, 0.018f, 0.062f, 1.3f, top, top);
        else fin({0, 0.074f, 0.43f}, {0, 0.098f, 0}, X_AXIS, 0.125f, 0.018f, 0.125f, 1.35f, top, top);
        mesh.upload();
    }
}
