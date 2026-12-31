#ifndef HOMESTEAD_H
#define HOMESTEAD_H

#include <glm/glm.hpp>
#include <functional>
#include <random>
#include <vector>
#include "boat.h"
#include "camera.h"
#include "shader.h"
#include "shape_mesh.h"
#include "smoke.h"

/*
The two places of the story. The ship that brought the horses over the sea lies wrecked on a beach. Not
far from it there is a meadow with a fence around it, and a cabin: that is where the gaucho brings them.
They are always at the same place, close to the pier where the game starts.
*/
class Homestead{
public:
    static constexpr glm::vec2 WRECK = glm::vec2(133.5f, -333.0f);
    static constexpr float     WRECK_SIZE = 17.0f; // radius
    static constexpr glm::vec2 MEADOW = glm::vec2(196.0f, -549.0f), CABIN = glm::vec2(177.0f, -518.5f), STABLE = glm::vec2(198.0f, -563.6f);
    static constexpr float     VIEW_DISTANCE = 800.0f, REFLECTION_DISTANCE = 300.0f;
    static constexpr int       SHOES = 9; // there is room for so many horseshoes at the gate

    // The corners of the fence, seen from above clockwise. The gate is between the last and the first one
    static const std::vector<glm::vec2>& fence();
    static constexpr glm::vec2 OUTSIDE = glm::vec2(191.0f, -520.5f), INSIDE = glm::vec2(191.0f, -536.0f); // in front of the gate and behind it

    // on the meadow, and that far away from the fence
    static bool isInside(glm::vec2 p, float margin = 0.0f);
    static float toFence(glm::vec2 p); // without the gate
    // Nothing else may be there: no trees, no rocks, no other herds. room: around it
    static bool isFree(glm::vec2 p, float room = 0.0f);

    Homestead();

    void update(float dt, glm::vec3 camera);

    // The shader has to be in use, with its matrices set. sunlit tells whether the light reaches a place
    void draw(Shader& shader, const glm::mat4& viewProj, glm::vec3 camera, bool reflected, const std::function<float(glm::vec3)>& sunlit);
    void drawShadows(Shader& shader, const glm::mat4& viewProj);
    // like the one of the trains, see Smoke::draw
    void drawSmoke(Shader& shader, Camera& camera, GLuint depthTexture, float fade) { if (enabled) smoke.draw(shader, camera, depthTexture, fade); }

    void findObstacles(glm::vec2 p, float within, std::vector<Boat::Obstacle>& obstacles) const;
    // the walls of the cabin, for the camera
    void findWalls(glm::vec2 p, std::vector<Boat::Obstacle>& walls) const;

    int herds = 0; // so many came home, for each one a horseshoe hangs at the gate
    bool enabled = true;

private:
    struct Place{
        glm::vec3 origin;
        float radius;
        ShapeMesh mesh;
        std::vector<Boat::Obstacle> obstacles;
    };
    bool isVisible(const Place& place, const glm::mat4& viewProj) const;
    glm::mat4 shoeAt(int i) const;

    Place wreck, home;
    ShapeMesh prints, shoe;
    glm::vec3 chimney = glm::vec3(0.0f);
    Smoke smoke;
    float nextPuff = 0.0f, smokeLit = 1.0f;
    std::mt19937 generator{7};
};

#endif
