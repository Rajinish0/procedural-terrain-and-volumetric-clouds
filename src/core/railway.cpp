#include "railway.h"
#include "endless_terrain.h"
#include "engine_consts.h"
#include "grass.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>

using RailwayModels::BOGIE;
using RailwayModels::COACH;
using RailwayModels::LOCOMOTIVE;

namespace {
    glm::vec2 flat(glm::vec3 p){ return {p.x, p.z}; }
    glm::mat4 matrixOf(const Railway::Train::Car& car){
        const glm::vec3 right = glm::normalize(glm::cross(car.forwards, Y_AXIS));
        return glm::mat4(glm::vec4(right, 0.0f), glm::vec4(glm::cross(right, car.forwards), 0.0f), glm::vec4(-car.forwards, 0.0f), glm::vec4(car.position, 1.0f));
    }
    float awayFrom(const Stretch& s, glm::vec2 p){ return glm::length(glm::max(glm::max(s.lo - p, p - s.hi), 0.0f)); }
}

Railway::Railway(float waterHeight, unsigned int seed) :waterHeight(waterHeight), generator(seed) {}

std::unique_ptr<Railway::Entry> Railway::build(glm::ivec2 cell, float water){
    auto entry = std::make_unique<Entry>();
    entry->stretch = Stretch::get(cell, water);
    entry->origin = glm::floor(entry->stretch->points.front().position);
    RailwayModels::buildTrack(*entry->stretch, entry->origin, entry->mesh, entry->piers, entry->cuts);
    entry->platforms = RailwayModels::platformsOf(*entry->stretch);
    // the entrances stand 3 m outside of the tunnels. Those that go on in the next stretch are deep there
    const std::vector<Stretch::Point>& points = entry->stretch->points;
    const int count = (int)points.size();
    const float step = entry->stretch->length / (count - 1);
    entry->depth.assign(count, 0.0f);
    for (int i = 0; i < count;){
        int j = i;
        while (j < count && (points[j].kind == Stretch::TUNNEL) == (points[i].kind == Stretch::TUNNEL)) ++j;
        if (points[i].kind == Stretch::TUNNEL)
            for (int k = std::max(i - 1, 0); k < std::min(j + 1, count); ++k)
                entry->depth[k] = std::min(i == 0 ? 1e3f : (k - i) * step + 3.0f, j == count ? 1e3f : (j - 1 - k) * step + 3.0f);
        i = j;
    }
    for (const ShapeMesh::Vertex& v : entry->mesh.getVertices()){
        entry->lo = glm::min(entry->lo, v.position + entry->origin);
        entry->hi = glm::max(entry->hi, v.position + entry->origin);
    }
    std::fill(entry->lit, entry->lit + LIGHTS, 1.0f);
    return entry;
}

const Railway::Entry* Railway::find(glm::ivec2 cell) const{
    const auto it = entries.find({cell.x, cell.y});
    return it == entries.end() ? nullptr : it->second.get();
}

