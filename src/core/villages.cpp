#include "villages.h"
#include "circuit.h"
#include "homestead.h"
#include "track.h"
#include "endless_terrain.h"
#include "engine_consts.h"
#include "perlin.h"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <random>

namespace {
    using Building = Village::Building;

    constexpr float MAX_SLOPE = 0.5f;
    constexpr int SHADOW_RESOLUTION = 1024;
    constexpr int GROUND_UNIT = 4, SHADOW_UNIT = 5; // texture units

    glm::vec2 frontOf(float yaw){ return {std::sin(yaw), std::cos(yaw)}; }
    glm::vec2 rightOf(float yaw){ return {std::cos(yaw), -std::sin(yaw)}; }

    glm::vec2 slopeAt(glm::vec2 p, float r = 2.0f){
        return glm::vec2(Village::height({p.x + r, p.y}, 6) - Village::height({p.x - r, p.y}, 6),
                         Village::height({p.x, p.y + r}, 6) - Village::height({p.x, p.y - r}, 6)) / (2.0f * r);
    }

}

float Village::height(glm::vec2 world, int octaves){
    static const Perlin2d perlin(256, 8);
    return perlin.terrainHeight(world.x / 200.0f, world.y / 200.0f, octaves) * REngine::MAX_TERRAIN_HEIGHT;
}

void Village::measureHorizons(glm::vec3 from, glm::u8vec4 (&horizons)[3], float step, float growth){
    for (int k = 0; k < SunPath::HORIZONS; ++k){
        const glm::vec2 dir = SunPath::compassDirection(glm::pi<float>() * k / (SunPath::HORIZONS - 1));
        float slope = 0.0f;
        for (float t = step; t < 260.0f; t *= growth)
            slope = std::max(slope, (height(glm::vec2(from.x, from.z) + dir * t, 4) - from.y) / t);
        horizons[k / 4][k % 4] = (glm::u8)(std::atan(slope) / glm::half_pi<float>() * 255.0f + 0.5f);
    }
    horizons[2][3] = 255;
}

float Village::toHouse(glm::vec2 p) const{
    float closest = 1e9f;
    if (!exists) return closest;
    for (int type : {HOUSE, TOWER, LIGHTHOUSE, PIER}){
        for (const Building& b : buildings[type]){
            const float r = 0.5f * (type == PIER ? b.size.x : std::max(b.size.x, b.size.z));
            closest = std::min(closest, glm::distance(p, glm::vec2(b.position.x, b.position.z)) - r - (type == LIGHTHOUSE ? 8.0f : 0.0f));
        }
    }
    return closest;
}

bool Village::isPath(glm::vec2 p) const{
    if (!exists) return false;
    const glm::vec2 uv = (p - glm::vec2(center.x, center.z)) / (2.0f * EXTENT) + 0.5f;
    if (uv.x < 0.0f || uv.y < 0.0f || uv.x >= 1.0f || uv.y >= 1.0f) return false;
    const glm::ivec2 texel(uv * (float)GROUND_SIZE);
    return ground[texel.y * GROUND_SIZE + texel.x].b > 25;
}

float Village::toStand(glm::vec2 p) const{
    if (!stand.exists) return 1e9f;
    const glm::vec2 to = p - stand.position;
    float nearest = glm::length(to - stand.along * glm::clamp(glm::dot(to, stand.along), -Stand::HALF, Stand::HALF));
    for (const Stand::Plate& plate : stand.plates) nearest = std::min(nearest, glm::distance(p, plate.position));
    for (glm::vec2 lamp : stand.lamps) nearest = std::min(nearest, glm::distance(p, lamp));
    return nearest;
}

bool Village::isRange(glm::vec2 p, float margin) const{
    if (!stand.exists) return false;
    const glm::vec2 to = p - stand.position;
    const float ahead = glm::dot(to, stand.out), aside = std::fabs(glm::dot(to, stand.along));
    if (ahead > -15.0f - margin && ahead < 4.0f + margin && aside < Stand::HALF + 1.6f + margin) return true;
    // and between the shooter and every plate
    const glm::vec2 from = stand.shooter();
    for (const Stand::Plate& plate : stand.plates){
        const glm::vec2 line = plate.position - from, way = p - from;
        if (glm::distance(way, line * glm::clamp(glm::dot(way, line) / glm::dot(line, line), 0.0f, 1.0f)) < 0.8f + margin) return true;
    }
    return std::any_of(stand.lamps.begin(), stand.lamps.end(), [&](glm::vec2 lamp){ return glm::distance(p, lamp) < 0.8f + margin; });
}

// A flat place next to the houses, but none of them is behind it, and somebody can stand in front of it
void Village::findStand(glm::ivec2 cell, float water){
    if (!exists) return;
    const auto tracks = Stretch::around(cell, 8.0f, water);
    const auto circuit = Circuit::around(cell, 10.0f, water);
    auto isClear = [&](glm::vec2 p, float room){
        if (!Homestead::isFree(p, room) || (circuit && circuit->distanceTo(p, 20.0f) < Circuit::HALF + room)) return false;
        return std::none_of(tracks.begin(), tracks.end(), [&](const auto& t){ return t->distanceTo(p) < 3.5f + room || t->distanceToStation(p) < room; });
    };
    std::mt19937 generator((unsigned)cell.x * 15485863u ^ (unsigned)cell.y * 32452843u ^ 9u);
    auto random = [&](float from, float to){ return from + (to - from) * (float)(generator() >> 8) / 16777216.0f; };
    const glm::vec2 middle(center.x, center.z);
    float best = -7.0f;
    for (int i = 0; i < 900; ++i){
        const float angle = random(0.0f, glm::two_pi<float>()), turn = random(0.0f, glm::two_pi<float>());
        const glm::vec2 p = middle + random(6.0f, 64.0f) * glm::vec2(std::cos(angle), std::sin(angle)), out(std::cos(turn), std::sin(turn)), along(-out.y, out.x);
        const float h = height(p, 6), house = toHouse(p);
        if (h < water + 1.4f || h > water + 20.0f || house < 5.5f || house > 24.0f || isPath(p) || !isClear(p, 5.0f)) continue;
        float score = -0.12f * std::fabs(house - 9.0f);
        // the ground from the board to the shooter
        bool good = true;
        for (float t = 0.0f; t < 15.0f && good; t += 2.0f) for (float s : {-1.0f, 0.0f, 1.0f}){
            const glm::vec2 q = p - out * t + along * s * Stand::HALF;
            const float off = std::fabs(height(q, 6) - h);
            good = good && off < 0.35f + 0.11f * t && height(q, 6) > water + 0.8f && toHouse(q) > 1.2f && (t > 3.0f || !isPath(q));
            score -= off * (t < 1.0f ? 5.0f : 0.5f);
        }
        if (!good) continue;
        good = isClear(p - out * 11.0f, 4.0f);
        for (float t = 6.0f; t < 60.0f && good; t += 4.0f) for (float s : {-0.22f, 0.0f, 0.22f}){
            const glm::vec2 q = p + out * t + along * t * s;
            const float free = toHouse(q);
            good = good && free > 1.5f && (t > 32.0f || isClear(q, 1.0f));
        }
        if (good && score > best){
            best = score;
            stand.exists = true;
            stand.position = p;
            stand.along = along;
            stand.out = out;
        }
    }
    if (stand.exists) findPlates(cell, water, isClear);
}

