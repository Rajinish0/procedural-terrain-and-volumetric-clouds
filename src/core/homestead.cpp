#include "homestead.h"
#include "engine_consts.h"
#include "homestead_models.h"
#include "villages.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

namespace {
    float toLine(glm::vec2 p, glm::vec2 a, glm::vec2 b){
        const glm::vec2 d = b - a;
        return glm::distance(p, a + d * glm::clamp(glm::dot(p - a, d) / std::max(glm::dot(d, d), 1e-6f), 0.0f, 1.0f));
    }
}

const std::vector<glm::vec2>& Homestead::fence(){
    static const std::vector<glm::vec2> corners = {{193.2f, -528.3f}, {204, -530}, {219, -535}, {225, -549}, {221, -563}, {210, -568}, {196, -570},
                                                   {183, -569}, {170, -566}, {166, -556}, {168, -545}, {177, -530}, {188.8f, -528.0f}};
    return corners;
}

float Homestead::toFence(glm::vec2 p){
    const std::vector<glm::vec2>& c = fence();
    float closest = 1e9f;
    for (size_t i = 0; i + 1 < c.size(); ++i) closest = std::min(closest, toLine(p, c[i], c[i + 1]));
    return closest;
}

bool Homestead::isInside(glm::vec2 p, float margin){
    if (glm::distance(p, MEADOW) > 40.0f) return false;
    const std::vector<glm::vec2>& c = fence();
    bool inside = false;
    for (size_t i = 0, j = c.size() - 1; i < c.size(); j = i++)
        if ((c[i].y > p.y) != (c[j].y > p.y) && p.x < c[i].x + (c[j].x - c[i].x) * (p.y - c[i].y) / (c[j].y - c[i].y)) inside = !inside;
    return inside && (margin <= 0.0f || (toFence(p) > margin && toLine(p, c.front(), c.back()) > margin));
}

bool Homestead::isFree(glm::vec2 p, float room){
    if (glm::distance(p, WRECK) < WRECK_SIZE + room || glm::distance(p, CABIN) < 5.5f + room) return false;
    if (glm::distance(p, MEADOW) > 45.0f + room) return true;
    return !isInside(p) && toFence(p) > 1.2f + room && toLine(p, OUTSIDE, INSIDE) > 3.0f + room;
}

Homestead::Homestead(){
    auto place = [](Place& p, glm::vec2 at, float radius){
        p.origin = {at.x, Village::height(at), at.y};
        p.radius = radius;
    };
    place(wreck, WRECK, 26.0f);
    place(home, {194.0f, -544.0f}, 46.0f);
    HomesteadModels::buildWreck(wreck.mesh, wreck.origin, wreck.obstacles);
    HomesteadModels::buildPrints(prints, wreck.origin);
    HomesteadModels::buildHome(home.mesh, home.origin, home.obstacles, chimney);
    HomesteadModels::buildHorseshoe(shoe);
}

void Homestead::update(float dt, glm::vec3 camera){
    smoke.update(dt);
    if (!enabled || glm::distance(camera, chimney) > 520.0f || (nextPuff -= dt) > 0.0f) return;
    auto random = [&](float from, float to){ return std::uniform_real_distribution<float>(from, to)(generator); };
    nextPuff = random(0.16f, 0.30f);
    Smoke::Puff p{};
    p.position = chimney + glm::vec3(random(-0.08f, 0.08f), 0.0f, random(-0.08f, 0.08f));
    p.velocity = {random(-0.15f, 0.15f), random(0.9f, 1.3f), random(-0.15f, 0.15f)};
    p.size = random(0.16f, 0.24f);
    p.growth = random(0.30f, 0.42f);
    p.life = random(6.0f, 9.0f);
    p.dense = 0.34f;
    p.dark = 0.12f;
    p.seed = random(0.0f, 1.0f);
    p.sunlit = smokeLit;
    p.rises = true;
    smoke.add(p);
}

// ------------------------------------------------------------------------- what is in the way

