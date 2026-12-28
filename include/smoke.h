#ifndef SMOKE_H
#define SMOKE_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <vector>
#include "camera.h"
#include "shader.h"

// Smoke and steam of the trains: soft puffs that rise, grow and drift away with the wind
class Smoke{
public:
    static constexpr int MOST = 420;
    struct Puff{
        glm::vec3 position; float size;
        float time, alpha, seed, sunlit;    // time: 0..1, how much of its life is over
        float dark;                         // 0 white steam .. 1 coal
        glm::vec3 velocity;
        float growth, life, dense;          // per second, seconds, the largest alpha
        bool rises;
    };

    Smoke() = default;
    ~Smoke();
    Smoke(const Smoke&) = delete;
    Smoke& operator=(const Smoke&) = delete;

    void add(const Puff& puff);
    void update(float dt);

    // On top of the finished picture like the rain, otherwise the sky would hide it. The shader has to be in use,
    // depthTexture belongs to the scene, fade 0 is black
    void draw(Shader& shader, Camera& camera, GLuint depthTexture, float fade);

    const std::vector<Puff>& getPuffs() const { return puffs; }

private:
    std::vector<Puff> puffs;
    GLuint vao = 0, buffer = 0;
};

#endif
