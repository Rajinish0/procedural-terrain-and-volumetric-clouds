#ifndef HORSE_H
#define HORSE_H

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <functional>
#include <memory>
#include <vector>
#include "boat.h"
#include "camera.h"
#include "chase_camera.h"
#include "horse_model.h"
#include "horse_pose.h"
#include "shader.h"

/*
A horse to ride over the land. It speeds up from walk to trot to gallop, gets slower uphill, goes
around trees by itself, and refuses cliffs and deep water. When it stands at the water, it drinks.
*/
class Horse{
public:
    static constexpr float MAX_SPEED = 13.0f, DEEPEST = 0.95f; // it doesn't swim
    static constexpr float STEEPEST = 0.90f; // height per way

    // The name of the folder with the model. ground: height of the terrain
    Horse(const std::string& directory, float waterHeight, std::function<float(glm::vec2)> ground);

    // heading in degrees like Boat::place
    void place(glm::vec2 position, float heading);
    bool isPlaced() const { return placed; }

    // Is there room for it to stand?
    bool canStand(glm::vec2 p) const;

    // for the next update. gas: 1 faster .. -1 slower and then backwards, wheel: 1 right .. -1 left
    void steer(float gas, float wheel) { this->gas = gas; this->wheel = wheel; }
    void readKeys(GLFWwindow* window);
    // it goes there by itself, not faster than that, and doesn't stop
    void goTo(glm::vec2 p, float speed);
    // it goes there by itself and stops that far away. True when it has arrived
    bool comeTo(glm::vec2 p, float closest);

    void update(float dt);

    void moveCamera(Camera& camera, GLFWwindow* window, float dt);
    void resetCamera() { chase.reset(); }

    // the shader has to be in use, with its matrices set
    void draw(Shader& shader);
    // the others look the same, only with other colors
    void shareModel(const Horse& other) { if (other.model) model = other.model; }
    // rgb: the color, a: how much of it. The one of the coat is the brightness of its lighter parts
    struct Colors{ glm::vec4 coat = glm::vec4(0.0f), mane = glm::vec4(0.0f), poncho = glm::vec4(0.0f); } colors;

    glm::vec3 getPos() const { return body.position; }
    glm::vec3 getDirection() const { return {std::sin(body.heading), 0.0f, -std::cos(body.heading)}; }
    float getSpeed() const { return body.speed; }
    float getWading() const { return wading; } // how deep it stands in the water
    glm::vec3 getGroundNormal() const;
    HorsePose& getPose() { return pose; }
    const HorsePose& getPose() const { return pose; }
    const HorsePose::Body& getBody() const { return body; }

    std::vector<Boat::Obstacle> obstacles;
    bool covered = false; // in a tunnel: the camera can be below the ground
    bool ridden = false, alert = false; // is the rider in the saddle? Or does he want something else from it?
    float petted = 0.0f; // see HorsePose::Body
    float waveStrength = 0.0f, waveTime = 0.0f; // of the water in front of its mouth

private:
    void step(float dt);
    void collide();
    // steers around what is in the way, but not around what stands at the goal
    float avoid(glm::vec2 goal = glm::vec2(1e6f)) const;
    glm::vec2 slopeAt(glm::vec2 p) const;

    std::string directory;
    std::shared_ptr<const HorseModel::Data> data;
    std::shared_ptr<HorseModel> model;
    HorsePose pose;
    HorsePose::Body body;
    float waterHeight;
    std::function<float(glm::vec2)> ground;
    bool placed = false;
    float gas = 0.0f, wheel = 0.0f, wading = 0.0f;
    float cameraHeight = 0.0f;
    ChaseCamera chase;
};

#endif