// Behind the board and to both sides of it, near ones and far ones. Everything or nothing
void Village::findPlates(glm::ivec2 cell, float water, const std::function<bool(glm::vec2, float)>& isClear){
    std::mt19937 generator((unsigned)cell.x * 6291469u ^ (unsigned)cell.y * 12582917u ^ 5u);
    auto random = [&](float from, float to){ return from + (to - from) * (float)(generator() >> 8) / 16777216.0f; };
    const glm::vec2 from = stand.shooter();
    const float eyes = height(from) + Stand::EYES, board = height(stand.position) + 1.06f;
    auto isGood = [&](glm::vec2 p, float room){
        // the trees of the next cell don't know about it
        if (glm::ivec2(glm::floor((p - room) / CELL)) != cell || glm::ivec2(glm::floor((p + room) / CELL)) != cell) return false;
        if (toHouse(p) < 1.5f + room || isPath(p) || !isClear(p, room)) return false;
        const float h = height(p);
        return h > water + 0.7f && std::max(std::fabs(height(p + stand.along) - h), std::fabs(height(p + stand.out) - h)) < 0.55f;
    };
    auto angleOf = [&](glm::vec2 p){ return std::atan2(glm::dot(p - from, stand.along), glm::dot(p - from, stand.out)); };
    std::vector<Stand::Plate>& plates = stand.plates;
    for (int i = 0; i < 1500 && (int)plates.size() < Stand::PLATES; ++i){
        // from the left to the right, so that they aren't all in the same corner
        const int k = (int)plates.size();
        const float away = random(5.0f, Stand::FURTHEST), angle = glm::mix(-0.46f, 0.46f, (k + random(0.0f, 1.0f)) / Stand::PLATES);
        Stand::Plate plate;
        plate.position = from + (Stand::SHOOTER + away) * (stand.out * std::cos(angle) + stand.along * std::sin(angle));
        plate.hangs = k % 3 == 1;
        plate.height = plate.hangs ? 1.40f : random(1.25f, 1.75f);
        if (!isGood(plate.position, plate.hangs ? 1.2f : 0.8f)) continue;
        if (std::any_of(plates.begin(), plates.end(), [&](const Stand::Plate& other){ return std::fabs(angleOf(other.position) - angle) < 0.07f || glm::distance(other.position, plate.position) < 2.2f; })) continue;
        // over the grass, and over what stands on the board
        const float top = height(plate.position) + plate.height;
        bool seen = true;
        for (float t = 0.1f; t < 0.99f && seen; t += 0.06f){
            const glm::vec2 q = glm::mix(from, plate.position, t);
            seen = toHouse(q) > 1.0f && glm::mix(eyes, top, t) - height(q) > 0.35f;
        }
        const float t = Stand::SHOOTER / ((Stand::SHOOTER + away) * std::cos(angle)), aside = std::fabs(std::tan(angle)) * Stand::SHOOTER;
        // and not behind the lanterns at the ends of the board
        seen = seen && std::fabs(aside - Stand::HALF - 0.42f) > 0.35f && (aside > Stand::HALF + 0.5f || glm::mix(eyes, top, t) - 0.3f * t > board + 0.10f);
        if (seen) plates.push_back(plate);
    }
    if ((int)plates.size() < Stand::PLATES){ plates.clear(); return; }
    for (int i = 0; i < 300 && stand.lamps.size() < 2; ++i){
        const float away = stand.lamps.empty() ? random(5.0f, 10.0f) : random(12.0f, 19.0f), angle = (stand.lamps.empty() ? -1.0f : 1.0f) * random(0.10f, 0.50f);
        const glm::vec2 p = from + (Stand::SHOOTER + away) * (stand.out * std::cos(angle) + stand.along * std::sin(angle));
        if (!isGood(p, 0.5f)) continue;
        // not in front of a plate
        if (std::all_of(plates.begin(), plates.end(), [&](const Stand::Plate& plate){ return std::fabs(angleOf(plate.position) - angle) * (Stand::SHOOTER + away) > 0.55f && glm::distance(plate.position, p) > 1.3f; })) stand.lamps.push_back(p);
    }
}

float Village::pierAt(glm::vec2 p, float ground) const{
    for (const Building& b : buildings[PIER]){
        const glm::vec2 way = p - glm::vec2(b.position.x, b.position.z);
        const float along = glm::dot(way, frontOf(b.yaw)), aside = std::fabs(glm::dot(way, rightOf(b.yaw)));
        if (along < -1.2f || along > b.size.z || aside > 0.5f * b.size.x) continue;
        // a step from the beach would be too high
        return glm::mix(ground, std::max(b.position.y, ground), glm::smoothstep(-1.2f, 0.4f, along));
    }
    return -1000.0f;
}

void Village::clearTrack(glm::ivec2 cell, float water){
    const auto tracks = Stretch::around(cell, 0.0f, water);
    auto isInTheWay = [&](const Building& b, float room){
        const glm::vec2 p(b.position.x, b.position.z), half(b.size.x * 0.5f, b.size.z * 0.5f), front = frontOf(b.yaw), right = rightOf(b.yaw);
        for (const auto& track : tracks){
            if (track->distanceTo(p) > glm::length(half) * 2.0f + 8.0f) continue;
            for (const Stretch::Point& q : track->points){
                if (!Stretch::isOpen(q)) continue;
                const glm::vec2 way = glm::vec2(q.position.x, q.position.z) - p, local(glm::dot(way, right), glm::dot(way, front));
                // piers begin at their position and reach into the water
                const glm::vec2 out = glm::abs(local - (&b >= buildings[PIER].data() && &b < buildings[PIER].data() + buildings[PIER].size() ? glm::vec2(0.0f, half.y) : glm::vec2(0.0f))) - half;
                if (glm::length(glm::max(out, 0.0f)) < room) return true;
            }
            // the platform
            for (const Stop* stop : {&track->from, &track->to}){
                if (!stop->station) continue;
                const glm::vec2 middle = glm::vec2(stop->position.x, stop->position.z) + glm::vec2(-stop->along.y, stop->along.x) * stop->side * 3.4f;
                for (float t = -34.5f; t < 35.0f; t += 1.5f){ // with the ramps
                    const glm::vec2 way = middle + stop->along * t - p;
                    if (glm::length(glm::max(glm::abs(glm::vec2(glm::dot(way, right), glm::dot(way, front))) - half, 0.0f)) < 2.4f) return true;
                }
            }
        }
        return false;
    };
    if (tracks.empty()) return;
    // the church doesn't work without its tower
    if (!buildings[TOWER].empty() && (isInTheWay(buildings[TOWER][0], 3.6f) || isInTheWay(buildings[HOUSE][0], 3.6f))){
        buildings[TOWER].clear();
        buildings[HOUSE].erase(buildings[HOUSE].begin());
    }
    for (int type : {HOUSE, LIGHTHOUSE, PIER, BOAT}){
        std::vector<Building> left;
        for (const Building& b : buildings[type]) if (!isInTheWay(b, 3.6f)) left.push_back(b);
        buildings[type].swap(left);
    }
    hasLighthouse = !buildings[LIGHTHOUSE].empty();
}

