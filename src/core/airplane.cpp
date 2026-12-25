#include "airplane.h"

Airplane::Airplane(const AirplaneParameters &params)
    : Model(params.modelPath),
      RigidBody(1.0f, glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), glm::mat3(1.0f)*3.0f),
      audioMgr(params.audioManager), dropPackage(false), packetSound(params.packetSound)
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
    if (window) updateProperties();
    if (realistic) flyRealistic(dt);
    else flyOriginal(dt);

    // after moving the plane, otherwise it would jitter on the screen
    if (camera) updateCameraFeatures(dt);

    packets.erase(std::remove_if(packets.begin(), packets.end(),
    [](const Packet& p) { return p.getPos().y < -1.0f; }),
    packets.end());

    if (dropPackage && coolDown <= 0.0f){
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

    RigidBody::update(dt);
}

void Airplane::flyRealistic(float dt)
{
    // drag is part of the model
    linearDamp = 1.0f;
    angularDamp = 1.0f;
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

    glm::vec3 acc = nose * (engine * ENGINE_POWER)
                  + glm::normalize(glm::cross(right, path)) * lift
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

    applyForce(acc * mass);
    const glm::mat3 rot = glm::toMat3(orient);
    applyTorque(rot * glm::inverse(inverseInertiaTensor) * glm::transpose(rot)
                * (spin - angularVel) * (approach(7.0f) / dt));
    RigidBody::update(dt);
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
    float wanted = glm::two_pi<float>() * glm::mix(2.5f, 7.0f, power);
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

void Airplane::drawModel(Shader& shader) {
    const glm::mat4 base = modelMatrix();
    shader.use();
    shader.setMatrix("model", base);

    size_t next = 0; // parts are in the same order as the meshes
    for (size_t i = 0; i < meshes.size(); ++i){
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
    cameraPlaced = false;
}

void Airplane::mount(Camera *camera){
    this->camera = camera;
}

void Airplane::attach(Window *window){
    this->window = window;
}

void Airplane::lookAround(float yaw, float pitch){
    const float limit = glm::radians(REngine::CAMERA_MAX_PITCH);
    lookYaw = std::remainder(lookYaw + glm::radians(yaw), glm::two_pi<float>());
    lookPitch = glm::clamp(cameraPitch + lookPitch + glm::radians(pitch), -limit, limit) - cameraPitch;
    sinceLook = 0.0f;
}

void Airplane::readMouse(){
    bool pressed = glfwGetMouseButton(window->window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
    double x, y;
    if (pressed && !dragging){
        if (ImGui::GetCurrentContext() && ImGui::GetIO().WantCaptureMouse) return;
        // hidden and not stopped by the edge of the screen
        glfwSetInputMode(window->window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
        glfwGetCursorPos(window->window, &dragX, &dragY);
    }
    else if (!pressed && dragging)
        glfwSetInputMode(window->window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    dragging = pressed;

    if (dragging){
        glfwGetCursorPos(window->window, &x, &y);
        lookAround((float)(x - dragX) * REngine::MOUSE_LOOK_SPEED,
                   (float)(dragY - y) * REngine::MOUSE_LOOK_SPEED);
        dragX = x;
        dragY = y;
    }
}

/*
Swings behind the plane with some delay, so that you see it turn and climb, and keeps the horizon
level. Only the angles are smoothed: the plane itself always stays at the same place on the screen.
*/
void Airplane::updateCameraFeatures(float dt) {
    const glm::vec3 nose = getDirection();
    const float speed = glm::length(linearVel);
    const float noseYaw = std::atan2(nose.z, nose.x);
    const float limit = glm::radians(REngine::CAMERA_MAX_PITCH);
    // doesn't tilt quite as much as the plane
    const float wantedPitch = getClimb() * 0.85f;
    const float wantedPull = glm::clamp((speed - REngine::CRUISE_SPEED) * 0.1f, -1.0f, 4.0f);

    if (!cameraPlaced){
        cameraYaw = noseYaw;
        cameraPitch = wantedPitch;
        cameraPull = wantedPull;
        cameraPlaced = true;
    }
    auto approach = [dt](float rate){ return 1.0f - std::exp(-rate * dt); };
    cameraYaw   += std::remainder(noseYaw - cameraYaw, glm::two_pi<float>()) * approach(cameraFollow);
    cameraPitch += (wantedPitch - cameraPitch) * approach(cameraFollow);
    cameraPull  += (wantedPull - cameraPull) * approach(1.5f);

    if (window) readMouse();
    sinceLook += dt;
    if (!dragging && sinceLook > REngine::CAMERA_RETURN_TIME){
        // starts slowly
        float rate = 2.5f * glm::smoothstep(0.0f, 1.0f, sinceLook - REngine::CAMERA_RETURN_TIME);
        lookYaw   -= lookYaw * approach(rate);
        lookPitch -= lookPitch * approach(rate);
    }

    camera->setYaw(glm::degrees(cameraYaw + lookYaw));
    camera->setPitch(glm::degrees(glm::clamp(cameraPitch + lookPitch, -limit, limit)));
    camera->updateDirection();
    camera->position = this->pos + Y_AXIS * REngine::CAMERA_HEIGHT
                     - camera->direction * (cameraDistance + cameraPull);

    // look at the plane from the front while C is held
    if (window && glfwGetKey(window->window, GLFW_KEY_C) == GLFW_PRESS){
        glm::vec3 ahead = getDirection();
        ahead = glm::normalize(glm::vec3(ahead.x, 0.0f, ahead.z));
        glm::vec3 offset = ahead * 3.8f - glm::cross(ahead, Y_AXIS) * 2.4f + Y_AXIS * 0.8f;
        glm::vec3 toPlane = -glm::normalize(offset);
        camera->position = this->pos + offset;
        camera->setYaw(glm::degrees(std::atan2(toPlane.z, toPlane.x)));
        camera->setPitch(glm::degrees(std::asin(toPlane.y)));
        camera->updateDirection();
    }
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
