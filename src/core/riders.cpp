#include "riders.h"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace {
    glm::vec2 flat(glm::vec3 p){ return {p.x, p.z}; }
}

Riders::Riders(const std::string& directory, float waterHeight, World w, unsigned int seed)
    :directory(directory), waterHeight(waterHeight), world(std::move(w)), generator(seed) {}

// On the other side of the player, so that they meet him
glm::vec2 Riders::goalFor(glm::vec2 from, glm::vec2 player){
    const glm::vec2 away = player - from;
    glm::vec2 goal = player;
    for (int i = 0; i < 12; ++i){
        const float a = std::atan2(away.y, away.x) + random(-0.5f, 0.5f) * (1.0f + 0.3f * i), r = random(90.0f, 190.0f);
        goal = player + r * glm::vec2(std::cos(a), std::sin(a));
        if (world.isRideable(goal)) break;
    }
    return goal;
}

bool Riders::plan(const People::Player& player, glm::vec2 view){
    const glm::vec2 here = flat(player.position);
    auto around = [&](float r){ const float a = random(0.0f, glm::two_pi<float>()); return here + r * glm::vec2(std::cos(a), std::sin(a)); };
    bool found = false;
    // the player can be on the water, then along the shore
    for (int i = 0; i < 24 && !found; ++i){ to = around(6.0f + 4.0f * i); found = world.isRideable(to); }
    if (!found) return false;
    for (int i = 0; i < 12; ++i){
        const float r = random(120.0f, 220.0f);
        from = around(r);
        if ((glm::dot((from - here) / r, view) > 0.35f && r < 190.0f) || !world.isRideable(from)) continue;
        bool room = true;
        for (const glm::vec2 d : {glm::vec2(4, 0), glm::vec2(-4, 0), glm::vec2(0, 4), glm::vec2(0, -4)}) room &= world.isRideable(from + d);
        if (!room) continue;
        way = std::make_unique<Route>([this](glm::vec2 q){ return world.isRideable(q) ? 10.0f : 0.0f; }, 1.0f);
        return true;
    }
    return false;
}

void Riders::launch(const People::Player& player){
    Rider rider;
    rider.horse = std::make_unique<Horse>(directory, waterHeight, world.ground);
    rider.route = std::move(way);
    rider.goal = to;
    rider.home = from;
    Horse& horse = *rider.horse;
    // black, dark brown, grey, golden with a light mane, or like the one of the gaucho
    const Horse::Colors coats[] = {{{0.040f, 0.036f, 0.034f, 1.0f}, {0.35f, 0.33f, 0.33f, 1.0f}}, {{0.085f, 0.050f, 0.030f, 1.0f}, {0.30f, 0.25f, 0.22f, 1.0f}},
                                   {{0.36f, 0.35f, 0.34f, 1.0f}, {4.5f, 6.0f, 7.5f, 1.0f}}, {{0.38f, 0.235f, 0.105f, 1.0f}, {6.5f, 8.0f, 8.5f, 1.0f}}, {}};
    const glm::vec4 ponchos[] = {{0.075f, 0.11f, 0.17f, 1.0f}, {0.10f, 0.13f, 0.075f, 1.0f}, {0.24f, 0.21f, 0.17f, 1.0f}, {0.20f, 0.13f, 0.045f, 1.0f}, {0.06f, 0.055f, 0.055f, 1.0f}};
    horse.colors = coats[(int)random(0.0f, 4.99f)];
    horse.colors.poncho = ponchos[(int)random(0.0f, 4.99f)];
    horse.ridden = true;
    rider.pace = random(0.0f, 1.0f) < 0.25f ? random(1.7f, 2.1f) : random(3.0f, 4.2f);
    rider.last = from;
    const std::vector<glm::vec2>& points = rider.route->getPoints();
    const glm::vec2 ahead = (points.size() > 1 ? points[1] : to) - from;
    horse.place(from, glm::degrees(std::atan2(ahead.x, -ahead.y)));
    riders.push_back(std::move(rider));
}