Village Village::generate(glm::ivec2 cell, float water, bool onlyPlan){
    Village v;
    std::mt19937 generator((unsigned)cell.x * 73856093u ^ (unsigned)cell.y * 19349663u ^ 5u);
    auto random = [&](float from, float to){
        return from + (to - from) * (float)(generator() >> 8) / 16777216.0f; // the same with every compiler
    };
    auto around = [](int i, int n){
        const float a = glm::two_pi<float>() * i / n;
        return glm::vec2(std::cos(a), std::sin(a));
    };

    // --- the best shore: much flat land, and the sea next to it
    const glm::vec2 corner = glm::vec2(cell) * CELL;
    glm::vec2 center(0.0f);
    float best = 0.0f;
    int land = 0;
    for (int i = 0; i < 350; ++i){
        const glm::vec2 p = corner + glm::vec2(random(EXTENT, CELL - EXTENT), random(EXTENT, CELL - EXTENT));
        const float h = height(p, 5);
        if (h < water + 1.0f || h > water + 9.0f) continue;
        int flat = 0, sea = 0;
        for (float r = 10.0f; r < 51.0f; r += 10.0f){
            for (int a = 0; a < 12; ++a){
                const glm::vec2 q = p + around(a, 12) * r;
                const float hq = height(q, 5);
                if (hq < water - 0.5f) ++sea;
                else if (hq > water + 1.2f && hq < water + 18.0f && glm::length(slopeAt(q)) < MAX_SLOPE) ++flat;
            }
        }
        const float score = (float)flat + 0.5f * std::min(sea, 16);
        if (sea >= 6 && flat >= 13 && score > best){
            best = score; center = p; land = flat;
        }
    }
    if (best <= 0.0f) return v;
    v.exists = true;
    v.center = glm::vec3(center.x, height(center), center.y);

    // --- buildings must not overlap
    struct Circle{ glm::vec2 p; float r; };
    std::vector<Circle> taken;
    auto isFree = [&](glm::vec2 p, float r){
        for (const Circle& c : taken)
            if (glm::distance(c.p, p) < c.r + r) return false;
        return true;
    };
    auto inside = [&](glm::vec2 p, float margin){
        const glm::vec2 d = glm::abs(p - center);
        return std::max(d.x, d.y) < EXTENT - margin;
    };
    // lowest and highest ground below a building
    auto groundBelow = [&](glm::vec2 p, float yaw, float width, float depth){
        glm::vec2 range(1e9f, -1e9f);
        for (float x : {-0.5f, 0.0f, 0.5f}){
            for (float z : {-0.5f, 0.0f, 0.5f}){
                const float h = height(p + rightOf(yaw) * x * width + frontOf(yaw) * z * depth);
                range = glm::vec2(std::min(range.x, h), std::max(range.y, h));
            }
        }
        return range;
    };
    // a bit of the back is in the slope, and the foundation fills the gap at the front
    auto floorOn = [](glm::vec2 range){ return range.y + 0.1f - 0.35f * (range.y - range.x); };
    const float MAX_STEP = 3.6f;
    // a village looks at the water
    auto downhill = [&](glm::vec2 p){
        const glm::vec2 s = slopeAt(p, 4.0f);
        return std::atan2(-s.x, -s.y);
    };

    const glm::vec3 white(0.70f, 0.69f, 0.65f);
    const glm::vec3 walls[] = {{0.36f, 0.036f, 0.026f}, {0.36f, 0.036f, 0.026f}, {0.58f, 0.29f, 0.055f}, white,
                               white, {0.09f, 0.17f, 0.28f}, {0.10f, 0.19f, 0.12f}, {0.46f, 0.36f, 0.22f}};
    const glm::vec3 slate(0.050f, 0.054f, 0.062f);
    const glm::vec3 roofs[] = {slate, slate, {0.25f, 0.075f, 0.040f}, {0.13f, 0.040f, 0.026f}, {0.085f, 0.115f, 0.032f}};

    // --- the church on the flattest place in the middle
    const int wantedHouses = glm::clamp((int)(land * 1.0f), 16, 38);
    if (land >= 15){
        glm::vec2 place(0.0f);
        glm::vec2 ground(0.0f, MAX_STEP);
        bool found = false;
        for (int i = 0; i < 200; ++i){
            const glm::vec2 p = center + around(generator() % 64, 64) * random(0.0f, 34.0f);
            const float h = height(p);
            if (h < water + 1.8f || h > water + 16.0f) continue;
            const float yaw = downhill(p);
            const glm::vec2 range = groundBelow(p - rightOf(yaw) * 1.3f, yaw, 11.0f, 4.6f); // with the tower
            if (range.y - range.x < ground.y - ground.x && range.x > water + 0.8f){ ground = range; place = p; found = true; }
        }
        if (found){
            const float yaw = downhill(place);
            const float floor = floorOn(ground);
            v.buildings[HOUSE].push_back({{place.x, floor, place.y}, yaw, {8.4f, 3.8f, 4.6f}, 3.9f, white, random(0, 1), slate, 1.0f});
            const glm::vec2 t = place - rightOf(yaw) * 5.3f;
            v.buildings[TOWER].push_back({{t.x, floor, t.y}, yaw, {2.7f, 8.2f, 2.7f}, 5.6f, white, random(0, 1), slate, 1.0f});
            taken.push_back({place - rightOf(yaw) * 1.5f, 7.0f});
        }
    }

    // --- piers with a red boathouse and boats
    auto addBoat = [&](glm::vec2 p, float yaw){
        const glm::vec3 hulls[] = {white, {0.30f, 0.030f, 0.022f}, {0.05f, 0.13f, 0.25f}, {0.06f, 0.17f, 0.14f}};
        const float length = random(3.2f, 5.0f);
        v.buildings[BOAT].push_back({{p.x, water, p.y}, yaw, {length, 0.75f, length * 0.36f}, 0.0f,
                                     hulls[generator() % 4], random(0, 1), white, 0.0f});
    };
    std::vector<glm::vec2> shores;
    for (int i = 0; i < 160 && shores.size() < (land > 25 ? 4u : 2u); ++i){
        glm::vec2 p = center + around(generator() % 64, 64) * random(0.0f, 45.0f);
        if (height(p) < water + 0.5f) continue;
        const float yaw = downhill(p);
        const glm::vec2 out = frontOf(yaw), side = rightOf(yaw);
        for (int step = 0; step < 40 && height(p) > water; ++step) p += out;
        const float length = random(9.0f, 13.0f);
        bool good = height(p) <= water && inside(p + out * (length + 6.0f), 3.0f);
        for (float t = 4.0f; t < length + 7.0f && good; t += 2.0f)
            good = height(p + out * t) < water - 0.8f;
        for (glm::vec2 other : shores)
            good = good && glm::distance(other, p) > 17.0f;
        const glm::vec2 hut = p + side * 4.2f - out * 1.2f;
        if (!good || !isFree(p, 2.0f)) continue;

        shores.push_back(p);
        const glm::vec2 start = p - out * 2.5f;
        v.buildings[PIER].push_back({{start.x, water + 0.85f, start.y}, yaw, {1.7f, 0.2f, length + 2.5f}, 0.0f,
                                     {0.17f, 0.13f, 0.095f}, random(0, 1), slate, 0.0f});
        taken.push_back({p - out * 1.5f, 2.6f});
        const glm::vec2 hutGround = groundBelow(hut, yaw + glm::half_pi<float>(), 4.8f, 3.2f);
        if (hutGround.x > water - 2.2f && hutGround.y < water + 1.4f && isFree(hut, 1.6f)){
            v.buildings[HOUSE].push_back({{hut.x, water + 0.75f, hut.y}, yaw + glm::half_pi<float>(), {4.8f, 1.9f, 3.2f}, 1.6f,
                                          walls[0], random(0, 1), slate, 0.0f});
            taken.push_back({hut, 3.0f});
        }
        addBoat(p + out * random(5.0f, 7.0f) + side * -2.0f, yaw + glm::half_pi<float>());
        if (random(0, 1) < 0.6f) addBoat(p + out * random(7.0f, 9.0f) + side * 2.2f, yaw - glm::half_pi<float>());
        const glm::vec2 anchor = p + out * random(18.0f, 34.0f) + side * random(-14.0f, 14.0f);
        if (height(anchor) < water - 3.0f && inside(anchor, 4.0f)) addBoat(anchor, random(0.0f, 6.28f));
    }

    // --- houses, most of them close to the water
    int houses = 0;
    for (int i = 0; i < 2500 && houses < wantedHouses; ++i){
        const glm::vec2 p = center + around(generator() % 256, 256) * 56.0f * std::sqrt(random(0.0f, 1.0f));
        const float h = height(p) - water;
        if (h < 1.3f || h > 20.0f || random(0, 1) > std::exp(-(h - 1.3f) / 11.0f)) continue;
        const float w = random(4.5f, 6.4f), d = random(3.4f, 4.3f);
        if (!isFree(p, w * 0.5f + 0.9f) || glm::length(slopeAt(p)) > MAX_SLOPE) continue;
        const float yaw = downhill(p) + random(-0.16f, 0.16f) + (random(0, 1) < 0.2f ? glm::half_pi<float>() : 0.0f);
        const glm::vec2 ground = groundBelow(p, yaw, w, d);
        if (ground.y - ground.x > MAX_STEP || ground.x < water + 0.6f) continue;
        const float walls2 = random(0, 1) < 0.35f ? random(4.5f, 4.8f) : random(2.4f, 2.7f);
        v.buildings[HOUSE].push_back({{p.x, floorOn(ground), p.y}, yaw, {w, walls2, d}, d * 0.5f * random(0.80f, 1.08f),
                                      walls[generator() % 8], random(0, 1), roofs[generator() % 5], 1.0f});
        taken.push_back({p, w * 0.5f + 0.9f});
        ++houses;
    }

    // --- the lighthouse where the sea is on most sides
    int mostSea = 7;
    glm::vec2 place(0.0f);
    for (int i = 0; i < 500; ++i){
        const glm::vec2 p = center + around(generator() % 128, 128) * random(30.0f, 88.0f);
        const float h = height(p) - water;
        if (h < 0.8f || h > 12.0f || !inside(p, 5.0f) || !isFree(p, 6.0f)) continue;
        const glm::vec2 ground = groundBelow(p, 0.0f, 5.2f, 5.2f);
        if (ground.y - ground.x > 3.0f) continue;
        int sea = 0;
        for (int a = 0; a < 12; ++a)
            for (float r : {12.0f, 26.0f})
                sea += height(p + around(a, 12) * r, 5) < water;
        if (sea > mostSea){ mostSea = sea; place = p; }
    }
    if (mostSea > 7){
        const Building b{{place.x, floorOn(groundBelow(place, 0.0f, 5.2f, 5.2f)), place.y}, 0.0f, {4.4f, 16.0f, 4.4f}, 1.7f, white, random(0, 1), {0.33f, 0.030f, 0.022f}, 0.0f};
        v.buildings[LIGHTHOUSE].push_back(b);
        v.hasLighthouse = true;
        v.turning = mayTurn(cell);
        v.lamp = b.position + glm::vec3(0.0f, b.size.y + 0.95f, 0.0f);
    }

    if (onlyPlan) return v;
    v.clearTrack(cell, water);
    for (auto& list : v.buildings)
        for (Building& b : list)
            measureHorizons(b.position + Y_AXIS * b.size.y * 0.6f, b.horizons, 6.0f, 1.3f);

    // --- the ground
    std::vector<glm::vec4> ground(GROUND_SIZE * GROUND_SIZE, glm::vec4(0.0f));
    const float TEXEL = 2.0f * EXTENT / GROUND_SIZE;
    // calls f(texel, world position) for everything that is not further than reach from the box a, b
    auto paint = [&](glm::vec2 a, glm::vec2 b, float reach, auto f){
        const glm::ivec2 lo = glm::max(glm::ivec2((glm::min(a, b) - reach - center + EXTENT) / TEXEL), 0);
        const glm::ivec2 hi = glm::min(glm::ivec2((glm::max(a, b) + reach - center + EXTENT) / TEXEL), GROUND_SIZE - 1);
        for (int i = lo.y; i <= hi.y; ++i)
            for (int j = lo.x; j <= hi.x; ++j)
                f(ground[i * GROUND_SIZE + j], center - EXTENT + (glm::vec2(j, i) + 0.5f) * TEXEL);
    };
    std::vector<glm::vec2> doors;
    std::vector<Place> found;
    for (int type : {HOUSE, TOWER, LIGHTHOUSE}){
        for (const Building& b : v.buildings[type]){
            const glm::vec2 p(b.position.x, b.position.z), front = frontOf(b.yaw), right = rightOf(b.yaw);
            paint(p, p, 9.0f, [&](glm::vec4& t, glm::vec2 q){
                const glm::vec2 local(glm::dot(q - p, right), glm::dot(q - p, front));
                const glm::vec2 out = glm::max(glm::abs(local) - glm::vec2(b.size.x, b.size.z) * 0.5f, 0.0f);
                t.y = std::max(t.y, std::exp(-glm::length(out) * 0.9f));
            });
            if (b.windows < 0.5f) continue;
            const glm::vec2 door = p + front * (b.size.z * 0.5f + 1.2f);
            paint(door, door, 13.0f, [&](glm::vec4& t, glm::vec2 q){
                const glm::vec2 d = q - door;
                t.x += 0.55f * std::exp(-glm::dot(d, d) / 16.0f);
            });
            if (type == HOUSE){
                doors.push_back(door);
                const bool church = b.size.y > 3.0f && b.size.x > 8.0f;
                found.push_back({church ? Place::CHURCH : Place::DOOR, door, front, p + front * (b.size.z * 0.5f - 0.35f)});
            }
        }
    }
    for (glm::vec2 s : shores)
        if (std::any_of(v.buildings[PIER].begin(), v.buildings[PIER].end(), [s](const Building& b){ return glm::distance(s, glm::vec2(b.position.x, b.position.z)) < 3.0f; })) doors.push_back(s - glm::normalize(s - center + 0.001f) * 1.5f);
    for (const Building& b : v.buildings[PIER]){
        const glm::vec2 out = frontOf(b.yaw), start(b.position.x, b.position.z);
        found.push_back({Place::PIER, start - out * 1.4f, out, start + out * (b.size.z - 0.9f)});
    }
    // every door has a path to the nearest one that is closer to the middle
    std::sort(doors.begin(), doors.end(), [&](glm::vec2 a, glm::vec2 b){ return glm::distance(a, center) < glm::distance(b, center); });
    for (size_t i = 1; i < doors.size(); ++i){
        size_t to = 0;
        for (size_t j = 1; j < i; ++j)
            if (glm::distance(doors[i], doors[j]) < glm::distance(doors[i], doors[to])) to = j;
        const glm::vec2 a = doors[i], ab = doors[to] - a;
        if (glm::length(ab) > 40.0f) continue;
        paint(a, doors[to], 3.0f, [&](glm::vec4& t, glm::vec2 q){
            const float along = glm::clamp(glm::dot(q - a, ab) / (glm::dot(ab, ab) + 0.001f), 0.0f, 1.0f);
            t.z = std::max(t.z, glm::smoothstep(1.5f, 0.5f, glm::distance(q, a + ab * along)));
        });
    }
    v.places = found;
    v.ground.resize(ground.size());
    for (size_t i = 0; i < ground.size(); ++i)
        v.ground[i] = glm::u8vec4(glm::clamp(ground[i], 0.0f, 1.0f) * 255.0f + 0.5f);
    v.findStand(cell, water);
    return v;
}