void Railway::update(float dt, glm::vec3 position, const glm::vec3* player){
    camera = position;
    const glm::vec2 here = flat(camera);
    if (pending.valid() && pending.wait_for(std::chrono::seconds(0)) == std::future_status::ready) entries[pendingCell] = pending.get();
    for (auto it = entries.begin(); it != entries.end();)
        it = awayFrom(*it->second->stretch, here) > 1.7f * VIEW_DISTANCE ? entries.erase(it) : std::next(it);

    if (!pending.valid()){ // the nearest missing one
        const int reach = (int)std::ceil(VIEW_DISTANCE / Village::CELL) + 1;
        const glm::ivec2 home(glm::floor(here / Village::CELL));
        float closest = VIEW_DISTANCE + 150.0f;
        bool found = false;
        for (int j = home.y - reach; j <= home.y + reach; ++j){
            if (!Stretch::isLine(j)) continue;
            for (int i = home.x - reach - 1; i <= home.x + reach; ++i){
                const glm::vec2 middle = (glm::vec2(i, j) + glm::vec2(1.0f, 0.5f)) * Village::CELL; // between two stops
                const float d = glm::distance(middle, here);
                if (d < closest && !entries.count({i, j})){ closest = d; pendingCell = {i, j}; found = true; }
            }
        }
        if (found) pending = std::async(std::launch::async, build, glm::ivec2(pendingCell.first, pendingCell.second), waterHeight);
    }
    if (!enabled) return;

    // --- the trains
    dt = glm::clamp(dt, 0.0f, 0.25f);
    smoke.update(dt);
    if (sounds.size() > 32) sounds.clear(); // nobody listens
    for (Train& t : trains){
        const float speed = t.speed, rolled = t.rolled;
        drive(t, dt, player);
        t.rolled += 0.5f * (speed + t.speed) * dt;
        const float pull = t.speed > speed + 1e-4f ? 1.0f : t.speed < speed - 1e-4f || t.speed < 0.2f ? 0.0f : 0.45f;
        t.pull += (pull - t.pull) * (1.0f - std::exp(-2.0f * dt));
        puff(t, dt, rolled);
    }
    trains.erase(std::remove_if(trains.begin(), trains.end(), [&](Train& t){
        const bool there = placeCars(t);
        const Entry* e = find(t.cell);
        const glm::vec3 p = e ? e->stretch->at(t.distance).position : glm::vec3(1e9f);
        if (there && glm::distance(flat(p), here) < VIEW_DISTANCE + 60.0f) return false;
        pauses[t.cell.y] = std::uniform_real_distribution<float>(18.0f, 45.0f)(generator);
        return true;
    }), trains.end());

    const int row = (int)std::floor(here.y / Village::CELL);
    for (int j = row - Stretch::ROWS + 1; j < row + Stretch::ROWS; ++j){
        if (!Stretch::isLine(j) || std::any_of(trains.begin(), trains.end(), [j](const Train& t){ return t.cell.y == j; })) continue;
        auto pause = pauses.find(j);
        if (pause != pauses.end() && (pause->second -= dt) > 0.0f) continue;
        launch(j, camera);
    }
}

// The first one is already on its way, the others come from the distance
void Railway::launch(int row, glm::vec3 camera){
    const glm::vec2 here = flat(camera);
    const float wanted = pauses.count(row) ? VIEW_DISTANCE - 60.0f : 260.0f;
    float best = 200.0f;
    Train result{};
    for (const auto& [cell, entry] : entries){
        if (cell.second != row) continue;
        for (float d = 0.0f; d < entry->stretch->length; d += 20.0f){
            const Stretch::Point p = entry->stretch->at(d);
            const glm::vec2 way = here - flat(p.position);
            const float off = std::fabs(glm::length(way) - wanted) + (p.kind == Stretch::TUNNEL ? 0.0f : 40.0f);
            if (off >= best) continue;
            Train t{};
            t.cell = {cell.first, cell.second};
            t.distance = d;
            t.forwards = way.x > 0.0f ? 1.0f : -1.0f;
            t.speed = 0.7f * SPEED;
            if (placeCars(t)){ best = off; result = t; }
        }
    }
    if (best >= 200.0f) return;
    trains.push_back(result);
    pauses[row] = 0.0f;
}

bool Railway::follow(glm::ivec2 cell, float distance, float forwards, float behind, glm::vec3& position) const{
    float d = distance - forwards * behind;
    for (int i = 0; i < 4; ++i){
        const Entry* e = find(cell);
        if (!e) return false;
        if (d < 0.0f){
            const Entry* before = find({--cell.x, cell.y});
            if (!before) return false;
            d += before->stretch->length;
        }
        else if (d > e->stretch->length){ d -= e->stretch->length; ++cell.x; }
        else { position = e->stretch->at(d).position; return true; }
    }
    return false;
}

bool Railway::placeCars(Train& t) const{
    float behind = 0.0f;
    bool any = false;
    for (int i = 0; i < CARS; ++i){
        const float length = i == 0 ? LOCOMOTIVE : COACH;
        glm::vec3 a, b;
        t.cars[i].visible = follow(t.cell, t.distance, t.forwards, behind + 0.5f * length - BOGIE, a) && follow(t.cell, t.distance, t.forwards, behind + 0.5f * length + BOGIE, b);
        if (t.cars[i].visible) t.cars[i] = {0.5f * (a + b), glm::normalize(a - b), true};
        any = any || t.cars[i].visible;
        behind += length;
    }
    return any && t.cars[0].visible;
}

