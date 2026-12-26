#include "wake.h"
#include <algorithm>
#include <cmath>

Wake::~Wake(){
    if (textures[0]) glDeleteTextures(2, textures);
}

void Wake::create(){
    shader = std::make_unique<ComputeShader>("shaders/wake.glsl");
    glGenTextures(2, textures);
    glActiveTexture(GL_TEXTURE0);
    for (GLuint id : textures){
        glBindTexture(GL_TEXTURE_2D, id);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA16F, SIZE, SIZE);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
}

void Wake::update(float dt, glm::vec2 boat, glm::vec2 direction, float speed, float engine, Hull hull){
    if (!shader) create();
    const float STEP = 1.0f / 60.0f; // always the same, otherwise the waves would depend on the frame rate
    const bool start = !running || glm::distance(boat, lastBoat) > 20.0f || hull.texel != texel;
    if (start){
        running = true;
        texel = hull.texel;
        rest = STEP;
        lastBoat = boat;
        lastDirection = direction;
        lastPush = hull.push;
    }
    rest = std::min(rest + dt, 4.0f * STEP);
    const int steps = (int)(rest / STEP);
    if (!steps) return;
    rest -= steps * STEP;

    // there is more to see behind the boat than in front of it. Whole texels, that keeps the waves sharp
    const glm::ivec2 before = corner;
    corner = glm::ivec2(glm::floor((boat - direction * (SIZE * texel * 0.28f)) / texel)) - SIZE / 2;

    shader->use();
    shader->setInt("state", 0);
    shader->setFloat("texel", texel);
    shader->setFloat("dt", STEP);
    shader->setFloat("speed", speed);
    shader->setFloat("engine", engine);
    shader->setVec2("size", glm::vec2(hull.length, hull.width));
    shader->setFloat("apart", hull.apart);
    shader->setVec2("corner", glm::vec2(corner));
    for (int i = 0; i < steps; ++i){
        const float a = (float)i / steps, b = (float)(i + 1) / steps;
        shader->setBool("start", start && i == 0);
        shader->setVec2("shift", i == 0 && !start ? glm::vec2(corner - before) : glm::vec2(0.0f));
        shader->setFloat("oldPush", glm::mix(lastPush, hull.push, a));
        shader->setFloat("push", glm::mix(lastPush, hull.push, b));
        shader->setVec2("oldBoat", glm::mix(lastBoat, boat, a));
        shader->setVec2("oldDirection", glm::normalize(glm::mix(lastDirection, direction, a)));
        shader->setVec2("boat", glm::mix(lastBoat, boat, b));
        shader->setVec2("direction", glm::normalize(glm::mix(lastDirection, direction, b)));
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, textures[current]);
        glBindImageTexture(0, textures[1 - current], 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
        glDispatchCompute(SIZE / 16, SIZE / 16, 1);
        glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT);
        current = 1 - current;
    }
    lastBoat = boat;
    lastDirection = direction;
    lastPush = hull.push;
}

void Wake::bind(Shader& shader, int unit) const{
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, textures[current]);
    shader.setInt("wakeMap", unit);
    // corner and size, 0 when there is none
    shader.setVec3("wakeArea", running ? glm::vec3(glm::vec2(corner) * texel, SIZE * texel) : glm::vec3(0.0f));
}
