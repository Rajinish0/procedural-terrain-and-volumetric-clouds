#include "smoke.h"
#include <algorithm>
#include <cmath>
#include <cstddef>

Smoke::~Smoke(){
    if (!vao) return;
    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &buffer);
}

void Smoke::add(const Puff& puff){
    if ((int)puffs.size() >= MOST) puffs.erase(puffs.begin());
    puffs.push_back(puff);
}

void Smoke::update(float dt){
    const glm::vec3 wind(1.3f, 0.0f, -0.9f); // the same side as in Rain
    for (Puff& p : puffs){
        p.time += dt / p.life;
        // the air stops it soon, then it only rises because it is warm
        const glm::vec3 goal = wind + glm::vec3(0.0f, p.rises ? 1.5f * (1.0f - 0.6f * p.time) : 0.1f, 0.0f);
        p.velocity += (goal - p.velocity) * (1.0f - std::exp(-1.7f * dt));
        p.position += p.velocity * dt;
        p.size += p.growth * dt * (1.3f - 0.8f * p.time);
        p.alpha = p.dense * glm::smoothstep(-0.004f, 0.008f, p.time) * std::pow(std::max(1.0f - p.time, 0.0f), 1.3f);
    }
    puffs.erase(std::remove_if(puffs.begin(), puffs.end(), [](const Puff& p){ return p.time >= 1.0f; }), puffs.end());
}

void Smoke::draw(Shader& shader, Camera& camera, GLuint depthTexture, float fade){
    if (puffs.empty()) return;
    if (!vao){
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &buffer);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        const std::pair<int, size_t> attributes[] = {{4, offsetof(Puff, position)}, {4, offsetof(Puff, time)}, {1, offsetof(Puff, dark)}};
        for (int i = 0; i < 3; ++i){
            glEnableVertexAttribArray(i);
            glVertexAttribPointer(i, attributes[i].first, GL_FLOAT, GL_FALSE, sizeof(Puff), (void*)attributes[i].second);
            glVertexAttribDivisor(i, 1);
        }
    }
    // the farthest first
    std::vector<Puff> sorted = puffs;
    std::sort(sorted.begin(), sorted.end(), [&](const Puff& a, const Puff& b){ return glm::distance(a.position, camera.position) > glm::distance(b.position, camera.position); });

    shader.setMatrix("view", camera.getView());
    shader.setMatrix("proj", camera.getProj());
    shader.setVec3("camPos", camera.position);
    shader.setFloat("fade", fade);
    shader.setInt("depthTexture", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, depthTexture);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBufferData(GL_ARRAY_BUFFER, sorted.size() * sizeof(Puff), sorted.data(), GL_STREAM_DRAW);
    glDrawArraysInstanced(GL_TRIANGLES, 0, 6, (GLsizei)sorted.size());
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glEnable(GL_DEPTH_TEST);
}