// ---------------------------------------------------------------------------------------------

Villages::Villages(float waterHeight) :waterHeight(waterHeight) {}

Villages::~Villages(){
    for (auto& [cell, entry] : entries) release(entry);
    if (!meshBuffer) return;
    glDeleteBuffers(1, &meshBuffer);
    glDeleteTextures(1, &groundTexture);
    glDeleteTextures(1, &shadowTexture);
    glDeleteFramebuffers(1, &shadowFBO);
}

void Villages::release(Entry& entry){
    if (!entry.VAO) return;
    glDeleteVertexArrays(1, &entry.VAO);
    glDeleteBuffers(1, &entry.buffer);
    entry.VAO = 0;
}

void Villages::update(glm::vec3 position){
    camera = position;
    const glm::vec2 here(camera.x, camera.z);
    auto middle = [](Cell c){ return (glm::vec2(c.first, c.second) + 0.5f) * Village::CELL; };

    for (auto it = pending.begin(); it != pending.end();){
        if (it->second.wait_for(std::chrono::seconds(0)) == std::future_status::ready){
            entries[it->first].village = it->second.get();
            it = pending.erase(it);
        }
        else ++it;
    }

    // the nearest missing one first
    const int reach = (int)std::ceil(VIEW_DISTANCE / Village::CELL) + 1;
    const glm::ivec2 home(glm::floor(here / Village::CELL));
    while (pending.size() < 2){
        float closest = VIEW_DISTANCE + Village::CELL * 0.75f;
        Cell next;
        bool found = false;
        for (int i = -reach; i <= reach; ++i){
            for (int j = -reach; j <= reach; ++j){
                const Cell c(home.x + i, home.y + j);
                const float d = glm::distance(middle(c), here);
                if (d < closest && !entries.count(c) && !pending.count(c)){ closest = d; next = c; found = true; }
            }
        }
        if (!found) break;
        pending[next] = std::async(std::launch::async, Village::generate, glm::ivec2(next.first, next.second), waterHeight, false);
    }

    nearest.clear();
    for (auto it = entries.begin(); it != entries.end();){
        if (glm::distance(middle(it->first), here) > 2.0f * VIEW_DISTANCE){
            release(it->second);
            it = entries.erase(it);
            continue;
        }
        if (it->second.village.exists) nearest.push_back(it->first);
        ++it;
    }
    auto distance = [&](Cell c){
        const glm::vec3 p = entries[c].village.center;
        return glm::distance(glm::vec2(p.x, p.z), here);
    };
    std::sort(nearest.begin(), nearest.end(), [&](Cell a, Cell b){ return distance(a) < distance(b); });
}