void Railway::drive(Train& t, float dt, const glm::vec3* player){
    const Entry* e = find(t.cell);
    if (!e) return;
    t.horn = std::max(t.horn - dt, 0.0f);
    if (t.waiting > 0.0f){ t.waiting -= dt; return; }

    float fastest = SPEED;
    auto stopIn = [&](float d){ fastest = std::min(fastest, d > 0.0f ? std::sqrt(2.0f * BRAKES * d) : 0.0f); };
    // --- The next two stops. The middle of the train comes to the middle of the platform
    const float left = t.forwards > 0.0f ? e->stretch->length - t.distance : t.distance; // to the end of the stretch
    for (int k = -1; k <= 1; ++k){
        const Entry* other = k <= 0 ? e : find(t.cell + glm::ivec2((int)t.forwards, 0));
        if (!other) continue;
        // -1: the one it has just passed with its front
        const bool atEnd = (k == -1) != (t.forwards > 0.0f);
        const Stop& stop = atEnd ? other->stretch->to : other->stretch->from;
        const glm::ivec2 where = t.cell + glm::ivec2((k == 1 ? (int)t.forwards : 0) + (atEnd ? 1 : 0), 0);
        const float way = (k == -1 ? left - e->stretch->length : k == 0 ? left : left + other->stretch->length) + 0.5f * LENGTH;
        if (!stop.station || where == t.served || way < -3.0f) continue;
        if (way < 0.04f && t.speed < 1.0f){
            t.served = where;
            t.waiting = WAITS;
            t.speed = 0.0f;
            sounds.push_back({Sound::STEAM, t.cars[0].position, 1.0f, 0.0f});
            return;
        }
        stopIn(way - 0.1f);
        fastest = std::max(fastest, 0.15f);
        break;
    }
    // --- somebody stands on the rails, and not on a platform
    float room = player ? roomBefore(t, *player) : 1e9f;
    for (const glm::vec3& animal : animals) room = std::min(room, roomBefore(t, animal));
    if (room < 1e8f){
        stopIn(room - 9.0f);
        if (t.horn <= 0.0f && room < 90.0f && t.speed > 1.0f){ sounds.push_back({Sound::WHISTLE, t.cars[0].position, 1.0f, 0.0f}); t.horn = 9.0f; }
    }
    // slower through narrow curves
    const Stretch::Point a = e->stretch->at(t.distance - 6.0f), b = e->stretch->at(t.distance + 6.0f);
    const float curve = std::acos(glm::clamp(glm::dot(a.along, b.along), -1.0f, 1.0f)) / 12.0f;
    fastest = std::min(fastest, std::max(std::sqrt(4.5f / std::max(curve, 1e-4f)), 8.0f));

    t.speed = t.speed < fastest ? std::min(t.speed + PULL * dt, fastest) : std::max(t.speed - 2.2f * BRAKES * dt, fastest);
    t.distance += t.forwards * t.speed * dt;
    if (t.distance > e->stretch->length && find(t.cell + glm::ivec2(1, 0))){ t.distance -= e->stretch->length; ++t.cell.x; }
    else if (t.distance < 0.0f){
        if (const Entry* before = find(t.cell - glm::ivec2(1, 0))){ t.distance += before->stretch->length; --t.cell.x; }
    }
}

float Railway::roomBefore(const Train& t, glm::vec3 p) const{
    if (!t.cars[0].visible) return 1e9f;
    const glm::vec3 way = p - t.cars[0].position;
    const float ahead = glm::dot(way, t.cars[0].forwards) - 0.5f * LOCOMOTIVE;
    if (ahead < -2.0f || ahead > 130.0f || std::fabs(way.y) > 5.0f) return 1e9f;
    if (platformAt(flat(p)) > p.y - 0.4f && nearestTo(flat(p), 4.0f).aside > 1.8f) return 1e9f;
    glm::vec3 q;
    for (float d = 0.0f; d < 130.0f; d += 3.0f){
        if (!follow(t.cell, t.distance, t.forwards, -d, q)) break;
        if (glm::distance(flat(q), flat(p)) <= 3.0f && std::fabs(q.y - p.y) <= 3.0f) return d;
    }
    return 1e9f;
}

// ------------------------------------------------------------------------- for the others

