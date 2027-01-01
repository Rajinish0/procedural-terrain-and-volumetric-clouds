#ifndef BIRDS_H
#define BIRDS_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <random>
#include <vector>
#include "perlin.h"
#include "shader.h"

/*
Flocks of gulls and ravens around the airplane, during the day.
Birds::update moves them (no OpenGL needed), Birds::draw draws all of them with one call.
*/
class Birds{
public:
    static constexpr int FLOCKS = 8;
    static constexpr float VIEW_DISTANCE = 380.0f; // further away a bird is hardly a pixel

    enum Kind {GULL, RAVEN};

    // what the vertex shader gets for every bird
    struct Instance{
        glm::vec3 position;
        float size;      // half the wingspan
        glm::vec3 direction;
        float bank;      // radians, positive to the right
        float phase;     // of the wing beat
        float flapping;  // 0 gliding .. 1 flapping
        float kind;
    };

    explicit Birds(float waterHeight, unsigned int seed = 7);
    ~Birds();
    Birds(const Birds&) = delete;
    Birds& operator=(const Birds&) = delete;

    // sunHeight is the sine of its elevation, the birds leave when it gets low
    void update(float dt, glm::vec3 airplane, float sunHeight);

    // a loud bang: they fly up and away from it
    void scare(glm::vec3 from);

    // the shader has to be in use, with its matrices set
    void draw();

    const std::vector<Instance>& getInstances() const { return instances; }

    // height of the terrain in world units, the same as the one of the drawn terrain
    float ground(glm::vec2 world) const;

    bool enabled = true;

private:
    struct Bird{
        glm::vec3 pos, vel;
        float bank, phase, flapping, size, seed;
    };
    struct Flock{
        std::vector<Bird> birds;
        Kind kind = GULL;
        bool present = false;
        float wait = 0.0f;     // seconds until it may come back
        float fade = 0.0f;     // the birds grow and shrink far away, so they don't pop up
        float heading = 0.0f, turn = 0.0f;
        float clearance = 0.0f; // how high it flies above the ground
        float scared = 0.0f;    // seconds
        glm::vec2 danger = glm::vec2(0.0f);
        float bedtime = 0.0f;   // it leaves when the sun is lower than that
    };

    void spawn(Flock& flock, glm::vec3 airplane);
    void move(Flock& flock, float dt, glm::vec3 airplane, bool leaving);
    float random(float from, float to);
    void createMesh();

    Perlin2d perlin;
    float waterHeight;
    std::mt19937 generator;
    std::vector<Flock> flocks;
    std::vector<Instance> instances;
    glm::vec3 lastAirplane = glm::vec3(0.0f), airplaneVel = glm::vec3(0.0f);
    bool started = false;
    float time = 0.0f;

    GLuint VAO = 0, meshBuffer = 0, instanceBuffer = 0;
    int vertexCount = 0;
};

#endif
