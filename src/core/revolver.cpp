#include "revolver.h"
#include <algorithm>
#include <cmath>
#include <iostream>

void Revolver::update(float dt){
    since += dt;
    if (loading > 0.0f && (loading -= dt) <= 0.0f){
        loading = 0.0f;
        rounds = ROUNDS;
    }
}

bool Revolver::pull(bool ready){
    if (!ready || loading > 0.0f || since < PAUSE) return false;
    if (rounds <= 0){ load(); return false; }
    --rounds;
    since = 0.0f;
    return true;
}

bool Revolver::load(){
    if (loading > 0.0f || rounds >= ROUNDS) return false;
    loading = LOADING;
    return true;
}

float Revolver::getKick() const{
    // up at once, and back slower
    return since >= KICK ? 0.0f : glm::smoothstep(0.0f, 0.035f, since + 0.012f) * std::pow(1.0f - since / KICK, 2.0f);
}

void Revolver::draw(Shader& shader, const glm::mat4& model){
    if (!tried){
        tried = true;
        if (ShapeMesh::read(file, "PART", {&mesh})) mesh.upload();
        else std::cerr << "Couldn't load the revolver: " << file << std::endl;
    }
    if (!mesh.isReady()) return;
    shader.setVec3("tint", glm::vec3(1.0f));
    shader.setMatrix("model", model);
    mesh.draw();
}

float Revolver::reach(glm::vec2 from, glm::vec2 way, const Boat::Obstacle& o){
    auto circle = [&](glm::vec2 m){
        const glm::vec2 to = from - m;
        const float b = glm::dot(to, way), c = glm::dot(to, to) - o.radius * o.radius, h = b * b - c;
        if (c <= 0.0f) return 0.0f;
        return h < 0.0f || b > 0.0f ? -1.0f : -b - std::sqrt(h);
    };
    float best = -1.0f;
    auto nearer = [&](float t){ if (t >= 0.0f && (best < 0.0f || t < best)) best = t; };
    nearer(circle(o.a));
    nearer(circle(o.b));
    // the two sides between them
    const glm::vec2 line = o.b - o.a;
    const float length = glm::length(line);
    if (length < 1e-4f) return best;
    const glm::vec2 along = line / length, side(-along.y, along.x);
    const float across = glm::dot(way, side), away = glm::dot(from - o.a, side), at = glm::dot(from - o.a, along);
    if (std::fabs(away) <= o.radius && at >= 0.0f && at <= length) return 0.0f;
    if (std::fabs(across) > 1e-6f) for (float s : {-1.0f, 1.0f}){
        const float t = (s * o.radius - away) / across, where = at + t * glm::dot(way, along);
        if (where >= 0.0f && where <= length) nearer(t);
    }
    return best;
}