void Riders::update(float dt, const People::Player& player, glm::vec2 view, int wanted){
    if (!enabled) wanted = 0;
    if (dt <= 0.0f) return;
    dt = std::min(dt, 0.1f);
    const glm::vec2 here = flat(player.position);
    riders.erase(std::remove_if(riders.begin(), riders.end(), [&](const Rider& r){
        const float away = glm::distance(flat(r.horse->getPos()), here);
        return !enabled || away > GONE || (r.stuck > 25.0f && away > 100.0f) || ((int)riders.size() > wanted && away > 150.0f);
    }), riders.end());
    pause -= dt;
    if ((int)riders.size() >= std::min(wanted, MOST)) way.reset();
    else if (way){
        way->sail(from, to, 40);
        const float r = glm::distance(from, here);
        if (way->hasFailed() || r > 260.0f || r < 90.0f){ way.reset(); pause = 0.5f; }
        else if (!way->isSearching()){ launch(player); pause = random(12.0f, 40.0f); }
    }
    else if (pause <= 0.0f && !plan(player, view)) pause = 2.0f;
    for (Rider& r : riders) ride(r, dt, player);
}

void Riders::ride(Rider& r, float dt, const People::Player& player){
    Horse& horse = *r.horse;
    const glm::vec2 at = flat(horse.getPos()), here = flat(player.position), to = here - at;
    const float distance = glm::length(to), speed = glm::length(player.velocity);

    r.route->sail(at, r.goal, 40);
    if (r.route->hasFailed()){ // somewhere else
        r.goal = ++r.failures > 2 ? r.home + glm::vec2(random(-2.0f, 2.0f), random(-2.0f, 2.0f)) : goalFor(at, here);
    }
    else if (!r.route->isSearching()) r.failures = 0;
    if (glm::distance(at, r.goal) < 10.0f){
        if (glm::distance(at, r.home) < 13.0f && distance > 110.0f) r.stuck = 100.0f; // he is gone
        r.goal = goalFor(at, here);
        r.rests = random(0.0f, 1.0f) < 0.5f ? random(6.0f, 16.0f) : 0.0f;
    }

    // --- he greets, and slows down for that when the other one isn't fast either
    r.greeted -= dt;
    float pace = r.pace;
    const bool close = distance < 24.0f && std::fabs(player.position.y - horse.getPos().y) < 6.0f;
    if (close){
        const glm::vec3 nose = horse.getDirection();
        const float side = std::remainder(std::atan2(to.x, -to.y) - std::atan2(nose.x, -nose.z), glm::two_pi<float>());
        if (std::fabs(side) < 2.0f) horse.getPose().look(side);
        if (std::fabs(side) < 1.8f && ((player.greets && r.greeted < 40.0f) || (distance < 17.0f && r.greeted <= 0.0f))){
            horse.getPose().wave();
            r.greeted = random(45.0f, 80.0f);
        }
        if (speed < 5.0f && std::fabs(side) < 1.8f) pace = std::min(pace, 1.7f);
    }

    // --- along the route: to a point some meters ahead on it
    r.rests -= dt;
    const std::vector<glm::vec2>& points = r.route->getPoints();
    glm::vec2 next = at;
    bool found = false;
    if (points.size() > 1){
        size_t part = 1;
        float best = 1e9f, along = 0.0f;
        for (size_t i = 1; i < points.size(); ++i){
            const glm::vec2 line = points[i] - points[i - 1];
            const float t = glm::clamp(glm::dot(at - points[i - 1], line) / std::max(glm::dot(line, line), 0.001f), 0.0f, 1.0f);
            const float d = glm::distance(at, points[i - 1] + line * t);
            if (d <= best){ best = d; part = i; along = t * glm::length(line); }
        }
        float left = along + 5.0f + horse.getSpeed();
        for (; part < points.size(); ++part){
            const float length = glm::distance(points[part - 1], points[part]);
            if (left <= length || part + 1 == points.size()){ next = glm::mix(points[part - 1], points[part], glm::clamp(left / std::max(length, 0.01f), 0.0f, 1.0f)); break; }
            left -= length;
        }
        found = true;
    }

    horse.obstacles.clear();
    if (distance < 160.0f && world.obstacles) world.obstacles(horse.getPos(), 5.0f + 1.2f * std::fabs(horse.getSpeed()), horse.obstacles);
    // not into the player, and not into each other
    if (distance < 30.0f){
        horse.obstacles.push_back({here + player.ahead * player.half, here - player.ahead * player.half, 0.45f});
        const glm::vec2 nose = flat(horse.getDirection());
        const float ahead = glm::dot(to, nose), aside = glm::dot(to, glm::vec2(-nose.y, nose.x));
        if (ahead > 0.0f && ahead < 12.0f && std::fabs(aside) < 2.4f) next -= glm::vec2(-nose.y, nose.x) * (aside > 0.0f ? 1.0f : -1.0f) * 3.5f;
        if (ahead > 0.0f && ahead < 3.2f && std::fabs(aside) < 1.2f) pace = 0.0f;
    }
    for (const Rider& other : riders){
        if (&other == &r) continue;
        const glm::vec2 q = flat(other.horse->getPos()), nose = flat(other.horse->getDirection());
        if (glm::distance(q, at) < 12.0f) horse.obstacles.push_back({q + nose * 1.1f, q - nose * 0.9f, 0.45f});
    }
    horse.alert = r.rests <= 0.0f;
    if (r.rests > 0.0f || !found || pace <= 0.0f) horse.steer(horse.getSpeed() > 0.0f ? -0.5f : 0.0f, 0.0f);
    else horse.goTo(next, pace);
    horse.update(dt);
    HorsePose::Step step;
    while (horse.getPose().stepped(step));

    // --- hanging in the trees: another way, and if nobody sees it, away
    if (r.rests <= 0.0f && pace > 0.0f && found){
        if (glm::distance(at, r.last) > 2.5f){ r.last = at; r.stuck = 0.0f; }
        else {
            const float before = r.stuck;
            r.stuck += dt;
            if (std::floor(before / 6.0f) != std::floor(r.stuck / 6.0f)) r.goal = goalFor(at, here);
            if (r.stuck > 25.0f && distance < 100.0f) r.stuck = 12.0f;
        }
    }
    r.measure -= dt;
    if (r.measure <= 0.0f){
        r.measure = 0.6f;
        r.sunlit = world.sunlit ? world.sunlit(horse.getPos() + glm::vec3(0.0f, 1.5f, 0.0f)) : 1.0f;
    }
}

void Riders::findObstacles(glm::vec2 p, float within, std::vector<Boat::Obstacle>& obstacles) const{
    for (const Rider& r : riders){
        const glm::vec2 q = flat(r.horse->getPos()), nose = flat(r.horse->getDirection());
        if (glm::distance(q, p) < within + 1.5f) obstacles.push_back({q + nose * 1.1f, q - nose * 0.9f, 0.38f});
    }
}

bool Riders::isAnybody(glm::vec3 center, float radius) const{
    return std::any_of(riders.begin(), riders.end(), [&](const Rider& r){ return glm::distance(r.horse->getPos(), center) < radius; });
}

void Riders::draw(Shader& shader, const Horse& model, glm::vec3 camera, bool reflected, const std::function<void(const Rider&)>& light){
    for (Rider& r : riders){
        if (glm::distance(r.horse->getPos(), camera) > (reflected ? 80.0f : SEEN)) continue;
        r.horse->shareModel(model);
        light(r);
        r.horse->draw(shader);
    }
}

void Riders::drawShadows(Shader& shader, glm::vec3 center, float radius){
    for (Rider& r : riders) if (glm::distance(r.horse->getPos(), center) < radius) r.horse->draw(shader);
}
