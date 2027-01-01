#include "flight_model.h"

void FlightModel::update(RigidBody& body, Floats& floats, const Controls& controls, glm::vec3 rudders, float dt){
    if (!realistic){
        airborne = false;
        body.linearDamp = 0.5f;
        body.angularDamp = 0.3f;
        // the water needs smaller steps
        const int steps = floats.isNear(body) ? (int)std::ceil(glm::clamp(dt, 0.0f, 0.25f) * 120.0f) : 1;
        for (int i = 0; i < steps; ++i) flyOriginal(body, floats, controls, rudders, dt / steps);
        return;
    }

    // drag is part of the model
    body.linearDamp = 1.0f;
    body.angularDamp = 1.0f;
    if (!airborne && !floats.isFloating())
        body.setLinearVel(body.getDirection() * std::max(glm::length(body.getLinearVel()), REngine::CRUISE_SPEED));
    airborne = true;

    // small equal steps, so the plane doesn't handle differently when the frame rate changes
    dt = glm::clamp(dt, 0.0f, 0.25f);
    const int steps = (int)std::ceil(dt * 120.0f);
    for (int i = 0; i < steps; ++i) flyRealistic(body, floats, controls, rudders, dt / steps);
}

void FlightModel::flyOriginal(RigidBody& body, Floats& floats, const Controls& controls, glm::vec3 rudders, float dt){
    const glm::quat orient = body.getOrient();
    const float speed = glm::length(body.getLocalLinVel());
    const glm::vec3 rightVector = orient * glm::vec3(1, 0, 0), frontVector = orient * glm::vec3(0, 0, -1);
    const float currentRoll = std::atan2(rightVector.y, std::fabs(rightVector.x));
    const float currentPitch = std::atan2(frontVector.y, glm::length(glm::vec2(frontVector.x, frontVector.z)));

    float stabilizingRoll = 0.0f, stabilizingPitch = 0.0f;
    if (std::fabs(currentRoll) > 0.1) stabilizingRoll = -currentRoll * 0.1f;
    if (std::fabs(currentPitch) > 0.1) stabilizingPitch = -currentPitch * 0.05f;
    const float inducedYaw = currentRoll * inducedYawFactor;
    const float inducedPitch = -std::fabs(controls.roll) * .1f;

    body.applyRelativeForce(glm::vec3(0.0f, 0.0f, -1.0f) * controls.throttle * maxThrottle);
    body.applyRelativeTorque(glm::vec3(
        (controls.pitch * (1 - std::fabs(currentPitch)) + stabilizingPitch + inducedPitch) * pitchSpeed,
        (controls.yaw + inducedYaw) * yawSpeed,
        (controls.roll * rollFactor + stabilizingRoll * stabilizingRollFactor) * rollSpeed
    ));

    const bool nearWater = floats.isNear(body);
    glm::vec3 acc(0.0f);
    const glm::vec3 spin = floats.touch(body, rudders, dt, acc, glm::vec3(0.0f));
    if (nearWater){
        // there is no gravity in here, but it shouldn't jump out of the water
        const float level = floats.water.height - (body.getPos().y - Floats::KEEL);
        acc -= Y_AXIS * REngine::GRAVITY * glm::smoothstep(-0.8f, -0.1f, level) * glm::smoothstep(18.0f, 9.0f, speed);
        body.applyForce(acc * body.getMass());
        body.turnTowards(spin, floats.getContact() * (1.0f - std::exp(-7.0f * dt)) / std::max(dt, 1e-5f));
    }
    body.update(dt);
    floats.stayAfloat(body);
    floats.slideOnLand(body, rudders, dt);
}