void Homestead::findObstacles(glm::vec2 p, float within, std::vector<Boat::Obstacle>& obstacles) const{
    if (!enabled) return;
    for (const Place* place : {&wreck, &home}){
        if (glm::distance(p, {place->origin.x, place->origin.z}) > place->radius + within) continue;
        for (const Boat::Obstacle& o : place->obstacles) if (toLine(p, o.a, o.b) < within + o.radius) obstacles.push_back(o);
    }
}

void Homestead::findWalls(glm::vec2 p, std::vector<Boat::Obstacle>& walls) const{
    if (!enabled || glm::distance(p, CABIN) > 25.0f) return;
    const glm::vec2 front = glm::normalize(glm::vec2(0.80f, 0.60f)), side(front.y, -front.x);
    for (float s : {-0.9f, 0.9f}) walls.push_back({CABIN + front * s - side * 1.75f, CABIN + front * s + side * 1.75f, 1.45f});
}

// ------------------------------------------------------------------------- drawing

bool Homestead::isVisible(const Place& place, const glm::mat4& viewProj) const{
    const glm::vec4 q = viewProj * glm::vec4(place.origin + Y_AXIS * 3.0f, 1.0f);
    const float r = place.radius * 2.2f;
    return q.w > -r && std::fabs(q.x) < std::max(q.w, 0.0f) + r && std::fabs(q.y) < std::max(q.w, 0.0f) + r;
}

// next to each other on the beam of the gate, the first one in the middle
glm::mat4 Homestead::shoeAt(int i) const{
    const glm::vec2 a = fence().back(), b = fence().front(), across = glm::normalize(b - a), out = glm::normalize(OUTSIDE - INSIDE), m = 0.5f * (a + b);
    const float beam = std::max(Village::height(a), Village::height(b)) + 3.35f, aside = 0.42f * (float)((i + 1) / 2) * (i % 2 ? -1.0f : 1.0f);
    const glm::vec2 p = m + across * aside + out * 0.085f;
    const glm::mat4 t = glm::translate(glm::mat4(1.0f), {p.x, beam + 0.10f, p.y});
    return glm::rotate(t, std::atan2(out.x, out.y), Y_AXIS);
}

void Homestead::draw(Shader& shader, const glm::mat4& viewProj, glm::vec3 camera, bool reflected, const std::function<float(glm::vec3)>& sunlit){
    if (!enabled) return;
    if (!shoe.isReady()) for (ShapeMesh* m : {&wreck.mesh, &home.mesh, &prints, &shoe}) m->upload();
    for (Place* place : {&wreck, &home}){
        const float distance = glm::distance(camera, place->origin);
        if (distance > (reflected ? REFLECTION_DISTANCE : VIEW_DISTANCE) || !isVisible(*place, viewProj)) continue;
        const float lit = sunlit(place->origin + Y_AXIS * 3.0f);
        if (place == &home) smokeLit = lit;
        const glm::mat4 model = glm::translate(glm::mat4(1.0f), place->origin);
        shader.setFloat("sunlit", lit);
        shader.setMatrix("model", model);
        place->mesh.draw();
        if (place == &home && !reflected && distance < 90.0f) for (int i = 0; i < std::min(herds, SHOES); ++i){
            shader.setMatrix("model", shoeAt(i));
            shoe.draw();
        }
        if (place == &wreck && !reflected && distance < 160.0f){ // they only make the ground darker
            shader.setMatrix("model", model);
            glBlendFunc(GL_DST_COLOR, GL_ZERO);
            glDepthMask(GL_FALSE);
            glEnable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(-2.0f, -4.0f);
            prints.draw();
            glDisable(GL_POLYGON_OFFSET_FILL);
            glDepthMask(GL_TRUE);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }
    }
}

void Homestead::drawShadows(Shader& shader, const glm::mat4& viewProj){
    if (!enabled || !shoe.isReady()) return;
    for (const Place* place : {&wreck, &home}){
        const glm::vec4 q = viewProj * glm::vec4(place->origin, 1.0f);
        if (std::fabs(q.x) > 1.3f || std::fabs(q.y) > 1.3f) continue;
        shader.setMatrix("model", glm::translate(glm::mat4(1.0f), place->origin));
        place->mesh.draw();
    }
}