bool Villages::findTarget(glm::vec2 from, float closest, float furthest, unsigned int random, glm::vec3& target, bool withPier) const{
    std::vector<glm::vec3> good;
    for (Cell c : nearest){
        const glm::vec3 p = entries.at(c).village.center;
        const float d = glm::distance(glm::vec2(p.x, p.z), from);
        if (withPier && entries.at(c).village.buildings[Village::PIER].empty()) continue;
        if (d > closest && d < furthest) good.push_back(p);
    }
    if (good.empty()) return false;
    target = good[random % good.size()];
    return true;
}

bool Villages::findDock(glm::vec2 from, glm::vec2& position, float& heading) const{
    float best = 1e9f;
    for (Cell c : nearest){
        for (const Building& pier : entries.at(c).village.buildings[Village::PIER]){
            const glm::vec2 out = frontOf(pier.yaw);
            const glm::vec2 p = glm::vec2(pier.position.x, pier.position.z) + out * (pier.size.z + Boat::LENGTH * 0.5f + 0.8f);
            float distance = glm::distance(p, from);
            // rather a bit further away than right in front of a rock
            for (float t = 10.0f; t < 110.0f; t += 5.0f)
                if (Village::height(p + out * t, 6) > waterHeight - 1.0f){ distance += 110.0f - t; break; }
            bool deep = true;
            for (float t : {-3.0f, 0.0f, 3.5f, 7.0f})
                deep = deep && Village::height(p + out * t) < waterHeight - Boat::DRAFT - 0.1f;
            if (!deep || distance >= best) continue;
            best = distance;
            position = p;
            heading = 180.0f - glm::degrees(pier.yaw);
        }
    }
    return best < 1e9f;
}

void Villages::findObstacles(glm::vec2 p, std::vector<Boat::Obstacle>& obstacles, bool piers) const{
    obstacles.clear();
    if (!enabled) return;
    for (Cell c : nearest){
        const Village& v = entries.at(c).village;
        if (glm::distance(glm::vec2(v.center.x, v.center.z), p) > Village::EXTENT * 1.5f + 10.0f) continue;
        if (piers) for (const Building& b : v.buildings[Village::PIER]){
            const glm::vec2 a(b.position.x, b.position.z);
            obstacles.push_back({a, a + frontOf(b.yaw) * (b.size.z - b.size.x * 0.5f), b.size.x * 0.5f});
        }
        for (const Building& b : v.buildings[Village::BOAT]){
            const glm::vec2 m(b.position.x, b.position.z), along = rightOf(b.yaw) * (b.size.x - b.size.z) * 0.5f;
            obstacles.push_back({m - along, m + along, b.size.z * 0.5f});
        }
    }
}

float Villages::pierAt(glm::vec2 p, float ground) const{
    if (enabled) for (Cell c : nearest){
        const Village& v = entries.at(c).village;
        if (glm::distance(glm::vec2(v.center.x, v.center.z), p) > Village::EXTENT * 1.5f) continue;
        const float height = v.pierAt(p, ground);
        if (height > -999.0f) return height;
    }
    return -1000.0f;
}

void Villages::findHouses(glm::vec2 p, std::vector<Boat::Obstacle>& obstacles) const{
    if (!enabled) return;
    for (Cell c : nearest){
        const Village& v = entries.at(c).village;
        if (glm::distance(glm::vec2(v.center.x, v.center.z), p) > Village::EXTENT * 1.5f + 10.0f) continue;
        for (int type : {Village::HOUSE, Village::TOWER, Village::LIGHTHOUSE}){
            for (const Building& b : v.buildings[type]){
                const glm::vec2 m(b.position.x, b.position.z);
                if (glm::distance(m, p) > 25.0f) continue;
                // two lines along the longer side fill the corners better than one
                const bool wide = b.size.x > b.size.z;
                const float half = 0.5f * std::max(b.size.x, b.size.z), thin = 0.5f * std::min(b.size.x, b.size.z), r = 0.5f * thin;
                const glm::vec2 along = (wide ? rightOf(b.yaw) : frontOf(b.yaw)) * (half - r), across = (wide ? frontOf(b.yaw) : rightOf(b.yaw)) * (thin - r);
                for (float s : {-1.0f, 1.0f}) obstacles.push_back({m - along + across * s, m + along + across * s, r});
            }
        }
    }
}