Railway::Place Railway::nearestTo(glm::vec2 p, float reach) const{
    Place place;
    place.aside = reach;
    if (!enabled) return place;
    for (const auto& [cell, entry] : entries){
        const Stretch& s = *entry->stretch;
        if (awayFrom(s, p) > place.aside) continue;
        for (size_t i = 0; i + 1 < s.points.size(); ++i){
            const glm::vec2 a = flat(s.points[i].position), b = flat(s.points[i + 1].position), ab = b - a;
            const float t = glm::clamp(glm::dot(p - a, ab) / glm::dot(ab, ab), 0.0f, 1.0f), d = glm::distance(p, a + ab * t);
            if (d < place.aside) place = {entry.get(), (int)i + (t > 0.5f), d};
        }
    }
    return place;
}

float Railway::platformAt(glm::vec2 p) const{
    float height = -1000.0f;
    if (enabled) for (const auto& [cell, entry] : entries){
        if (awayFrom(*entry->stretch, p) > 6.0f) continue;
        for (const RailwayModels::Platform& platform : entry->platforms) height = std::max(height, platform.middle.y + platform.heightAt(p));
    }
    return height;
}

void Railway::findPlatforms(glm::vec2 p, float within, std::vector<RailwayModels::Platform>& platforms) const{
    if (enabled) for (const auto& [cell, entry] : entries)
        for (const RailwayModels::Platform& platform : entry->platforms)
            if (glm::distance(flat(platform.middle), p) < within) platforms.push_back(platform);
}

float Railway::heightAt(glm::vec2 p, float ground, float feet) const{
    const Place place = nearestTo(p, 16.0f);
    if (!place.entry) return ground;
    ground = std::max(ground, platformAt(p));
    const Stretch::Point& q = place.entry->stretch->points[place.index];
    const float y = q.position.y, x = place.aside, rails = y - 0.17f;
    if (q.kind == Stretch::TUNNEL){
        if (feet < y + 3.0f && x < 3.0f) return rails;
        return std::max(ground, y + (x < 3.6f ? 6.3f - x * x / 12.96f : 5.3f - 0.85f * (x - 3.6f))); // the earth on it, see railway_models.cpp
    }
    if (q.kind == Stretch::GROUND) // a bank where the track is low, a wall where it is high
        return std::max(ground, rails - std::max(x - 1.6f, 0.0f) * (y - ground < 2.9f ? 0.56f : 1.8f));
    return feet > y - 1.5f && x < 5.0f ? std::max(ground, rails) : ground;
}

bool Railway::isOnTrack(glm::vec3 feet) const{
    if (std::fabs(platformAt(flat(feet)) - feet.y) < 0.4f) return true;
    const Place place = nearestTo(flat(feet), 2.3f);
    return place.entry && std::fabs(place.entry->stretch->points[place.index].position.y - feet.y) < 0.8f;
}

float Railway::inTunnel(glm::vec3 p) const{
    const Place place = nearestTo(flat(p), 3.0f);
    if (!place.entry) return 0.0f;
    const float above = p.y - place.entry->stretch->points[place.index].position.y;
    return above > -1.0f && above < 5.4f ? place.entry->depth[place.index] : 0.0f;
}

void Railway::confine(glm::vec3 player, glm::vec3& camera) const{
    if (!nearestTo(flat(player), 12.0f).entry) return;
    const int steps = std::max((int)(glm::distance(player, camera) / 0.25f), 1);
    float good = 0.0f;
    for (int i = 1; i <= steps; ++i){
        const glm::vec3 p = glm::mix(player, camera, (float)i / steps);
        const Place place = nearestTo(flat(p), 4.0f);
        if (place.entry && place.entry->depth[place.index] > 0.0f){
            const float above = p.y - place.entry->stretch->points[place.index].position.y, x = place.aside / 2.05f;
            const float roof = 2.9f + 1.9f * std::sqrt(std::max(1.0f - x * x, 0.0f));
            if (above > -0.5f && above < 6.0f && (x > 1.0f || above > roof || above < 0.3f)) break;
        }
        good = (float)i / steps;
    }
    camera = glm::mix(player, camera, good);
}

