#ifndef REVOLVER_H
#define REVOLVER_H

#include <glm/glm.hpp>
#include <string>
#include "boat.h"
#include "shader.h"
#include "shape_mesh.h"

/*
The revolver of the gaucho: six shots, then he has to load it again. See models/revolver/Read-Me.txt.
*/
class Revolver{
public:
    static constexpr int   ROUNDS = 6;
    static constexpr float PAUSE = 0.36f, LOADING = 1.75f; // seconds
    static constexpr float KICK = 0.30f;                   // seconds until it points to the target again
    static constexpr float REACH = 140.0f;                 // m, it is hard enough to hit something there

    explicit Revolver(std::string file) :file(std::move(file)) {}

    void update(float dt);
    // true when it fires. ready: he aims with it
    bool pull(bool ready);
    // he does it when he has time, too
    bool load();
    int getRounds() const { return rounds; }
    bool isLoading() const { return loading > 0.0f; }
    float getLoading() const { return loading > 0.0f ? 1.0f - loading / LOADING : 0.0f; } // 0..1
    float getKick() const;      // 1 .. 0 after a shot
    float sinceShot() const { return since; }

    // in the model: the barrel points to -z, the grip is at 0
    static constexpr glm::vec3 MUZZLE = glm::vec3(0.0f, 0.063f, -0.234f);

    // the shader has to be in use, with its matrices set
    void draw(Shader& shader, const glm::mat4& model);

    // How far a bullet flies until it is in that obstacle, seen from above. way: its length is 1. -1 when it misses
    static float reach(glm::vec2 from, glm::vec2 way, const Boat::Obstacle& obstacle);

private:
    std::string file;
    int rounds = ROUNDS;
    float since = 100.0f, loading = 0.0f;
    ShapeMesh mesh;
    bool tried = false;
};

#endif