void Villages::findPiers(glm::vec2 p, float within, std::vector<Deliveries::Pier>& piers) const{
    piers.clear();
    if (!enabled) return;
    for (Cell c : nearest){
        const Village& v = entries.at(c).village;
        const glm::vec2 center(v.center.x, v.center.z);
        if (glm::distance(center, p) > within + Village::EXTENT * 1.5f) continue;
        for (const Building& b : v.buildings[Village::PIER]){
            const glm::vec2 out = frontOf(b.yaw), end = glm::vec2(b.position.x, b.position.z) + out * b.size.z;
            if (glm::distance(end, p) < within) piers.push_back({{end.x, b.position.y, end.y}, out, b.size.z, center});
        }
    }
}

const Village* Villages::find(glm::ivec2 cell) const{
    const auto it = entries.find({cell.x, cell.y});
    return it == entries.end() ? nullptr : &it->second.village;
}

bool Village::mayTurn(glm::ivec2 cell){
    return ((cell.x % 3) + 3) % 3 == 0 && ((cell.y % 3) + 3) % 3 == 1;
}

void Villages::addLights(Lighting& lighting) const{
    if (!enabled) return;
    int count = 0;
    for (Cell c : nearest){
        const Village& v = entries.at(c).village;
        if (!v.hasLighthouse || !v.turning) continue;
        const float distance = glm::distance(v.lamp, camera);
        lighting.beaconPos[count] = v.lamp;
        lighting.beaconStrength[count] = glm::smoothstep(0.30f, 0.65f, lighting.night) * (1.0f - glm::smoothstep(0.6f * Village::BEAM_REACH, Village::BEAM_REACH, distance));
        if (++count == Lighting::BEACONS) break;
    }
}

