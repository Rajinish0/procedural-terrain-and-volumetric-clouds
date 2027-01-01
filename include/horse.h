#ifndef HORSE_H
#define HORSE_H

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <functional>
#include <memory>
#include <set>
#include <utility>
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
    // Is there enough land that it can walk to from p? closed: cells of a grid from where there isn't, for the next calls
    using Cells = std::set<std::pair<int, int>>;
    bool canRoam(glm::vec2 p, Cells& closed) const;

    // for the next update. gas: 1 faster .. -1 slower and then backwards, wheel: 1 right .. -1 left
    void steer(float gas, float wheel) { this->gas = gas; this->wheel = wheel; }
    void readKeys(GLFWwindow* window);
    // it goes there by itself, not faster than that, and doesn't stop
    void goTo(glm::vec2 p, float speed);
    // it goes there by itself and stops that far away. True when it has arrived
    bool comeTo(glm::vec2 p, float closest);

    void update(float dt);

    // aiming: 0..1, closer and over the right shoulder of the rider
    void moveCamera(Camera& camera, GLFWwindow* window, float dt, float aiming = 0.0f);
    void kickCamera() { chase.lookAround(glm::radians(0.12f), glm::radians(0.55f)); }
    // is its head, its neck or its body where the rider shoots? way: its length is 1
    bool isInTheWay(glm::vec3 from, glm::vec3 way) const;
    void resetCamera() { chase.reset(); }

    // the shader has to be in use, with its matrices set. detail: see HorseModel::bare, only without a saddle
    void draw(Shader& shader, int detail = 0);
    // reads the pictures, that takes a moment. Otherwise it happens when it is drawn for the first time
    void loadModel();
    // The others look the same, only with other colors. Every one of them has to do this, or it reads all of it again
    void shareModel(Horse& other) { other.loadModel(); model = other.model; }
    // rgb: the color, a: how much of it. The one of the coat is the brightness of its lighter parts
    struct Colors{ glm::vec4 coat = glm::vec4(0.0f), mane = glm::vec4(0.0f), poncho = glm::vec4(0.0f); } colors;
    static const std::vector<Colors>& coats(); // black, dark brown, grey, golden with a light mane, and the one of the gaucho, then others
    float size = 1.0f;  // foals are smaller. Before it is placed
    bool saddled = true;
    float swiftness = 1.0f; // how fast it is, compared to MAX_SPEED
    float agility = 1.0f;   // how quickly it turns and speeds up

    glm::vec3 getPos() const { return body.position; }
    glm::vec3 getDirection() const { return {std::sin(body.heading), 0.0f, -std::cos(body.heading)}; }
    float getSpeed() const { return body.speed; }
    float getWading() const { return wading; } // how deep it stands in the water
    glm::vec3 getGroundNormal() const;
    HorsePose& getPose() { return pose; }
    const HorsePose& getPose() const { return pose; }
    const HorsePose::Body& getBody() const { return body; }
    // in the world, see HorsePose
    glm::vec3 getJoint(const std::string& name) const { return size * pose.getJoint(own(body), name); }
    glm::vec3 getSkin(const std::string& bone, glm::vec3 rest) const { return size * pose.getSkin(own(body), bone, rest); }
    glm::vec3 getLips() const { return size * pose.getLips(own(body)); }
    bool stepped(HorsePose::Step& step);

    std::vector<Boat::Obstacle> obstacles;
    bool covered = false; // in a tunnel: the camera can be below the ground
    bool riderHidden = false; // somebody else draws him, and holds the reins there:
    glm::vec3 reinsAt = glm::vec3(0.0f);
    bool ridden = false, alert = false; // is the rider in the saddle? Or does he want something else from it?
    float petted = 0.0f, watch = 0.0f, wary = 0.0f; // see HorsePose::Body
    float waveStrength = 0.0f, waveTime = 0.0f; // of the water in front of its mouth

private:
    // The world as a small horse sees it: everything is larger. So the pose doesn't have to know about its size
    HorsePose::Body own(HorsePose::Body body) const;
    float groundOf(glm::vec2 p) const { return ground(p * size) / size; }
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
