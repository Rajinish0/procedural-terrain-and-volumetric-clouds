#include "airplane.h"
#include "waves.h"

Airplane::Airplane(const AirplaneParameters &params)
    : Model(params.modelPath),
      RigidBody(1.0f, glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), glm::mat3(1.0f)*3.0f),
      audioMgr(params.audioManager), dropPackage(false), packetSound(params.packetSound),
      engineSound(params.aircraftSound)
    {
        this->linearDamp = 0.5f;
        this->angularDamp = 0.3f;
        findParts();
        airDropModel = std::make_shared<Model>(params.airDropPath);
        applyForce(glm::vec3(0.0f, 0.0, -1.0f));
        if (audioMgr) audioMgr->play2D(params.aircraftSound, true);
    }

void Airplane::update(float dt) 
{
    if (window && crewed) updateProperties();
    if (!crewed) engine *= std::exp(-1.5f * dt);
    sinceWater += dt;
    if (realistic) flyRealistic(dt);
    else {
        // the water needs smaller steps
        const int steps = nearWater() ? (int)std::ceil(glm::clamp(dt, 0.0f, 0.25f) * 120.0f) : 1;
        for (int i = 0; i < steps; ++i) flyOriginal(dt / steps);
    }

    // after moving the plane, otherwise it would jitter on the screen
    if (camera && crewed) updateCameraFeatures(dt);

    packets.erase(std::remove_if(packets.begin(), packets.end(),
    [](const Packet& p) { return p.getPos().y < -1.0f; }),
    packets.end());

    if (dropPackage && coolDown <= 0.0f && isFloating()){ // it is handed over
        coolDown = MAX_COOL_DOWN;
        onDrop();
    }
    else if (dropPackage && coolDown <= 0.0f){
        packets.emplace_back(
            airDropModel, this->pos + glm::vec3(0.0f, -2.0f, 0.0f),
            this->linearVel
        );
        coolDown = MAX_COOL_DOWN;
        if (audioMgr) audioMgr->play2D(packetSound);

        onDrop();
    }

    for (Packet& pkt : packets)
        pkt.update(dt);
    
    if (coolDown > MIN_COOL_DOWN)
        coolDown -= dt;
    
    moveParts(dt);
    resetProperties();
}

void Airplane::flyOriginal(float dt)
{
    airborne = false;
    linearDamp = 0.5f;
    angularDamp = 0.3f;

    auto invRot = glm::inverse(orient);
    glm::vec3 localLinVel = invRot * linearVel;
    glm::vec3 localAngVel = invRot * angularVel;

    // glm::vec3 drag = -dragCoeff * glm::length2(linearVel) * linearVel;
    // applyForce(drag);

    // float angleOfAttack = std::atan2(-localLinVel.y, localLinVel.z);
    // float angleOfYaw = std::atan2(localLinVel.x, localLinVel.z);
    float speed = glm::length(localLinVel);
    glm::vec3 rightVector = orient * glm::vec3(1, 0, 0);
    float currentRoll = std::atan2(rightVector.y, std::fabs(rightVector.x));

    glm::vec3 frontVector = orient * glm::vec3(0, 0, -1);
    float currentPitch  = std::atan2(frontVector.y, glm::length(glm::vec2(frontVector.x, frontVector.z)));
    float stabilizingRoll = 0.0f;
    if (std::fabs(currentRoll) > 0.1){
        stabilizingRoll = -currentRoll * 0.1f;
    }

    float stabilizingPitch = 0.0f;
    if (std::fabs(currentPitch) > 0.1)
        stabilizingPitch = -currentPitch * 0.05f;

    applyRelativeForce(glm::vec3(0.0f, 0.0f, -1.0f) * throttle * maxThrottle);
    float inducedYaw = currentRoll * inducedYawFactor;      
    float inducedPitch = -std::fabs(roll) * .1f;
    
    applyRelativeTorque(glm::vec3(
        (pitch*(1-std::fabs(currentPitch)) + stabilizingPitch + inducedPitch) * pitchSpeed,
        (yaw + inducedYaw) * yawSpeed,      // Yaw (direct + induced)
        (roll*rollFactor+stabilizingRoll*stabilizingRollFactor) * rollSpeed                      // Roll
    ));

    if (nearWater()){
        glm::vec3 acc(0.0f);
        const glm::vec3 spin = touchWater(dt, acc, glm::vec3(0.0f));
        // there is no gravity in here, but it shouldn't jump out of the water
        const float level = water.height - (pos.y - KEEL);
        acc -= Y_AXIS * REngine::GRAVITY * glm::smoothstep(-0.8f, -0.1f, level) * glm::smoothstep(18.0f, 9.0f, speed);
        applyForce(acc * mass);
        turnTowards(spin, contact * (1.0f - std::exp(-7.0f * dt)) / std::max(dt, 1e-5f));
    }
    else contact = 0.0f;
    RigidBody::update(dt);
    stayAfloat();
}