/*
All buildings are made of a few meshes that are stretched to the size of the building.
Every vertex is a factor for half the width, the height and half the depth, then an offset that
is not stretched, a factor for the height of the roof and the material, see village_f.glsl.
*/
void Villages::createMeshes(){
    enum Material {WALL, ROOF, STONE, WHITE, WOOD, LAMP, STRIPES, PAINT, GLASS};
    struct Vertex{ glm::vec3 scale, offset; float roof, material; };
    std::vector<Vertex> mesh;
    using P = std::pair<glm::vec4, glm::vec3>; // scale and roof, offset

    auto triangle = [&](P a, P b, P c, float material){
        for (const P& p : {a, b, c})
            mesh.push_back({glm::vec3(p.first), p.second, p.first.w, material});
    };
    auto quad = [&](P a, P b, P c, P d, float material){
        triangle(a, b, c, material);
        triangle(a, c, d, material);
    };
    // a box between two corners, without the bottom
    auto box = [&](P lo, P hi, float material){
        auto corner = [&](int x, int y, int z){
            const P &X = x ? hi : lo, &Y = y ? hi : lo, &Z = z ? hi : lo;
            return P(glm::vec4(X.first.x, Y.first.y, Z.first.z, Y.first.w), glm::vec3(X.second.x, Y.second.y, Z.second.z));
        };
        quad(corner(0,0,0), corner(1,0,0), corner(1,1,0), corner(0,1,0), material);
        quad(corner(0,0,1), corner(1,0,1), corner(1,1,1), corner(0,1,1), material);
        quad(corner(0,0,0), corner(0,0,1), corner(0,1,1), corner(0,1,0), material);
        quad(corner(1,0,0), corner(1,0,1), corner(1,1,1), corner(1,1,0), material);
        quad(corner(0,1,0), corner(1,1,0), corner(1,1,1), corner(0,1,1), material);
    };
    auto begin = [&](int type, int simple = 0){ meshFirst[simple][type] = (int)mesh.size(); };
    auto end = [&](int type, int simple = 0){ meshCount[simple][type] = (int)mesh.size() - meshFirst[simple][type]; };
    const glm::vec3 none(0.0f);
    const float DEEP = -3.2f; // how far foundations go down

    begin(Village::HOUSE);
    box({{-1, 0, -1, 0}, {-0.07f, DEEP, -0.07f}}, {{1, 0, 1, 0}, {0.07f, 0, 0.07f}}, STONE);
    box({{-1, 0, -1, 0}, none}, {{1, 1, 1, 0}, none}, WALL);
    for (float x : {-1.0f, 1.0f})
        triangle({{x, 1, -1, 0}, none}, {{x, 1, 1, 0}, none}, {{x, 1, 0, 1}, none}, WALL);
    for (float z : {-1.0f, 1.0f}){
        const float over = 0.32f, drop = -0.30f;
        const P e0({-1, 1, z, 0}, {-over, drop + 0.16f, z * over}), e1({1, 1, z, 0}, {over, drop + 0.16f, z * over});
        const P r0({-1, 1, 0, 1}, {-over, 0.16f, 0}), r1({1, 1, 0, 1}, {over, 0.16f, 0});
        auto below = [](P p){ p.second.y -= 0.17f; return p; };
        quad(e0, e1, r1, r0, ROOF);
        quad(below(e0), below(e1), below(r1), below(r0), WHITE);
        quad(e0, e1, below(e1), below(e0), WHITE);
        quad(e0, r0, below(r0), below(e0), WHITE);
        quad(e1, r1, below(r1), below(e1), WHITE);
    }
    box({{0.45f, 1, 0, 1}, {-0.28f, -0.8f, -0.26f}}, {{0.45f, 1, 0, 1}, {0.28f, 0.75f, 0.26f}}, STONE);
    end(Village::HOUSE);

    begin(Village::TOWER);
    box({{-1, 0, -1, 0}, {-0.07f, DEEP, -0.07f}}, {{1, 0, 1, 0}, {0.07f, 0, 0.07f}}, STONE);
    box({{-1, 0, -1, 0}, none}, {{1, 1, 1, 0}, none}, WALL);
    {
        const float o = 0.18f;
        const P c[] = {{{-1, 1, -1, 0}, {-o, 0, -o}}, {{1, 1, -1, 0}, {o, 0, -o}}, {{1, 1, 1, 0}, {o, 0, o}}, {{-1, 1, 1, 0}, {-o, 0, o}}};
        for (int i = 0; i < 4; ++i) triangle(c[i], c[(i + 1) % 4], {{0, 1, 0, 1}, none}, ROOF);
    }
    end(Village::TOWER);

    begin(Village::LIGHTHOUSE);
    {
        const int N = 16;
        // a ring around the axis: factor of the radius, of the height, offset upwards, of the roof
        auto ring = [&](int i, float r, float y, float up, float roof = 0.0f){
            const float a = glm::two_pi<float>() * i / N;
            return P({r * std::cos(a), y, r * std::sin(a), roof}, {0, up, 0});
        };
        for (int i = 0; i < N; ++i){
            auto band = [&](float r0, float y0, float u0, float r1, float y1, float u1, float material, float roof = 0.0f){
                quad(ring(i, r0, y0, u0), ring(i + 1, r0, y0, u0), ring(i + 1, r1, y1, u1, roof), ring(i, r1, y1, u1, roof), material);
            };
            band(1.25f, 0, DEEP, 1.25f, 0, 0.0f, STONE);
            band(1.25f, 0, 0.0f, 0.90f, 0, 0.0f, STONE);
            band(1.00f, 0, 0.0f, 0.62f, 1, 0.0f, STRIPES);
            band(0.62f, 1, 0.0f, 0.95f, 1, 0.0f, WOOD);  // gallery
            band(0.95f, 1, 0.0f, 0.95f, 1, 0.22f, WOOD);
            band(0.95f, 1, 0.22f, 0.0f, 1, 0.22f, WOOD);
            band(0.46f, 1, 0.22f, 0.46f, 1, 1.70f, LAMP);
            band(0.62f, 1, 1.70f, 0.0f, 1, 1.70f, ROOF, 1.0f);
        }
    }
    end(Village::LIGHTHOUSE);

    begin(Village::PIER);
    // starts at the origin and goes to the front
    box({{-1, 0, 0, 0}, {0, -0.2f, 0}}, {{1, 0, 2, 0}, none}, WOOD);
    for (float z : {0.4f, 0.93f, 1.46f, 1.98f})
        for (float x : {-1.0f, 1.0f})
            box({{x, 0, z, 0}, {-0.13f, -7.0f, -0.13f}}, {{x, 0, z, 0}, {0.13f, 0.35f, 0.13f}}, WOOD);
    box({{0.85f, 0, 1.9f, 0}, {-0.05f, 0, -0.05f}}, {{0.85f, 0, 1.9f, 0}, {0.05f, 2.2f, 0.05f}}, WOOD);
    box({{0.85f, 0, 1.9f, 0}, {-0.15f, 2.2f, -0.15f}}, {{0.85f, 0, 1.9f, 0}, {0.15f, 2.55f, 0.15f}}, LAMP);
    end(Village::PIER);

    begin(Village::BOAT);
    {
        // half of the outline, from the stern to the bow
        const glm::vec3 deck[] = {{-1.0f, 0.95f, 0.72f}, {-0.2f, 0.85f, 1.0f}, {0.45f, 0.95f, 0.80f}, {1.0f, 1.35f, 0.0f}};
        for (float side : {-1.0f, 1.0f}){
            auto top  = [&](int i, float in = 0.0f){ return P({deck[i].x, deck[i].y, side * deck[i].z * (1.0f - in), 0}, none); };
            auto keel = [&](int i){ return P({deck[i].x * 0.86f, -0.5f, side * deck[i].z * 0.55f, 0}, none); };
            auto low  = [&](int i){ return P({deck[i].x * 0.96f, 0.55f, side * deck[i].z * 0.88f, 0}, none); };
            for (int i = 0; i < 3; ++i){
                quad(keel(i), keel(i + 1), top(i + 1), top(i), PAINT);
                quad(low(i), low(i + 1), top(i + 1, 0.10f), top(i, 0.10f), WOOD);
                quad(top(i), top(i + 1), top(i + 1, 0.10f), top(i, 0.10f), WHITE);
                quad(low(i), low(i + 1), {{deck[i + 1].x * 0.96f, 0.55f, 0, 0}, none}, {{deck[i].x * 0.96f, 0.55f, 0, 0}, none}, WOOD);
            }
            quad(keel(0), top(0), {{-1.0f, 0.95f, 0, 0}, none}, {{-0.86f, -0.5f, 0, 0}, none}, PAINT);
        }
        box({{-0.60f, 0.55f, -0.48f, 0}, none}, {{-0.05f, 1.6f, 0.48f, 0}, none}, WHITE);
        box({{-0.60f, 1.6f, -0.48f, 0}, {0, 0, 0}}, {{-0.05f, 2.15f, 0.48f, 0}, none}, GLASS);
        box({{-0.60f, 2.15f, -0.48f, 0}, {-0.1f, 0, -0.1f}}, {{-0.05f, 2.15f, 0.48f, 0}, {0.1f, 0.1f, 0.1f}}, WHITE);
        box({{0.15f, 0.55f, 0, 0}, {-0.04f, 0, -0.04f}}, {{0.15f, 0.55f, 0, 0}, {0.04f, 2.6f, 0.04f}}, WOOD);
        box({{0.15f, 0.55f, 0, 0}, {-0.07f, 2.6f, -0.07f}}, {{0.15f, 0.55f, 0, 0}, {0.07f, 2.75f, 0.07f}}, LAMP);
    }
    end(Village::BOAT);

    // --- the simple versions, also for the shadows
    for (int type = 0; type < Village::TYPES; ++type){
        meshFirst[1][type] = meshFirst[0][type];
        meshCount[1][type] = meshCount[0][type];
    }
    begin(Village::HOUSE, 1);
    box({{-1, 0, -1, 0}, {0, DEEP, 0}}, {{1, 1, 1, 0}, none}, WALL);
    for (float x : {-1.0f, 1.0f})
        triangle({{x, 1, -1, 0}, none}, {{x, 1, 1, 0}, none}, {{x, 1, 0, 1}, none}, WALL);
    for (float z : {-1.0f, 1.0f})
        quad({{-1, 1, z, 0}, {-0.32f, -0.14f, z * 0.32f}}, {{1, 1, z, 0}, {0.32f, -0.14f, z * 0.32f}},
             {{1, 1, 0, 1}, {0.32f, 0.16f, 0}}, {{-1, 1, 0, 1}, {-0.32f, 0.16f, 0}}, ROOF);
    end(Village::HOUSE, 1);
    begin(Village::PIER, 1);
    box({{-1, 0, 0, 0}, {0, -0.2f, 0}}, {{1, 0, 2, 0}, none}, WOOD);
    box({{0.85f, 0, 1.9f, 0}, {-0.15f, 2.2f, -0.15f}}, {{0.85f, 0, 1.9f, 0}, {0.15f, 2.55f, 0.15f}}, LAMP);
    end(Village::PIER, 1);

    glGenBuffers(1, &meshBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, meshBuffer);
    glBufferData(GL_ARRAY_BUFFER, mesh.size() * sizeof(Vertex), mesh.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void Villages::createTextures(){
    glActiveTexture(GL_TEXTURE0 + GROUND_UNIT);
    glGenTextures(1, &groundTexture);
    glBindTexture(GL_TEXTURE_2D_ARRAY, groundTexture);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, Village::GROUND_SIZE, Village::GROUND_SIZE, GROUNDS, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glActiveTexture(GL_TEXTURE0 + SHADOW_UNIT);
    glGenTextures(1, &shadowTexture);
    glBindTexture(GL_TEXTURE_2D_ARRAY, shadowTexture);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, SHADOW_RESOLUTION, SHADOW_RESOLUTION, SHADOWS, 0,
                 GL_DEPTH_COMPONENT, GL_FLOAT, NULL);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);

    glGenFramebuffers(1, &shadowFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFBO);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, shadowTexture, 0, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        std::cerr << "ERROR::FRAMEBUFFER:: Village shadow framebuffer is not complete!" << std::endl;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glActiveTexture(GL_TEXTURE0);
}

