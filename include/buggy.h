#ifndef BUGGY_H
#define BUGGY_H

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <functional>
#include <vector>
#include "boat.h"
#include "camera.h"
#include "chase_camera.h"
#include "lighting.h"

/*
An open car for driving over the land. A rigid body on four springs: every wheel feels the ground below
it, and can only push as much as it is pressed down. So it slides in fast curves, jumps over hilltops and
can roll over, then it is put back on its wheels. The other drivers of a race have the same one.
All forces are per mass. No OpenGL needed.
*/
class Buggy{
public:
    static constexpr float MAX_SPEED = 27.0f;
    static constexpr float BASE = 2.50f, TRACK = 1.78f; // between the axles, and between the wheels of one
    static constexpr float RADIUS = 0.47f;              // of the wheels
    static constexpr float DROOP = 0.40f;               // how far a wheel can hang down
    static constexpr float MOUNT = 0.05f;               // height of the springs over the middle of the car
    static constexpr float DEEPEST = 1.15f;             // then the engine is full of water
    static constexpr float HALF_LENGTH = 1.70f, HALF_WIDTH = 1.05f;

    struct Wheel{ // front left, front right, back left, back right
        float length = 0.2f;   // of its spring
        float steer = 0.0f;    // radians, to the right
        float rolled = 0.0f;   // radians
        float slide = 0.0f;    // m/s over the ground
        bool touches = false;
        glm::vec3 contact = glm::vec3(0.0f);
    };

    Buggy(float waterHeight, std::function<float(glm::vec2)> ground) :waterHeight(waterHeight), ground(std::move(ground)) {}

    // heading in degrees like Boat::place
    void place(glm::vec2 position, float heading);
    bool isPlaced() const { return placed; }

    // for the next update. gas: 1 faster .. -1 brakes and then backwards, wheel: 1 right .. -1 left
    void steer(float gas, float wheel, bool handbrake = false) { this->gas = gas; this->wheel = wheel; this->handbrake = handbrake; }
    void readKeys(GLFWwindow* window);

    void update(float dt);
    // it was hit: moves it away and changes how fast it goes. at: where, from its middle
    void shove(glm::vec2 away, glm::vec2 push, glm::vec2 at);

    void moveCamera(Camera& camera, GLFWwindow* window, float dt);
    void resetCamera() { chase.reset(); }
    // the headlights
    void addLights(Lighting& lighting) const;

    glm::vec3 getPos() const { return position; } // of the middle, about 0.65 m above the ground
    glm::vec3 getVelocity() const { return velocity; }
    glm::vec3 getDirection() const; // level
    float getHeading() const;       // radians, 0 looks towards -z, to the right
    float getSpeed() const { return glm::dot(velocity, turned * glm::vec3(0.0f, 0.0f, -1.0f)); } // forwards
    float getGas() const { return pedal; }
    bool isBraking() const { return braking; }
    glm::mat4 getMatrix() const;
    glm::mat4 getWheelMatrix(int i) const; // its axle is x
    const Wheel& getWheel(int i) const { return wheels[i]; }
    int getTouching() const { return wheels[0].touches + wheels[1].touches + wheels[2].touches + wheels[3].touches; }
    glm::vec3 getUp() const { return turned * glm::vec3(0.0f, 1.0f, 0.0f); }
    float getWading() const { return wading; }
    // of the engine: 0 it idles .. 1, it falls when the next gear comes
    float getRevs() const { return revs; }
    // how hard it has just hit something, or the ground with its frame, m/s, only once
    float takeCrash() { const float c = crash; crash = 0.0f; return c; }
    float takeThump() { const float c = thump; thump = 0.0f; return c; }

    // --- the exhaust: it bangs when the gear changes and when he lets go of the gas at high speed
    float takeBang() { const float b = bang; bang = 0.0f; return b; } // 0..1, only once
    float getFire() const { return fire; }                            // 0..1, how long the flame is
    glm::vec3 getExhaust() const { return position + turned * glm::vec3(0.035f, 1.05f, 2.40f); }
    glm::vec3 getExhaustWay() const { return turned * glm::vec3(0.0f, 0.40f, 0.92f); }

    std::vector<Boat::Obstacle> obstacles;
    float grip = 1.0f;   // of the ground: 1 is dry dirt
    float power = 1.0f;  // of the engine
    bool lamps = true;
    bool covered = false; // in a tunnel: the camera can be below the ground
    float dirt = 0.0f;    // 0..1, on the paint

private:
    void step(float dt);
    void hitGround();
    void collide();
    void rescue(float dt);
    void burn(float dt);
    float random() { dice = dice * 1664525u + 1013904223u; return (float)(dice >> 8) / 16777216.0f; }
    void putBack(glm::vec2 p, float heading);
    glm::vec3 normalAt(glm::vec2 p, float height) const;
    glm::vec3 spin(glm::vec3 torque) const; // what a torque does
    void push(glm::vec3 impulse, glm::vec3 at) { velocity += impulse; turning += spin(glm::cross(at, impulse)); }

    float waterHeight;
    std::function<float(glm::vec2)> ground;
    bool placed = false, braking = false, handbrake = false, lightKeyDown = false;
    glm::vec3 position = glm::vec3(0.0f), velocity = glm::vec3(0.0f), turning = glm::vec3(0.0f); // radians per second
    glm::quat turned = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    float gas = 0.0f, wheel = 0.0f, pedal = 0.0f, steering = 0.0f;
    Wheel wheels[4];
    float wading = 0.0f, revs = 0.0f, crash = 0.0f, thump = 0.0f, helpless = 0.0f, drowned = 0.0f;
    int gear = 0;
    float fire = 0.0f, bang = 0.0f, pressure = 0.0f, untilPop = 0.0f; // pressure: how hard the engine has worked
    int pops = 0;
    unsigned int dice = 7;
    glm::vec2 safePlace = glm::vec2(0.0f); // where everything was still fine
    float safeHeading = 0.0f, sinceSafe = 0.0f;
    float cameraHeight = 0.0f;
    ChaseCamera chase;
};

#endif