void Airplane::flyRealistic(float dt)
{
    // drag is part of the model
    linearDamp = 1.0f;
    angularDamp = 1.0f;
    if (!airborne && isFloating()) airborne = true;
    if (!airborne){
        linearVel = getDirection() * std::max(glm::length(linearVel), REngine::CRUISE_SPEED);
        airborne = true;
    }

    // small equal steps, so the plane doesn't handle differently when the frame rate changes
    dt = glm::clamp(dt, 0.0f, 0.25f);
    int steps = (int)std::ceil(dt * 120.0f);
    for (int i = 0; i < steps; ++i)
        stepRealistic(dt / steps);
}

void Airplane::stepRealistic(float dt)
{
    using namespace REngine;
    auto approach = [dt](float rate){ return 1.0f - std::exp(-rate * dt); };

    // the keyboard sets these to +-0.1
    engine = glm::clamp(engine + throttle * 10.0f * THROTTLE_RATE * dt, 0.0f, 1.0f);
    surfaces += (glm::vec3(pitch, roll, yaw) * 10.0f - surfaces) * approach(7.0f);

    const glm::vec3 right = orient * X_AXIS, up = orient * Y_AXIS, nose = getDirection();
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
    const float bank = getBank(), climb = getClimb();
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

    if (nearWater()) spin = touchWater(dt, acc, spin);
    else contact = 0.0f;

    applyForce(acc * mass);
    turnTowards(spin, approach(7.0f) / dt);
    RigidBody::update(dt);
    stayAfloat();
}

// the torque for this change of the angular velocity, amount is per second
void Airplane::turnTowards(glm::vec3 spin, float amount){
    const glm::mat3 rot = glm::toMat3(orient);
    applyTorque(rot * glm::inverse(inverseInertiaTensor) * glm::transpose(rot) * (spin - angularVel) * amount);
}

bool Airplane::nearWater() const{
    return water.depth && std::fabs(pos.y - water.height) < 3.0f && water.depth({pos.x, pos.z}) > 0.0f;
}

bool Airplane::splashed(Splash& splash){
    if (splashes.empty()) return false;
    splash = splashes.back();
    splashes.pop_back();
    return true;
}