void FlightModel::flyRealistic(RigidBody& body, Floats& floats, const Controls& controls, glm::vec3 rudders, float dt){
    using namespace REngine;
    auto approach = [dt](float rate){ return 1.0f - std::exp(-rate * dt); };

    engine = glm::clamp(engine + controls.throttle * 10.0f * THROTTLE_RATE * dt, 0.0f, 1.0f);
    surfaces += (glm::vec3(controls.pitch, controls.roll, controls.yaw) * 10.0f - surfaces) * approach(7.0f);

    const glm::quat orient = body.getOrient();
    const glm::vec3 linearVel = body.getLinearVel();
    const glm::vec3 right = orient * X_AXIS, up = orient * Y_AXIS, nose = body.getDirection();
    const float speed = std::max(glm::length(linearVel), 1.0f);
    const glm::vec3 path = linearVel / speed;
    const float pressure = (speed * speed) / (CRUISE_SPEED * CRUISE_SPEED); // 1 at cruise speed

    // --- the angles at which the air hits the wing and the side of the plane
    const float forward  = std::max(glm::dot(linearVel, nose), 1.0f);
    const float attack   = std::atan2(-glm::dot(linearVel, up), forward);
    const float sideslip = std::atan2(glm::dot(linearVel, right), forward);
    stall = glm::smoothstep(glm::radians(STALL_ANGLE), glm::radians(STALL_ANGLE + 9.0f), attack);

    // --- forces, as multiples of the mass
    float liftFactor = 1.0f + attack / glm::radians(LIFT_SLOPE);
    liftFactor = glm::clamp(glm::mix(liftFactor, 1.0f, stall), -1.0f, 3.2f);
    const float lift = glm::clamp(GRAVITY * pressure * liftFactor, -2.0f * GRAVITY, 4.0f * GRAVITY);
    const float drag = ENGINE_POWER * 0.5f * pressure * (0.8f + 0.2f * liftFactor * liftFactor + stall);

    // on the water it can stand still, then there is no direction
    const glm::vec3 across = glm::cross(right, path);
    const glm::vec3 liftDirection = glm::length(across) > 1e-3f ? glm::normalize(across) : up;

    glm::vec3 acc = nose * (engine * ENGINE_POWER)
                  + liftDirection * lift
                  - path * drag
                  - right * (sideslip * 4.0f * GRAVITY * pressure)
                  - Y_AXIS * GRAVITY;

    // --- rotation
    // a banked wing pulls the plane around the curve, the tail makes the nose follow
    const float horizontal = std::max(path.x * path.x + path.z * path.z, 0.1f);
    const float turn = glm::cross(path, acc).y / (speed * horizontal);
    glm::vec3 spin = Y_AXIS * turn - up * (sideslip * 2.5f);

    // less air over the control surfaces makes them less effective
    const float grip = glm::clamp(speed / CRUISE_SPEED, 0.3f, 1.15f) * (1.0f - 0.6f * stall);
    const float bank = body.getBank(), climb = body.getClimb();
    spin += right * (surfaces.x * glm::radians(elevatorRate) * grip);
    spin += up    * (surfaces.z * glm::radians(RUDDER_RATE) * grip);
    spin -= nose  * (surfaces.y * glm::radians(aileronRate) * grip);
    // wings that are almost level become level, any other bank is held
    const float nearlyLevel = std::exp(-std::pow(bank / glm::radians(7.0f), 2.0f)) * (1.0f - std::fabs(surfaces.y));
    spin += nose * (bank * 0.8f * nearlyLevel);

    const glm::vec3 levelRight = glm::normalize(glm::cross(nose, Y_AXIS));
    spin -= levelRight * (stall * 0.6f); // the nose drops

    // ease into the steepest allowed climb or dive
    const float climbRate = glm::cross(spin, nose).y / std::cos(climb);
    if (climbRate * climb > 0.0f){
        float room = (glm::radians(MAX_CLIMB_ANGLE) - std::fabs(climb)) / glm::radians(12.0f);
        spin += levelRight * (climbRate * (glm::clamp(room, 0.0f, 1.0f) - 1.0f));
    }

    spin = floats.touch(body, rudders, dt, acc, spin);

    body.applyForce(acc * body.getMass());
    body.turnTowards(spin, approach(7.0f) / dt);
    body.update(dt);
    floats.stayAfloat(body);
    floats.slideOnLand(body, rudders, dt);
}

void FlightModel::addSettings(Menu::Page& page){
    page.toggle("Realistic flight", &realistic);
    auto add = [&](bool forRealistic, const char* name, float* value, float from, float to, int digits){
        page.slider(name, value, from, to, digits);
        page.onlyWhen([this, forRealistic]{ return realistic == forRealistic; });
    };
    add(true, "Roll rate", &aileronRate, 20.0f, 150.0f, 0);
    add(true, "Pitch rate", &elevatorRate, 10.0f, 60.0f, 0);
    add(false, "Roll factor", &rollFactor, 0.0f, 15.0f, 1);
    add(false, "Roll stabilizer", &stabilizingRollFactor, 0.0f, 1.0f, 2);
    add(false, "Pitch speed", &pitchSpeed, 0.0f, 50.0f, 1);
    add(false, "Yaw speed", &yawSpeed, 0.0f, 50.0f, 1);
    add(false, "Roll speed", &rollSpeed, 0.0f, 50.0f, 1);
    add(false, "Most throttle", &maxThrottle, 0.0f, 5000.0f, 0);
    add(false, "Yaw of a roll", &inducedYawFactor, 0.0f, 0.5f, 2);
}
