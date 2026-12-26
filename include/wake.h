#ifndef WAKE_H
#define WAKE_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <memory>
#include "compute_shader.h"
#include "shader.h"

/*
Simulates the waves and the foam behind the boat on a square of water that moves along with it.
The boat pushes the water away in front and leaves a hole behind, everything else follows from that.
*/
class Wake{
public:
    static constexpr int SIZE = 384;

    Wake() = default;
    ~Wake();
    Wake(const Wake&) = delete;
    Wake& operator=(const Wake&) = delete;

    struct Hull{
        float length = 3.8f, width = 1.25f; // half of them
        float push = 1.0f;                  // how deep it is in the water, 0..1
        float apart = 0.0f;                 // two floats, this far from the middle
        float texel = 0.5f;                 // world units, small things need smaller ones
    };

    void update(float dt, glm::vec2 boat, glm::vec2 direction, float speed, float engine, Hull hull);

    // forgets everything, the next update starts with calm water
    void stop() { running = false; }

    // textures and uniforms for the water shader, which has to be in use
    void bind(Shader& shader, int unit) const;

private:
    void create();

    GLuint textures[2] = {}; // height, speed upwards, foam
    int current = 0;
    bool running = false;
    glm::ivec2 corner = glm::ivec2(0); // in texels
    glm::vec2 lastBoat = glm::vec2(0.0f), lastDirection = glm::vec2(0.0f, -1.0f);
    float lastPush = 0.0f, texel = 0.5f;
    float rest = 0.0f; // time that is not simulated yet
    std::unique_ptr<ComputeShader> shader;
};

#endif