/*
The floats carry the plane while it is slow. The faster it gets the more it glides on top of the
water, and at the end the wings carry it.
*/
glm::vec3 Airplane::touchWater(float dt, glm::vec3& acc, glm::vec3 spin){
    const glm::vec3 nose = getDirection();
    const glm::vec2 here(pos.x, pos.z), ahead = glm::normalize(glm::vec2(nose.x, nose.z) + 1e-5f), right(-ahead.y, ahead.x);
    auto wave = [&](glm::vec2 p){ return Waves::height(p, water.time, water.waves); };
    const float front = wave(here + ahead * 1.1f), back = wave(here - ahead * 1.1f), starboard = wave(here + right * 0.6f), port = wave(here - right * 0.6f);

    const float deep = water.height + 0.25f * (front + back + starboard + port) - (pos.y - KEEL);
    contact = glm::clamp(deep / 0.08f, 0.0f, 1.0f);
    skim = glm::clamp((deep + 0.10f) / 0.16f, 0.0f, 1.0f);

    const glm::vec2 velocity(linearVel.x, linearVel.z);
    const float forwards = glm::dot(velocity, ahead), sideways = glm::dot(velocity, right), speed = std::fabs(forwards);
    const float gliding = glm::smoothstep(8.0f, 18.0f, speed);

    // the harder it comes down, the more water is thrown out during the next moments
    const float hit = contact > 0.0f ? glm::clamp(0.12f * (-linearVel.y - 0.3f), 0.0f, 1.0f) : 0.0f;
    if (contact > 0.0f && sinceWater > 0.5f) splashes.push_back({{pos.x, water.height, pos.z}, linearVel, hit, true, {}, 0.0f});
    impact = std::max(impact * std::exp(-2.2f * dt), hit);
    if (const float strength = skim * glm::smoothstep(3.0f, 15.0f, speed) * (0.6f + impact); strength > 0.01f){
        // slow floats push the water away with the bow, fast ones only touch it up to the step in the middle
        const glm::vec2 middle = here + ahead * glm::mix(0.95f, 0.10f, gliding);
        for (float side : {-1.0f, 1.0f})
            for (float edge : {-1.0f, 1.0f}){
                const glm::vec2 p = middle + right * (0.5f * side + 0.14f * edge), out = right * edge;
                splashes.push_back({{p.x, water.height + 0.03f, p.y}, linearVel, strength * (edge == side ? 1.0f : 0.35f), false, {out.x, 0.0f, out.y}, dt});
            }
    }
    if (splashes.size() > 64) splashes.erase(splashes.begin(), splashes.end() - 64);
    if (contact <= 0.0f) return spin;
    sinceWater = 0.0f;

    // --- up and down
    acc.y += REngine::GRAVITY * deep / DRAFT * (1.0f + gliding) + 300.0f * std::max(deep - 0.25f, 0.0f);
    acc.y -= linearVel.y * (linearVel.y < 0.0f ? 14.0f : 8.0f) * contact;

    // --- the floats only want to go forwards
    const glm::vec2 drag = ahead * (forwards * glm::mix(0.30f, 0.10f, gliding)) + right * (sideways * 2.5f);
    acc -= glm::vec3(drag.x, 0.0f, drag.y) * contact;

    // --- A and D move the small rudders in the water, the wings can't bank here
    const float steering = glm::clamp(deflection.y + deflection.z, -1.0f, 1.0f);
    const float turn = steering * glm::radians(38.0f) * glm::clamp(0.35f + speed / 8.0f, 0.0f, 1.0f) * glm::mix(1.0f, 0.4f, gliding);
    const float elevator = deflection.x * glm::smoothstep(4.0f, 16.0f, speed);
    const float wantedPitch = std::max((front - back) / 2.2f * (1.0f - gliding) + 0.02f + 0.05f * gliding
                                       + 0.07f * glm::smoothstep(3.0f, 8.0f, speed) * glm::smoothstep(16.0f, 9.0f, speed) + elevator * 0.13f, -0.03f);
    const float wantedBank = (starboard - port) / 1.2f * (1.0f - gliding) - 0.004f * turn * speed;
    const glm::vec3 onWater = glm::normalize(glm::cross(nose, Y_AXIS)) * ((wantedPitch - getClimb()) * 4.0f)
                            - nose * ((wantedBank - getBank()) * 5.0f) + Y_AXIS * turn;
    return glm::mix(spin, onWater, contact);
}

// never far below the surface, and not onto the land, through piers or through boats
void Airplane::stayAfloat(){
    if (contact <= 0.0f) return;
    const float lowest = water.height + KEEL - 0.40f;
    if (pos.y < lowest){
        pos.y += std::min(lowest - pos.y, 0.25f);
        linearVel.y = std::max(linearVel.y, 0.0f);
    }

    const glm::vec3 nose = getDirection();
    const glm::vec2 ahead = glm::normalize(glm::vec2(nose.x, nose.z) + 1e-5f), right(-ahead.y, ahead.x);
    auto pushBack = [&](glm::vec2 normal, float depth){
        pos.x += normal.x * depth;
        pos.z += normal.y * depth;
        const float into = linearVel.x * normal.x + linearVel.z * normal.y;
        if (into < 0.0f) linearVel -= glm::vec3(normal.x, 0.0f, normal.y) * into;
    };
    const glm::vec2 points[] = {{0.5f, 1.4f}, {-0.5f, 1.4f}, {0.5f, -0.9f}, {-0.5f, -0.9f}, {2.4f, 0.45f}, {-2.4f, 0.45f}, {1.3f, 0.45f}, {-1.3f, 0.45f}, {0.0f, 0.3f}};
    for (int i = 0; i < 9; ++i){
        const glm::vec2 offset = right * points[i].x + ahead * points[i].y;
        if (i < 4){ // the wings can be above the beach
            const glm::vec2 p = glm::vec2(pos.x, pos.z) + offset;
            const float missing = DRAFT + 0.12f - water.depth(p), r = 1.0f;
            if (missing > 0.0f){
                const glm::vec2 deeper = glm::vec2(water.depth(p + glm::vec2(r, 0.0f)) - water.depth(p - glm::vec2(r, 0.0f)),
                                                   water.depth(p + glm::vec2(0.0f, r)) - water.depth(p - glm::vec2(0.0f, r))) / (2.0f * r);
                const float slope = glm::length(deeper);
                if (slope > 1e-4f) pushBack(deeper / slope, std::min(missing / std::max(slope, 0.2f), 0.5f));
            }
        }
        for (const Boat::Obstacle& o : water.obstacles){
            const glm::vec2 p = glm::vec2(pos.x, pos.z) + offset, line = o.b - o.a;
            const float t = glm::clamp(glm::dot(p - o.a, line) / std::max(glm::dot(line, line), 1e-4f), 0.0f, 1.0f);
            const glm::vec2 away = p - (o.a + line * t);
            const float distance = glm::length(away), closest = o.radius + 0.35f;
            if (distance < closest && distance > 1e-4f) pushBack(away / distance, std::min(closest - distance, 0.5f));
        }
    }
}