void Railway::light(Shader& shader, glm::vec3 p) const{
    const float depth = inTunnel(p);
    shader.setFloat("underground", glm::smoothstep(0.0f, 9.0f, depth));
    if (depth <= 0.0f) return;
    const Place place = nearestTo(flat(p), 3.0f);
    const Stretch& s = *place.entry->stretch;
    const float d = s.length * place.index / (s.points.size() - 1);
    for (int i = 0; i < 3; ++i) shader.setVec3("tunnelLamps[" + std::to_string(i) + "]", s.at((std::floor(d / 9.0f) + i - 0.5f) * 9.0f).position + Y_AXIS * 4.9f);
}

std::vector<RailwayModels::Cut> Railway::cut(glm::vec2 lo, glm::vec2 hi) const{
    std::vector<RailwayModels::Cut> cuts;
    if (!enabled) return cuts;
    auto away = [&](const RailwayModels::Cut& c){ return glm::distance(c.a, camera); };
    for (const auto& [cell, entry] : entries){
        if (!entry->mesh.isReady() || awayFrom(*entry->stretch, flat(camera)) > OPEN_DISTANCE + 90.0f) continue;
        for (const RailwayModels::Cut& c : entry->cuts){
            const glm::vec2 a = glm::min(flat(c.a), flat(c.b)) - 3.0f, b = glm::max(flat(c.a), flat(c.b)) + 3.0f;
            if (b.x > lo.x && a.x < hi.x && b.y > lo.y && a.y < hi.y && away(c) < OPEN_DISTANCE + 90.0f) cuts.push_back(c);
        }
    }
    if ((int)cuts.size() > CUTS){
        std::sort(cuts.begin(), cuts.end(), [&](const auto& a, const auto& b){ return away(a) < away(b); });
        cuts.resize(CUTS);
    }
    return cuts;
}

void Railway::findRailings(glm::vec3 feet, std::vector<Boat::Obstacle>& obstacles) const{
    if (!enabled) return;
    for (const auto& [cell, entry] : entries){
        const Stretch& s = *entry->stretch;
        if (awayFrom(s, flat(feet)) > 16.0f) continue;
        for (const RailwayModels::Platform& p : entry->platforms){
            if (glm::distance(p.middle, feet) > 40.0f || std::fabs(p.middle.y - feet.y) > 2.5f) continue;
            for (const auto& thing : p.things()) obstacles.push_back({thing.a, thing.b, thing.radius});
        }
        for (size_t i = 0; i + 1 < s.points.size(); ++i){
            const Stretch::Point &a = s.points[i], &b = s.points[i + 1];
            if (std::fabs(a.position.y - feet.y) > 1.8f || glm::distance(a.position, feet) > 14.0f) continue;
            const glm::vec2 right(-a.along.y, a.along.x), rightB(-b.along.y, b.along.x);
            const bool deck = a.kind == Stretch::VIADUCT || a.kind == Stretch::BRIDGE, tunnel = entry->depth[i] > 0.0f && entry->depth[i + 1] > 0.0f;
            if (!deck && !tunnel) continue;
            for (float x : {-2.4f, 2.4f}) obstacles.push_back({flat(a.position) + right * x, flat(b.position) + rightB * x, 0.15f});
        }
    }
}

void Railway::findObstacles(glm::vec2 p, float within, std::vector<Boat::Obstacle>& obstacles) const{
    if (!enabled) return;
    for (const auto& [cell, entry] : entries){
        if (awayFrom(*entry->stretch, p) > within + 5.0f) continue;
        for (const RailwayModels::Pier& pier : entry->piers)
            if (glm::distance(pier.position, p) < within + pier.radius) obstacles.push_back({pier.position, pier.position, pier.radius});
    }
}

void Railway::findObstacles(glm::vec3 feet, float within, std::vector<Boat::Obstacle>& obstacles) const{
    if (!enabled) return;
    const glm::vec2 p = flat(feet);
    // the pillars are below the bridge
    const Place place = nearestTo(p, 6.0f);
    if (!place.entry || feet.y < place.entry->stretch->points[place.index].position.y - 1.5f) findObstacles(p, within, obstacles);
    for (const Train& t : trains) for (const Train::Car& car : t.cars){
        if (!car.visible || glm::distance(flat(car.position), p) > within + 8.0f || std::fabs(car.position.y - feet.y) > 3.5f) continue;
        const glm::vec2 half = flat(car.forwards) * 5.6f;
        obstacles.push_back({flat(car.position) - half, flat(car.position) + half, 1.4f});
    }
}

