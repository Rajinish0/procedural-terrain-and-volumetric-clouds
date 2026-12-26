#ifndef BOAT_H
#define BOAT_H

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/quaternion.hpp>
#include <vector>
#include "shape_mesh.h"
#include "camera.h"
#include "chase_camera.h"
#include "lighting.h"
#include "shader.h"

/*
A small fishing boat to sail through the fjords. One unit is roughly one meter, but it is faster
than a real one because the villages are far apart.
*/
class Boat{
public:
    static constexpr float LENGTH = 7.6f, WIDTH = 2.7f, DRAFT = 0.55f;
    static constexpr float MAX_SPEED = 15.0f;
    static constexpr float TURN_RADIUS = 20.0f;

    // something in the water that doesn't move: a line from a to b, that thick to both sides
    struct Obstacle{ glm::vec2 a, b; float radius; };

    explicit Boat(float waterHeight) :waterHeight(waterHeight) {}

    // heading in degrees, 0 looks towards -z and 90 towards +x, like Airplane::setHeading
    void place(glm::vec2 position, float heading);
    bool isPlaced() const { return placed; }

    // Steers for the next update like the keyboard does. gas: 1 forwards .. -1 backwards, wheel: 1 right .. -1 left
    void steer(float gas, float wheel) { this->gas = gas; this->wheel = wheel; }
    void readKeys(GLFWwindow* window);

    // time is the one of the waves, see Lighting::time
    void update(float dt, float time);

    void moveCamera(Camera& camera, GLFWwindow* window, float dt);
    void resetCamera() { chase.reset(); }

    // position lights and the searchlight, like the ones of the airplane
    void addLights(Lighting& lighting) const;

    // the shader has to be in use, with its matrices set
    void draw(Shader& shader);
    // the same model somewhere else in other colors, see Traffic. speed: 0..1
    void drawAt(Shader& shader, const glm::mat4& matrix, float speed, glm::vec3 hull, glm::vec3 trim);

    glm::vec3 getPos() const { return position; }
    glm::vec3 getDirection() const { return {std::sin(heading), 0.0f, -std::cos(heading)}; }
    glm::vec2 getVelocity() const { return velocity; }
    float getSpeed() const;  // forwards
    float getEngine() const { return engine; } // -1..1
    glm::mat4 getMatrix() const;
    bool isAground() const { return aground; }

    std::vector<Obstacle> obstacles;
    float waveStrength = 1.0f;
    bool searchlight = true;

private:
    void step(float dt, float time);
    void collide(float dt);
    void createMesh();

    float waterHeight;
    bool placed = false, aground = false;
    glm::vec3 position = glm::vec3(0.0f); // of the middle, at the height of the waterline
    glm::vec2 velocity = glm::vec2(0.0f);
    float heading = 0.0f, turn = 0.0f; // radians, to the right
    float gas = 0.0f, wheel = 0.0f, engine = 0.0f, rudder = 0.0f;
    // moved by the waves, by turning and by speeding up. Radians: bow up, right side down
    float pitch = 0.0f, roll = 0.0f, lift = 0.0f;
    float pitchSpeed = 0.0f, rollSpeed = 0.0f, liftSpeed = 0.0f;

    ChaseCamera chase;
    bool lightKeyDown = false;
    ShapeMesh mesh;
};

#endif