float Airplane::getBank() const{
    glm::vec3 right = orient * X_AXIS, up = orient * Y_AXIS;
    return std::atan2(right.y, up.y);
}

float Airplane::getClimb() const{
    return std::asin(glm::clamp(getDirection().y, -1.0f, 1.0f));
}

void Airplane::steer(float pitch, float roll, float yaw, float throttle){
    this->pitch    = pitch    * 0.1f;
    this->roll     = roll     * 0.1f;
    this->yaw      = yaw      * 0.1f;
    this->throttle = throttle * 0.1f;
}

// The model looks towards -X, +Y is up and +Z is on its left.
// Names are French: helice = propeller, bol = its spinner, direction = rudder, profondeur = elevator
void Airplane::findParts(){
    const std::pair<const char*, Part::Type> names[] = {
        {"helice", Part::PROPELLER}, {"bol", Part::PROPELLER},
        {"direction", Part::RUDDER},
        {"profondeur", Part::ELEVATOR}, {"trimprof", Part::ELEVATOR},
        {"flaperonG", Part::LEFT_FLAPERON}, {"flaperonD", Part::RIGHT_FLAPERON}
    };

    // the hinge goes along the front edge, from the foremost point at one end to that at the other
    auto hinge = [](const Mesh& mesh, int along){
        float low = 1e9f, high = -1e9f;
        for (const Vertex& v : mesh.verticies){
            low  = std::min(low,  v.position[along]);
            high = std::max(high, v.position[along]);
        }
        float margin = (high - low) * 0.1f;
        glm::vec3 a(1e9f), b(1e9f);
        for (const Vertex& v : mesh.verticies){
            if (v.position[along] < low  + margin && v.position.x < a.x) a = v.position;
            if (v.position[along] > high - margin && v.position.x < b.x) b = v.position;
        }
        return std::make_pair(a, glm::normalize(b - a));
    };

    glm::vec3 center(0.0f), elevatorPivot(0.0f), elevatorAxis = Z_AXIS;
    for (size_t i = 0; i < meshes.size(); ++i){
        for (auto& [name, type] : names){
            if (meshNames[i].rfind(std::string(name) + "_", 0) != 0) continue;
            Part part{type, i, glm::vec3(0.0f), X_AXIS};
            if (type != Part::PROPELLER)
                std::tie(part.pivot, part.axis) = hinge(meshes[i], type == Part::RUDDER ? 1 : 2);
            else if (std::string(name) == "bol"){
                // the tip of the spinner is exactly on the axis of the propeller
                center = meshes[i].verticies.front().position;
                for (const Vertex& v : meshes[i].verticies)
                    if (v.position.x < center.x) center = v.position;
            }
            if (std::string(name) == "profondeur"){
                elevatorPivot = part.pivot;
                elevatorAxis  = part.axis;
            }
            parts.push_back(part);
        }
    }
    // roue = wheel, cache = its cover, axe = what holds it. Floats take their place
    for (const std::string& name : meshNames){
        bool wheel = false;
        for (const char* start : {"roue", "cache", "intcache", "axe"}) wheel = wheel || name.rfind(start, 0) == 0;
        hidden.push_back(wheel);
    }
    for (Part& part : parts){
        if (part.type == Part::PROPELLER) part.pivot = center;
        if (part.type == Part::ELEVATOR){ // the trim tab is attached to the elevator
            part.pivot = elevatorPivot;
            part.axis  = elevatorAxis;
        }
    }
}

void Airplane::moveParts(float dt){
    // the keyboard sets the inputs to +-0.1
    deflection += (glm::vec3(pitch, roll, yaw) * 10.0f - deflection) * (1.0f - std::exp(-9.0f * dt));

    // Slower than a real one, that would just be a transparent disc
    float power = realistic ? engine : 0.5f + throttle * 5.0f;
    float wanted = crewed ? glm::two_pi<float>() * glm::mix(2.5f, 7.0f, power) : 0.0f;
    propellerSpeed += (wanted - propellerSpeed) * (1.0f - std::exp(-3.0f * dt));
    // more than half of the way to the next blade would look like turning backwards
    float step = std::min(propellerSpeed * dt, glm::radians(50.0f));
    propellerAngle = std::fmod(propellerAngle + step, glm::two_pi<float>());
    propellerBlur = step * 0.6f;
    ++frame;
}