bool Railway::isPier(glm::vec2 p, float room) const{
    if (!enabled) return false;
    for (const auto& [cell, entry] : entries){
        if (awayFrom(*entry->stretch, p) > room + 5.0f) continue;
        for (const RailwayModels::Pier& pier : entry->piers) if (glm::distance(pier.position, p) < pier.radius + room) return true;
    }
    return false;
}

glm::vec4 Railway::trackIn(glm::vec2 middle) const{
    glm::vec4 result(0.0f);
    if (!enabled) return result;
    float closest = Grass::PATCH * 0.71f + 4.6f;
    const float reach = closest;
    bool tunnel = false; // also when only a corner is at the entrance
    for (const auto& [cell, entry] : entries){
        if (awayFrom(*entry->stretch, middle) > closest) continue;
        for (size_t i = 0; i < entry->stretch->points.size(); ++i){
            const Stretch::Point& p = entry->stretch->points[i];
            const float d = glm::distance(flat(p.position), middle);
            if (d < reach && entry->depth[i] > 0.0f) tunnel = true;
            if (d >= closest || !Stretch::isOpen(p) || p.position.y - p.ground > 4.0f) continue;
            closest = d;
            result = glm::vec4(flat(p.position), p.along);
        }
    }
    return tunnel ? glm::vec4(result.x, result.y, 2.0f * result.z, 2.0f * result.w) : result;
}

Railway::Noise Railway::listen(glm::vec3 ear) const{
    Noise noise;
    if (!enabled) return noise;
    for (const Train& t : trains){
        float closest = 1e9f;
        for (const Train::Car& car : t.cars){
            if (!car.visible) continue;
            const Entry* e = find(t.cell);
            closest = std::min(closest, glm::distance(car.position, ear) + (e && e->stretch->at(t.distance).kind == Stretch::TUNNEL ? 60.0f : 0.0f));
        }
        const float volume = glm::smoothstep(330.0f, 25.0f, closest) / (1.0f + closest / 60.0f);
        if (volume > noise.volume) noise = {volume, t.speed / SPEED};
    }
    return noise;
}

bool Railway::hear(Sound& sound){
    if (sounds.empty()) return false;
    sound = sounds.back();
    sounds.pop_back();
    return true;
}

// The steam leaves both cylinders in turns: with every half turn of the wheels it pushes smoke out of the funnel.
// before: how far it had rolled in the last frame
void Railway::puff(Train& t, float dt, float before){
    const Train::Car& car = t.cars[0];
    if (!car.visible || glm::distance(car.position, camera) > 620.0f) return;
    const glm::mat4 model = matrixOf(car);
    const glm::vec3 funnel(model * glm::vec4(RailwayModels::FUNNEL, 1.0f)), along = car.forwards * t.speed;
    const bool tunnel = inTunnel(funnel) > 0.0f; // there it has no room
    auto smoked = [&](float amount, float ago){
        Smoke::Puff p{};
        p.position = funnel - along * ago + glm::vec3(random(-0.08f, 0.08f), 0.0f, random(-0.08f, 0.08f));
        p.velocity = along * 0.75f + glm::vec3(random(-0.5f, 0.5f), tunnel ? 0.4f : random(3.6f, 5.2f) * (0.45f + 0.55f * amount), random(-0.5f, 0.5f));
        p.size = tunnel ? 0.22f : random(0.30f, 0.42f);
        p.growth = tunnel ? 0.5f : random(0.62f, 0.95f) * (0.7f + 0.5f * amount);
        p.life = tunnel ? 0.5f : random(3.2f, 5.0f) * (0.55f + 0.6f * amount);
        p.dense = glm::mix(0.28f, 0.72f, amount);
        p.dark = random(0.25f, 0.5f) * (0.35f + 0.9f * amount);
        p.seed = random(0.0f, 1.0f);
        p.sunlit = t.sunlit;
        p.rises = !tunnel;
        smoke.add(p);
    };
    const float HALF_TURN = glm::pi<float>() * RailwayModels::DRIVER;
    for (float k = std::floor(before / HALF_TURN) + 1.0f; k * HALF_TURN <= t.rolled; ++k){
        const float ago = (t.rolled - k * HALF_TURN) / std::max(t.speed, 0.1f), amount = 0.25f + 0.75f * t.pull;
        // a strong push that gets weaker until the next one
        const float until = HALF_TURN / std::max(t.speed, 1.5f);
        for (int i = 0; i < 4; ++i) smoked(amount * (1.0f - 0.12f * i), ago + until * 0.22f * i);
        const float accent = (long long)k % 4 == 0 ? 1.0f : (long long)k % 2 == 0 ? 0.85f : 0.72f;
        sounds.push_back({Sound::CHUFF, car.position, accent * (0.35f + 0.65f * t.pull), ago});
        if (t.speed > 4.5f || t.pull < 0.3f || tunnel) continue;
        // when it starts, white steam comes out of the cylinders
        for (float side : {-1.0f, 1.0f}) for (int i = 0; i < 2; ++i){
            Smoke::Puff p{};
            p.position = glm::vec3(model * glm::vec4(side * 1.25f, 0.55f, -5.1f + 0.4f * i, 1.0f));
            p.velocity = glm::mat3(model) * glm::vec3(side * random(2.0f, 3.6f), random(-0.1f, 0.5f), random(-1.2f, 0.2f)) + along;
            p.size = 0.16f;
            p.growth = random(0.7f, 1.1f);
            p.life = random(1.0f, 1.9f);
            p.dense = 0.42f;
            p.seed = random(0.0f, 1.0f);
            p.sunlit = t.sunlit;
            smoke.add(p);
        }
    }
    // the fire goes on when it stands
    if ((t.idle -= dt) < 0.0f && t.speed < 1.5f){
        t.idle = random(0.22f, 0.40f);
        smoked(0.12f, 0.0f);
    }
}

