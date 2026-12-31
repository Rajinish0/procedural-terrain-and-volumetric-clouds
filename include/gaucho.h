#ifndef GAUCHO_H
#define GAUCHO_H

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "boat.h"
#include "camera.h"
#include "chase_camera.h"
#include "gaucho_pose.h"
#include "horse.h"

/*
The rider, once he is off his horse. He walks to where the camera looks, runs, and gets on again.
While he rides, HorsePose moves him and this class only waits.
*/
class Gaucho{
public:
    static constexpr float WALK = 1.55f, RUN = 4.3f, DEEPEST = 1.0f; // he doesn't swim either
    static constexpr float STEEPEST = 1.15f; // height per way
    static constexpr float MOUNTING = 1.7f, DISMOUNTING = 1.35f; // seconds
    static constexpr float CLOSE = 4.5f;     // to the horse to get on, he walks the rest of the way

    enum State {RIDING, GETTING_OFF, WALKING, GOING_TO_HORSE, GETTING_ON, GOING_TO_NECK, PETTING};

    Gaucho(const std::string& directory, float waterHeight, std::function<float(glm::vec2)> ground);

    State getState() const { return state; }
    bool isOnFoot() const { return state != RIDING; }
    bool isClimbing() const { return state == GETTING_OFF || state == GETTING_ON; }

    // back in the saddle at once
    void ride() { state = RIDING; }
    // Off the horse, or on again when it is close enough. False if that isn't possible now
    bool climb(const Horse& horse);
    // Goes to the neck of the horse and strokes it, or stops that. False if the horse is too far away
    bool pet(const Horse& horse);
    // -1 on its left side, 1 on the right, 0 while he doesn't
    float isPetting() const { return state == PETTING && leaving <= 0.0f ? side : 0.0f; }
    static constexpr float PETS = 8.0f; // seconds
    // calls the horse. False while he can't
    bool whistle();

    // for the next update. way: where to go in the world, its length is how fast (0..1)
    void steer(glm::vec2 way, bool running) { this->way = way; this->running = running; }
    void readKeys(GLFWwindow* window, const Camera& camera);

    void update(float dt, const Horse& horse);

    // houses: the camera stays outside
    void moveCamera(Camera& camera, GLFWwindow* window, float dt, const std::vector<Boat::Obstacle>& houses);
    void resetCamera() { chase.reset(); }

    // the shader has to be in use, with its matrices set
    void draw(Shader& shader);
    // The same model for somebody else, for the drivers of a race. Poncho: see Horse::Colors
    void drawAs(Shader& shader, const glm::mat4& matrix, const std::vector<glm::mat4>& bones, glm::vec4 poncho);
    GauchoPose newPose() const { return GauchoPose(data.bones, clips); }

    glm::vec3 getPos() const { return body.position; }
    glm::vec3 getDirection() const { return {std::sin(body.heading), 0.0f, -std::cos(body.heading)}; }
    float getSpeed() const { return body.speed; }
    glm::vec3 getGroundNormal() const;
    GauchoPose& getPose() { return pose; }
    const GauchoPose::Body& getBody() const { return body; }

    std::vector<Boat::Obstacle> obstacles; // the horse is added by itself
    bool covered = false; // in a tunnel: the camera can be below the ground

private:
    void step(float dt, const Horse& horse);
    void walk(float dt);
    void collide(const std::vector<Boat::Obstacle>& obstacles);
    glm::vec2 slopeAt(glm::vec2 p) const;
    // next to the saddle, on the left (-1) or right side (1)
    glm::vec2 besides(const Horse& horse, float side) const;
    glm::vec2 atNeck(const Horse& horse, float side) const;
    static GauchoPose::Neck neckOf(const Horse& horse, float side);
    bool isClose(const Horse& horse) const;
    bool isFree(glm::vec2 p, const Horse& horse, bool nothingAround) const;
    static GauchoPose::Saddle saddleOf(const Horse& horse);
    static Boat::Obstacle shapeOf(const Horse& horse);

    std::string directory;
    HorseModel::Data data;
    std::vector<GauchoPose::Clip> clips;
    std::unique_ptr<HorseModel> model;
    GauchoPose pose;
    GauchoPose::Body body;
    float waterHeight;
    std::function<float(glm::vec2)> ground;
    State state = RIDING;
    float side = -1.0f, up = 1.0f, waited = 0.0f;
    float petted = 0.0f, leaving = 0.0f; // seconds
    glm::vec2 way = glm::vec2(0.0f), wish = glm::vec2(0.0f); // wish: what the player wants, he can also go somewhere by himself
    bool running = false;
    float cameraHeight = 0.0f, cameraRoom = 1.0f;
    glm::vec3 seat = glm::vec3(0.0f); // where the camera of the horse looks to
    float seatHeading = 0.0f;
    ChaseCamera chase;
};

#endif