glm::mat4 Airplane::partTransform(const Part& part, float propellerOffset) const{
    float angle = 0.0f;
    switch (part.type){
        case Part::ELEVATOR:       angle =  deflection.x * glm::radians(22.0f); break;
        case Part::LEFT_FLAPERON:  angle =  deflection.y * glm::radians(18.0f); break;
        case Part::RIGHT_FLAPERON: angle = -deflection.y * glm::radians(18.0f); break;
        case Part::RUDDER:         angle = -deflection.z * glm::radians(24.0f); break;
        case Part::PROPELLER:      angle = propellerAngle + propellerOffset; break;
    }
    glm::mat4 m = glm::translate(glm::mat4(1.0f), part.pivot);
    m = glm::rotate(m, angle, part.axis);
    return glm::translate(m, -part.pivot);
}

glm::mat4 Airplane::getPartTransform(const std::string& name) const{
    for (const Part& part : parts)
        if (meshNames[part.mesh].rfind(name + "_", 0) == 0)
            return partTransform(part);
    return glm::mat4(1.0f);
}

void Airplane::draw(Shader& shader) {
    drawModel(shader);
    for (Packet& pkt : packets)
        pkt.draw(shader);
}

void Airplane::drawCrate(Shader& shader, const glm::mat4& matrix) const{
    shader.setMatrix("model", glm::scale(matrix, glm::vec3(0.5f)));
    for (size_t i = 0; i < airDropModel->meshes.size(); ++i)
        if (airDropModel->meshNames[i].find("CarePackage") != std::string::npos)
            airDropModel->meshes[i].draw(shader);
}