// ------------------------------------------------------------------------- drawing

bool Railway::isVisible(const Entry& entry, const glm::mat4& viewProj){ return boxInFrustum(viewProj, entry.lo, entry.hi); }
bool Railway::isVisible(const Train::Car& car, const glm::mat4& viewProj){
    return car.visible && boxInFrustum(viewProj, car.position - glm::vec3(8.0f, 2.0f, 8.0f), car.position + glm::vec3(8.0f, 6.0f, 8.0f));
}

bool Railway::changed(glm::vec3 camera){
    bool close = false;
    for (const Train& t : trains) for (const Train::Car& car : t.cars) close = close || (car.visible && t.speed > 0.05f && glm::distance(car.position, camera) < 170.0f);
    skipped = !skipped; // every second time is enough for something that moves
    const bool result = isNew || (enabled && close && !skipped) || (trainWasClose && !close);
    isNew = false;
    trainWasClose = close;
    return result;
}

void Railway::drawShadows(Shader& shader, const glm::mat4& viewProj){
    if (!enabled) return;
    shader.setFloat("openUntil", 1e9f); // without the black walls
    shader.setMatrix("part", glm::mat4(1.0f));
    for (const auto& [cell, entry] : entries){
        if (!entry->mesh.isReady() || !isVisible(*entry, viewProj)) continue;
        shader.setMatrix("model", glm::translate(glm::mat4(1.0f), entry->origin));
        entry->mesh.draw();
    }
    for (const Train& t : trains) for (int i = 0; i < CARS; ++i)
        if (coach.isReady() && isVisible(t.cars[i], viewProj)) drawCar(shader, t, i);
}