void Villages::upload(Entry& entry){
    std::vector<Village::Building> all;
    for (int type = 0; type < Village::TYPES; ++type){
        entry.first[type] = (int)all.size();
        all.insert(all.end(), entry.village.buildings[type].begin(), entry.village.buildings[type].end());
    }

    glGenVertexArrays(1, &entry.VAO);
    glGenBuffers(1, &entry.buffer);
    glBindVertexArray(entry.VAO);
    auto attribute = [](int index, int size, GLenum type, size_t stride, size_t offset, int divisor){
        glEnableVertexAttribArray(index);
        glVertexAttribPointer(index, size, type, GL_TRUE, (GLsizei)stride, (void*)offset);
        glVertexAttribDivisor(index, divisor);
    };
    glBindBuffer(GL_ARRAY_BUFFER, meshBuffer);
    attribute(0, 3, GL_FLOAT, 8 * sizeof(float), 0, 0);
    attribute(1, 3, GL_FLOAT, 8 * sizeof(float), 3 * sizeof(float), 0);
    attribute(2, 2, GL_FLOAT, 8 * sizeof(float), 6 * sizeof(float), 0);

    glBindBuffer(GL_ARRAY_BUFFER, entry.buffer);
    glBufferData(GL_ARRAY_BUFFER, all.size() * sizeof(Village::Building), all.data(), GL_STATIC_DRAW);
    attribute(3, 4, GL_FLOAT, sizeof(Village::Building), offsetof(Village::Building, position), 1);
    attribute(4, 4, GL_FLOAT, sizeof(Village::Building), offsetof(Village::Building, size), 1);
    attribute(5, 4, GL_FLOAT, sizeof(Village::Building), offsetof(Village::Building, color), 1);
    attribute(6, 4, GL_FLOAT, sizeof(Village::Building), offsetof(Village::Building, roofColor), 1);
    for (int i = 0; i < 3; ++i)
        attribute(7 + i, 4, GL_UNSIGNED_BYTE, sizeof(Village::Building), offsetof(Village::Building, horizons) + 4 * i, 1);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void Villages::drawVillage(Shader& shader, const Entry& entry, bool detailed) const{
    const int k = detailed ? 0 : 1;
    glBindVertexArray(entry.VAO);
    for (int type = 0; type < Village::TYPES; ++type){
        const int count = (int)entry.village.buildings[type].size();
        if (!count) continue;
        shader.setInt("type", type);
        glDrawArraysInstancedBaseInstance(GL_TRIANGLES, meshFirst[k][type], meshCount[k][type], count, entry.first[type]);
    }
    glBindVertexArray(0);
}

void Villages::drawShadows(Shader& shader, glm::vec3 lightDirection){
    if (!meshBuffer){
        createMeshes();
        createTextures();
    }
    for (Cell c : nearest){
        if (!entries[c].VAO){
            upload(entries[c]);
            break; // one per frame is enough
        }
    }

    // the ground textures of the nearest villages, a village keeps its layer as long as possible
    const size_t wanted = std::min(nearest.size(), (size_t)GROUNDS);
    for (size_t i = 0; i < wanted; ++i){
        int layer = -1;
        bool there = false;
        for (int k = 0; k < GROUNDS; ++k){
            there |= groundUsed[k] && groundCells[k] == nearest[i];
            const bool needed = groundUsed[k] && std::find(nearest.begin(), nearest.begin() + wanted, groundCells[k]) != nearest.begin() + wanted;
            if (!needed) layer = k;
        }
        if (there || layer < 0) continue;
        groundUsed[layer] = true;
        groundCells[layer] = nearest[i];
        glActiveTexture(GL_TEXTURE0 + GROUND_UNIT);
        glBindTexture(GL_TEXTURE_2D_ARRAY, groundTexture);
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, layer, Village::GROUND_SIZE, Village::GROUND_SIZE, 1,
                        GL_RGBA, GL_UNSIGNED_BYTE, entries[nearest[i]].village.ground.data());
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    }

    // the same for the shadow maps
    const size_t shadows = std::min(nearest.size(), (size_t)SHADOWS);
    for (int layer = 0; layer < SHADOWS; ++layer) shadowFade[layer] = 0.0f;
    if (!enabled) return;
    for (size_t i = 0; i < shadows; ++i){
        int layer = -1;
        for (int k = 0; k < SHADOWS; ++k)
            if (shadowLight[k] != glm::vec3(0.0f) && shadowCells[k] == nearest[i]) layer = k;
        for (int k = 0; k < SHADOWS && layer < 0; ++k)
            if (shadowLight[k] == glm::vec3(0.0f) || std::find(nearest.begin(), nearest.begin() + shadows, shadowCells[k]) == nearest.begin() + shadows) layer = k;
        if (layer < 0) continue;

        const Entry& entry = entries[nearest[i]];
        const glm::vec3 center = entry.village.center;
        const float fade = glm::smoothstep(420.0f, 320.0f, glm::distance(center, camera));
        if (!entry.VAO || fade <= 0.0f) continue;
        shadowFade[layer] = fade;
        // the sun needs a quarter of a second for this angle, nobody can see such a small step
        if (shadowCells[layer] == nearest[i] && glm::distance(shadowLight[layer], lightDirection) < 0.0022f) continue;
        shadowCells[layer] = nearest[i];
        shadowLight[layer] = lightDirection;

        // everything is inside of this sphere
        const float r = Village::EXTENT * 1.25f;
        const glm::mat4 view = glm::lookAt(center + lightDirection * 2.0f * r, center, Y_AXIS);
        shadowMatrix[layer] = glm::ortho(-r, r, -r, r, 0.0f, 4.0f * r) * view;

        GLint viewport[4];
        glGetIntegerv(GL_VIEWPORT, viewport);
        glViewport(0, 0, SHADOW_RESOLUTION, SHADOW_RESOLUTION);
        glBindFramebuffer(GL_FRAMEBUFFER, shadowFBO);
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, shadowTexture, 0, layer);
        glDisable(GL_CLIP_DISTANCE0);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(1.5f, 3.0f);
        glClear(GL_DEPTH_BUFFER_BIT);
        shader.setMatrix("view", glm::mat4(1.0f));
        shader.setMatrix("proj", shadowMatrix[layer]);
        drawVillage(shader, entry, false);
        glDisable(GL_POLYGON_OFFSET_FILL);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    }
}

void Villages::bind(Shader& shader, bool reflected) const{
    glActiveTexture(GL_TEXTURE0 + GROUND_UNIT);
    glBindTexture(GL_TEXTURE_2D_ARRAY, groundTexture);
    glActiveTexture(GL_TEXTURE0 + SHADOW_UNIT);
    glBindTexture(GL_TEXTURE_2D_ARRAY, shadowTexture);
    glActiveTexture(GL_TEXTURE0);
    shader.setInt("villageGround", GROUND_UNIT);
    shader.setInt("villageShadows", SHADOW_UNIT);
    for (int i = 0; i < GROUNDS; ++i){
        glm::vec4 area(0.0f); // center, size, used
        if (enabled && !reflected && groundUsed[i] && entries.count(groundCells[i])){
            const glm::vec3 c = entries.at(groundCells[i]).village.center;
            area = glm::vec4(c.x, c.z, 2.0f * Village::EXTENT, 1.0f);
        }
        shader.setVec4("villageArea[" + std::to_string(i) + "]", area);
    }
    for (int i = 0; i < SHADOWS; ++i){
        shader.setMatrix("villageShadowMat[" + std::to_string(i) + "]", shadowMatrix[i]);
        shader.setFloat("villageShadowFade[" + std::to_string(i) + "]", reflected ? 0.0f : shadowFade[i]);
    }
}

void Villages::draw(Shader& shader, const glm::mat4& viewProj, bool reflected){
    if (!enabled) return;
    const float furthest = reflected ? REFLECTION_DISTANCE : VIEW_DISTANCE + Village::EXTENT;
    for (Cell c : nearest){
        const Entry& entry = entries[c];
        const glm::vec3 p = entry.village.center;
        const float distance = glm::distance(p, camera);
        if (!entry.VAO || distance > furthest) continue;
        const glm::vec3 r(Village::EXTENT, 45.0f, Village::EXTENT);
        if (boxInFrustum(viewProj, p - r, p + r)) drawVillage(shader, entry, !reflected && distance < DETAIL_DISTANCE);
    }
}