glm::mat4 Airplane::modelMatrix() const{
    glm::mat4 rot = glm::toMat4(orient);
    glm::mat4 trans = glm::translate(glm::mat4(1.0f), pos);
    glm::mat4 localRot = glm::rotate(glm::mat4(1.0f), glm::radians(-90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 localScale = glm::scale(glm::mat4(1.0f), glm::vec3(0.5f));
    return trans * rot * localRot * localScale;
}

void Airplane::addLights(Lighting& lighting) const{
    const float on = glm::smoothstep(0.35f, 0.75f, lighting.night);
    const glm::mat4 model = modelMatrix();
    auto place = [&model](glm::vec3 p){ return glm::vec3(model * glm::vec4(p, 1.0f)); };

    // the strobe flashes twice in a row
    float t = std::fmod(lighting.time, 1.4f);
    float strobe = (t < 0.06f || (t > 0.18f && t < 0.24f)) ? 1.0f : 0.0f;

    // red is always on the left and green on the right, so others can see where it is going
    lighting.lampPos[0]   = place({-1.52f, 0.555f,  5.07f});
    lighting.lampColor[0] = on * glm::vec3(1.0f, 0.06f, 0.03f);
    lighting.lampPos[1]   = place({-1.52f, 0.555f, -5.07f});
    lighting.lampColor[1] = on * glm::vec3(0.04f, 1.0f, 0.22f);
    lighting.lampPos[2]   = place({ 2.75f, 1.26f,   0.0f});
    lighting.lampColor[2] = on * strobe * glm::vec3(2.4f, 2.5f, 2.8f);

    lighting.beamPos = place({-3.2f, -0.35f, 0.0f});
    lighting.beamDir = glm::normalize(orient * glm::vec3(0.0f, -0.16f, -1.0f));
    lighting.beamStrength = landingLight ? 5.0f * on : 0.0f;
}

void Airplane::createFloats(){
    using V = glm::vec3;
    constexpr float P = ShapeMesh::PAINT;
    const V white(0.60f, 0.62f, 0.62f), yellow(0.94f, 0.47f, 0.005f), grey(0.10f, 0.105f, 0.11f), metal(0.42f, 0.43f, 0.44f), black(0.015f);
    const float FRONT = -3.10f, LENGTH = 5.0f, STEP = 0.54f;

    // t goes from the bow to the stern
    auto x = [&](float t){ return FRONT + LENGTH * t; };
    auto wide = [](float t){
        const float bow = std::min(t / 0.30f, 1.0f);
        return 0.32f * std::sqrt(std::max(1.0f - (1.0f - bow) * (1.0f - bow), 0.02f)) * (1.0f - 0.62f * std::pow(std::max(t - 0.45f, 0.0f) / 0.55f, 1.6f));
    };
    auto deck = [](float t){ return -1.14f - 0.10f * std::pow(std::max(0.25f - t, 0.0f) / 0.25f, 2.0f) - 0.03f * t; };
    auto keel = [](float t, bool aft){
        if (aft) return -1.63f + 0.34f * std::pow((t - 0.54f) / 0.46f, 1.2f);
        return -1.72f + 0.40f * std::pow(std::max(0.32f - t, 0.0f) / 0.32f, 2.4f);
    };
    auto chine = [&](float t, bool aft){ return glm::mix(keel(t, aft), deck(t), t < 0.32f ? 0.26f + 0.30f * (0.32f - t) / 0.32f : 0.26f); };

    for (float side : {-1.0f, 1.0f}){
        const float middle = 1.0f * side;
        auto strip = [&](float t0, float t1, auto from, auto to, V color, V outside){
            auto at = [&](float u, float v){ const float t = glm::mix(t0, t1, u); return glm::mix(from(t), to(t), v); };
            const V n = glm::cross(at(0.51f, 0.5f) - at(0.49f, 0.5f), at(0.5f, 0.51f) - at(0.5f, 0.49f));
            const bool turned = glm::dot(n, outside) < 0.0f;
            floats.surface(14, 2, [&](float u, float v){ return at(u, turned ? 1.0f - v : v); }, [&](float, float){ return color; }, P);
        };
        for (bool aft : {false, true}){
            const float t0 = aft ? STEP : 0.0f, t1 = aft ? 1.0f : STEP;
            for (float s : {-1.0f, 1.0f}){
                auto bottom = [&](float t){ return V(x(t), keel(t, aft), middle); };
                auto corner = [&](float t){ return V(x(t), chine(t, aft), middle + s * wide(t) * 0.94f); };
                auto line = [&](float t){ return V(x(t), glm::mix(chine(t, aft), deck(t) - 0.05f, 0.45f), middle + s * wide(t) * 0.98f); };
                auto edge = [&](float t){ return V(x(t), deck(t) - 0.05f, middle + s * wide(t)); };
                auto top = [&](float t){ return V(x(t), deck(t), middle + s * wide(t) * 0.72f); };
                auto center = [&](float t){ return V(x(t), deck(t) + 0.012f, middle); };
                strip(t0, t1, bottom, corner, white, {0.0f, -1.0f, 0.3f * s});
                strip(t0, t1, corner, line, white, {0.0f, 0.0f, s});
                strip(t0, t1, line, edge, yellow, {0.0f, 0.0f, s});
                strip(t0, t1, edge, top, yellow, {0.0f, 1.0f, 0.5f * s});
                strip(t0, t1, top, center, grey, {0.0f, 1.0f, 0.0f});
                // the step, where the water comes off
                if (!aft){
                    const V a = bottom(STEP), b = corner(STEP), c(a.x, keel(STEP, true), middle), d(b.x, chine(STEP, true), b.z);
                    if (s > 0.0f) floats.quad(a, b, d, c, white, P); else floats.quad(c, d, b, a, white, P);
                }
                else {
                    const V a = bottom(1.0f), b = corner(1.0f), c = edge(1.0f), d(a.x, c.y, middle), e = top(1.0f), f = center(1.0f);
                    for (auto [p, q, r, o] : {std::make_tuple(a, b, c, d), std::make_tuple(d, c, e, f)})
                        if (s > 0.0f) floats.quad(o, r, q, p, white, P); else floats.quad(p, q, r, o, white, P);
                }
            }
        }
        floats.ball({FRONT + 0.03f, -1.27f, middle}, 0.075f, black, P); // bumper

        // --- struts to the fuselage, with wires and a step to climb in
        const V front(-2.00f, -0.60f, 0.34f * side), rear(-0.72f, -0.60f, 0.40f * side), a(-2.00f, -1.15f, middle), b(-0.62f, -1.15f, middle);
        floats.tube(front, a, 0.038f, 0.038f, metal, P);
        floats.tube(rear, b, 0.038f, 0.038f, metal, P);
        floats.tube(front + V(0.05f, 0.0f, 0.0f), b, 0.022f, 0.022f, metal, P);
        floats.box({-1.55f, -0.905f, 0.62f * side - 0.10f}, {-1.05f, -0.885f, 0.62f * side + 0.10f}, grey, P);
        for (float where : {-2.00f, -0.62f}) floats.ball({where, -1.15f, middle}, 0.055f, metal, P);
        for (float where : {-2.55f, 0.75f}){ // cleats
            floats.tube({where, -1.16f, middle}, {where, -1.08f, middle}, 0.018f, 0.018f, metal, P, 6);
            floats.tube({where - 0.07f, -1.08f, middle}, {where + 0.07f, -1.08f, middle}, 0.016f, 0.016f, metal, P, 6);
        }
    }
    for (float where : {-2.00f, -0.62f}) floats.tube({where, -1.17f, -1.0f}, {where, -1.17f, 1.0f}, 0.034f, 0.034f, metal, P);
    floats.tube({-2.0f, -1.17f, -1.0f}, {-0.62f, -1.17f, 1.0f}, 0.010f, 0.010f, metal, P, 5);
    floats.tube({-2.0f, -1.17f, 1.0f}, {-0.62f, -1.17f, -1.0f}, 0.010f, 0.010f, metal, P, 5);
    floats.upload();

    waterRudder.box({0.0f, -0.34f, -0.012f}, {0.20f, 0.04f, 0.012f}, metal, P);
    waterRudder.tube({0.0f, -0.10f, 0.0f}, {0.0f, 0.09f, 0.0f}, 0.022f, 0.022f, grey, P, 6);
    waterRudder.upload();
}

void Airplane::drawFloats(Shader& shader, const glm::mat4& base){
    if (!floats.isReady()) createFloats();
    shader.setBool("painted", true);
    shader.setMatrix("model", base);
    floats.draw();
    const float steering = glm::clamp(deflection.y + deflection.z, -1.0f, 1.0f);
    for (float side : {-1.0f, 1.0f}){
        glm::mat4 m = glm::translate(base, {1.92f, -1.24f, side});
        shader.setMatrix("model", glm::rotate(m, -steering * glm::radians(28.0f), Y_AXIS));
        waterRudder.draw();
    }
    shader.setBool("painted", false);
    shader.setMatrix("model", base);
}

void Airplane::drawModel(Shader& shader) {
    const glm::mat4 base = modelMatrix();
    shader.use();
    shader.setMatrix("model", base);
    drawFloats(shader, base);

    size_t next = 0; // parts are in the same order as the meshes
    for (size_t i = 0; i < meshes.size(); ++i){
        if (hidden[i]) continue;
        if (next == parts.size() || parts[next].mesh != i){
            meshes[i].draw(shader);
            continue;
        }
        const Part& part = parts[next++];
        if (part.type == Part::PROPELLER){
            const int steps = 12;
            shader.setInt("blurSteps", steps);
            shader.setFloat("blurSeed", (float)(frame % 64));
            for (int k = 0; k < steps; ++k){
                shader.setInt("blurStep", k);
                shader.setMatrix("model", base * partTransform(part, -propellerBlur * k / steps));
                meshes[i].draw(shader);
            }
            shader.setInt("blurSteps", 1);
        }
        else {
            shader.setMatrix("model", base * partTransform(part));
            meshes[i].draw(shader);
        }
        shader.setMatrix("model", base);
    }
}

void Airplane::setHeading(float degrees){
    orient = glm::angleAxis(glm::radians(-degrees), Y_AXIS);
    chase.reset();
}

void Airplane::mount(Camera *camera){
    this->camera = camera;
}

void Airplane::attach(Window *window){
    this->window = window;
}

void Airplane::lookAround(float yaw, float pitch){
    chase.lookAround(glm::radians(yaw), glm::radians(pitch));
}

void Airplane::placeCamera(){
    chase.reset();
    if (camera) updateCameraFeatures(0.0f);
}

void Airplane::setEngineSound(float volume, float pitch){
    if (audioMgr) audioMgr->setLoop(engineSound, volume, pitch);
}

// see ChaseCamera
void Airplane::updateCameraFeatures(float dt) {
    const glm::vec3 nose = getDirection();
    const float speed = glm::length(linearVel);
    GLFWwindow* keys = window ? window->window : nullptr;
    // from a bit higher on the water, the waves would hide most of it
    cameraDown += ((isFloating() ? glm::smoothstep(26.0f, 8.0f, speed) : 0.0f) - cameraDown) * (1.0f - std::exp(-1.2f * dt));
    // doesn't tilt quite as much as the plane
    chase.follow(*camera, keys, this->pos + Y_AXIS * REngine::CAMERA_HEIGHT,
                 std::atan2(nose.z, nose.x), getClimb() * 0.85f * (1.0f - cameraDown) - glm::radians(9.0f) * cameraDown, cameraDistance,
                 glm::clamp((speed - REngine::CRUISE_SPEED) * 0.1f, -1.0f, 4.0f), cameraFollow, dt);

    // look at the plane from the front while C is held
    if (keys && glfwGetKey(keys, GLFW_KEY_C) == GLFW_PRESS){
        glm::vec3 ahead = glm::normalize(glm::vec3(nose.x, 0.0f, nose.z));
        ChaseCamera::lookFrom(*camera, this->pos, ahead * 3.8f - glm::cross(ahead, Y_AXIS) * 2.4f + Y_AXIS * 0.8f);
    }

    // not below the water, and not in the beach behind the plane
    if (!water.depth) return;
    const float depth = water.depth({camera->position.x, camera->position.z});
    if (depth > 0.0f) camera->position.y = std::max(camera->position.y, water.height + 0.8f);
    else if (isFloating()) camera->position.y = std::max(camera->position.y, water.height - depth + 0.8f);
}


void Airplane::addConfigParamsToImgui(){
    ImGui::Checkbox("Realistic Flight", &realistic);
    ImGui::Checkbox("Landing Light", &landingLight);
    ImGui::SliderFloat("Camera Follow", &cameraFollow, 1.0f, 15.0f);
    ImGui::SliderFloat("Camera Distance", &cameraDistance, 5.0f, 25.0f);
    if (realistic){
        ImGui::SliderFloat("Roll Rate", &aileronRate, 20.0f, 150.0f);
        ImGui::SliderFloat("Pitch Rate", &elevatorRate, 10.0f, 60.0f);
        return;
    }
    ImGui::SliderFloat("rollFactor", &rollFactor, 0.0f, 15.0f);
    ImGui::SliderFloat("stabilizingRollFactor", &stabilizingRollFactor, 0.0f, 1.0f);
    ImGui::SliderFloat("pitchSpeed", &pitchSpeed, 0.0f, 50.0f);
    ImGui::SliderFloat("yawSpeed", &yawSpeed, 0.0f, 50.0f);
    ImGui::SliderFloat("rollSpeed", &rollSpeed, 0.0f, 50.0f);
    ImGui::SliderFloat("maxThrottle", &maxThrottle, 0.0f, 5000.0f);
    ImGui::SliderFloat("inducedYawFactor", &inducedYawFactor, 0.0f, 0.5f);   
    ImGui::SliderFloat("Drag Coefficient", &dragCoeff, 0.0f, 10.0f);
}

void Airplane::updateProperties(){
    if (glfwGetKey(window->window, GLFW_KEY_W) == GLFW_PRESS)
        throttle = 0.1;
    if (glfwGetKey(window->window, GLFW_KEY_S) == GLFW_PRESS)
        throttle = -0.1;
    if (glfwGetKey(window->window, GLFW_KEY_A) == GLFW_PRESS || 
        glfwGetKey(window->window, GLFW_KEY_LEFT) == GLFW_PRESS)
        roll = 0.1f;
    if (glfwGetKey(window->window, GLFW_KEY_D) == GLFW_PRESS || 
        glfwGetKey(window->window, GLFW_KEY_RIGHT) == GLFW_PRESS)
        roll = -0.1f;        
    if (glfwGetKey(window->window, GLFW_KEY_E) == GLFW_PRESS)
        yaw = -0.1f;
    if (glfwGetKey(window->window, GLFW_KEY_Q) == GLFW_PRESS)
        yaw =  0.1f;
    if (glfwGetKey(window->window, GLFW_KEY_UP) == GLFW_PRESS)
        pitch = -0.1f;
    if (glfwGetKey(window->window, GLFW_KEY_DOWN) == GLFW_PRESS)
        pitch = 0.1f;
    if (glfwGetKey(window->window, GLFW_KEY_SPACE) == GLFW_PRESS)
        dropPackage = true;

    bool pressed = glfwGetKey(window->window, GLFW_KEY_L) == GLFW_PRESS;
    if (pressed && !lightKeyDown) landingLight = !landingLight;
    lightKeyDown = pressed;
}

void Airplane::resetProperties(){
    throttle = 0.0f;
    roll     = 0.0f;
    pitch    = 0.0f;
    yaw      = 0.0f;
    dropPackage = false;
}

void Airplane::bindOnDrop(std::function<void()> func){
    onDrop = func;
}

const std::vector<Packet> &Airplane::getPackets() 
{
    return packets;
}