// the model matrix, and everything that moves in the locomotive
void Railway::drawCar(Shader& shader, const Train& t, int index) const{
    using namespace RailwayModels;
    const Train::Car& car = t.cars[index];
    shader.setMatrix("model", matrixOf(car));
    if (index > 0){ coach.draw(); return; }
    locomotive.draw();

    const glm::vec3 X(1.0f, 0.0f, 0.0f);
    auto put = [&](const ShapeMesh& mesh, glm::vec3 p, float turn){
        shader.setMatrix("part", glm::rotate(glm::translate(glm::mat4(1.0f), p), turn, X));
        mesh.draw();
    };
    const float turn = -std::fmod(t.rolled / DRIVER, glm::two_pi<float>()), smallTurn = -std::fmod(t.rolled / SMALL_WHEEL, glm::two_pi<float>());
    for (float z : DRIVER_WHEELS) put(driver, {0.0f, DRIVER, z}, turn);
    put(smallWheel, {0.0f, SMALL_WHEEL, FRONT_WHEEL}, smallTurn);
    for (float z : TENDER_WHEELS) put(smallWheel, {0.0f, SMALL_WHEEL, z}, smallTurn);
    if (glm::distance(car.position, camera) < 250.0f) for (float side : {-1.0f, 1.0f}){
        const float a = turn + (side > 0.0f ? 0.0f : glm::half_pi<float>()); // see spokedWheels
        const float up = CRANK * std::cos(a), back = CRANK * std::sin(a);
        put(sideRod, {side * 0.93f, DRIVER + up, back}, 0.0f);
        const float lean = std::asin(-up / MAIN_ROD), pin = DRIVER_WHEELS[1] + back;
        put(mainRod, {side * 1.05f, DRIVER + up, pin}, lean);
        put(piston, {side * 1.06f, DRIVER, pin - MAIN_ROD * std::cos(lean)}, 0.0f);
    }
    shader.setMatrix("part", glm::mat4(1.0f));
}

void Railway::draw(Shader& shader, const glm::mat4& viewProj, bool reflected, const std::function<float(glm::vec3)>& sunlit){
    if (!enabled) return;
    if (!coach.isReady()){
        RailwayModels::buildLocomotive(locomotive);
        RailwayModels::buildCoach(coach);
        RailwayModels::buildWheels(driver, smallWheel);
        RailwayModels::buildRods(sideRod, mainRod, piston);
        for (ShapeMesh* mesh : {&locomotive, &coach, &driver, &smallWheel, &sideRod, &mainRod, &piston}) mesh->upload();
    }
    // the light changes slowly, a few places in every frame are enough
    if (!reflected && !entries.empty()){
        auto it = std::next(entries.begin(), ++turn % entries.size());
        Entry& e = *it->second;
        for (int k = 0; k < 4; ++k){
            const int i = e.measured++ % LIGHTS;
            e.lit[i] = sunlit(e.stretch->at(e.stretch->length * i / (LIGHTS - 1)).position + Y_AXIS * 2.0f);
        }
    }
    const float furthest = reflected ? REFLECTION_DISTANCE : VIEW_DISTANCE + 60.0f;
    shader.setMatrix("part", glm::mat4(1.0f));
    shader.setBool("isTrain", false);
    shader.setFloat("underground", 0.0f);
    shader.setFloat("openUntil", reflected ? 0.0f : OPEN_DISTANCE);
    bool uploaded = false;
    for (auto& [cell, entry] : entries){
        if (awayFrom(*entry->stretch, flat(camera)) > furthest) continue;
        if (!entry->mesh.isReady()){
            if (uploaded || reflected) continue; // one per frame
            for (int i = 0; i < LIGHTS; ++i) entry->lit[i] = sunlit(entry->stretch->at(entry->stretch->length * i / (LIGHTS - 1)).position + Y_AXIS * 2.0f);
            entry->mesh.upload();
            uploaded = isNew = true;
        }
        if (!isVisible(*entry, viewProj)) continue;
        shader.setMatrix("model", glm::translate(glm::mat4(1.0f), entry->origin));
        for (int i = 0; i < LIGHTS / 4; ++i) shader.setVec4("lit[" + std::to_string(i) + "]", glm::vec4(entry->lit[4*i], entry->lit[4*i + 1], entry->lit[4*i + 2], entry->lit[4*i + 3]));
        entry->mesh.draw();
    }
    shader.setBool("isTrain", true);
    for (Train& t : trains){
        for (int i = 0; i < CARS; ++i){
            const Train::Car& car = t.cars[i];
            if (!isVisible(car, viewProj) || glm::distance(car.position, camera) > furthest) continue;
            const float lit = sunlit(car.position + Y_AXIS * 2.0f);
            if (i == 0) t.sunlit = lit;
            shader.setVec4("lit[0]", glm::vec4(lit));
            light(shader, car.position);
            shader.setVec2("lampSides", glm::vec2(i == 0 ? 1.0f : 0.0f, i == CARS - 1 ? 1.0f : 0.0f)); // in front and behind
            drawCar(shader, t, i);
        }
    }
}
