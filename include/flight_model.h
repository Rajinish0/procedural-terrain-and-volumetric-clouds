#ifndef FLIGHT_MODEL_H
#define FLIGHT_MODEL_H

#include <glm/glm.hpp>
#include "menu.h"
#include "engine_consts.h"
#include "floats.h"
#include "rigid_body.h"

/*
How the controls move the airplane. There are two ways to fly: the original one, and a realistic one
with gravity, lift, drag and a throttle that stays where it is.
*/
class FlightModel{
public:
    // The keyboard sets these to +-0.1.
    // Positive is nose up, left wing down, nose left and more throttle
    struct Controls{ float pitch = 0.0f, roll = 0.0f, yaw = 0.0f, throttle = 0.0f; };

    bool realistic = true;

    // the original one
    float rollFactor = REngine::ROLL_FACTOR,
          stabilizingRollFactor = REngine::STABILIZING_ROLL,
          pitchSpeed = REngine::PITCH_SPEED,
          yawSpeed = REngine::YAW_SPEED,
          rollSpeed = REngine::ROLL_SPEED,
          maxThrottle = REngine::MAX_THROTTLE,
          inducedYawFactor = REngine::INDUCED_YAW_FACTOR;

    // the realistic one
    float aileronRate  = REngine::AILERON_RATE,
          elevatorRate = REngine::ELEVATOR_RATE;

    // rudders: see Floats::touch
    void update(RigidBody& body, Floats& floats, const Controls& controls, glm::vec3 rudders, float dt);

    // nobody is in the plane, the engine stops
    void shutDown(float dt) { engine *= std::exp(-1.5f * dt); }

    float getEngine() const { return engine; }
    // how fast the propeller turns, 0..1
    float getPower(const Controls& controls) const { return realistic ? engine : 0.5f + controls.throttle * 5.0f; }
    bool isStalling() const { return stall > 0.3f; }

    void addSettings(Menu::Page& page);

private:
    void flyOriginal(RigidBody& body, Floats& floats, const Controls& controls, glm::vec3 rudders, float dt);
    void flyRealistic(RigidBody& body, Floats& floats, const Controls& controls, glm::vec3 rudders, float dt);

    // state of the realistic one
    float engine = 0.5f, // position of the throttle lever
          stall  = 0.0f; // 0: air flows smoothly around the wing, 1: no more
    glm::vec3 surfaces = glm::vec3(0.0f); // elevator, aileron, rudder. They need a moment to move
    bool airborne = false;
};

#endif
