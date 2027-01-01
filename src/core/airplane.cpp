#include "airplane.h"

Airplane::Airplane(const AirplaneParameters &params)
    : RigidBody(1.0f, glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), glm::mat3(1.0f)*3.0f),
      model(params.modelPath), airDropModel(std::make_shared<Model>(params.airDropPath)),
      audioMgr(params.audioManager), packetSound(params.packetSound), engineSound(params.aircraftSound)
    {
        applyForce(glm::vec3(0.0f, 0.0, -1.0f));
    }

void Airplane::update(float dt)
{
    if (window && crewed) readKeys();
    if (!crewed) flight.shutDown(dt);
    floats.update(dt);
    flight.update(*this, floats, controls, model.getRudders(), dt);

    // after moving the plane, otherwise it would jitter on the screen
    if (camera && crewed) updateCamera(dt);

    updatePackets(dt);
    // the keyboard sets the controls to +-0.1
    model.update(dt, glm::vec3(controls.pitch, controls.roll, controls.yaw) * 10.0f, flight.getPower(controls), crewed);
    controls = {};
    dropPackage = false;
}

void Airplane::updatePackets(float dt)
{
    packets.erase(std::remove_if(packets.begin(), packets.end(),
        [](const Packet& p) { return p.getPos().y < -1.0f; }), packets.end());

    if (dropPackage && coolDown <= 0.0f){
        coolDown = MAX_COOL_DOWN;
        if (!isFloating()){ // otherwise it is handed over
            packets.emplace_back(airDropModel, pos + glm::vec3(0.0f, -3.0f, 0.0f), linearVel);
            if (audioMgr) audioMgr->play2D(packetSound);
        }
        onDrop();
    }

    for (Packet& pkt : packets)
        pkt.update(dt);

    if (coolDown > MIN_COOL_DOWN)
        coolDown -= dt;
}

void Airplane::steer(float pitch, float roll, float yaw, float throttle){
    controls = {pitch * 0.1f, roll * 0.1f, yaw * 0.1f, throttle * 0.1f};
}

void Airplane::readKeys(){
    auto pressed = [this](int key){ return glfwGetKey(window->window, key) == GLFW_PRESS; };
    if (pressed(GLFW_KEY_W)) controls.throttle =  0.1f;
    if (pressed(GLFW_KEY_S)) controls.throttle = -0.1f;
    if (pressed(GLFW_KEY_A) || pressed(GLFW_KEY_LEFT))  controls.roll =  0.1f;
    if (pressed(GLFW_KEY_D) || pressed(GLFW_KEY_RIGHT)) controls.roll = -0.1f;
    if (pressed(GLFW_KEY_E)) controls.yaw = -0.1f;
    if (pressed(GLFW_KEY_Q)) controls.yaw =  0.1f;
    if (pressed(GLFW_KEY_UP))   controls.pitch = -0.1f;
    if (pressed(GLFW_KEY_DOWN)) controls.pitch =  0.1f;
    if (pressed(GLFW_KEY_SPACE)) dropPackage = true;

    const bool light = pressed(GLFW_KEY_L);
    if (light && !lightKeyDown) landingLight = !landingLight;
    lightKeyDown = light;
}

void Airplane::draw(Shader& shader) {
    drawModel(shader);
    for (Packet& pkt : packets)
        pkt.draw(shader);
}

void Airplane::drawModel(Shader& shader) {
    model.draw(shader, AirplaneModel::matrix(pos, orient));
}

void Airplane::drawCrate(Shader& shader, const glm::mat4& matrix) const{
    shader.setMatrix("model", glm::scale(matrix, glm::vec3(0.5f)));
    for (size_t i = 0; i < airDropModel->meshes.size(); ++i)
        if (airDropModel->meshNames[i].find("CarePackage") != std::string::npos)
            airDropModel->meshes[i].draw(shader);
}

void Airplane::addLights(Lighting& lighting) const{
    AirplaneModel::addLights(lighting, pos, orient, landingLight);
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
    if (camera) updateCamera(0.0f);
}

// see ChaseCamera
void Airplane::updateCamera(float dt){
    const glm::vec3 nose = getDirection();
    const float speed = glm::length(linearVel);
    GLFWwindow* keys = window ? window->window : nullptr;
    // from a bit higher on the water, the waves would hide most of it
    cameraDown += ((isFloating() ? glm::smoothstep(26.0f, 8.0f, speed) : 0.0f) - cameraDown) * (1.0f - std::exp(-1.2f * dt));
    chase.returns = glm::smoothstep(1.0f, 6.0f, speed);
    // doesn't tilt quite as much as the plane
    chase.follow(*camera, keys, this->pos + Y_AXIS * REngine::CAMERA_HEIGHT,
                 std::atan2(nose.z, nose.x), getClimb() * 0.85f * (1.0f - cameraDown) - glm::radians(9.0f) * cameraDown, cameraDistance,
                 glm::clamp((speed - REngine::CRUISE_SPEED) * 0.14f, -1.5f, 5.5f), cameraFollow, dt);

    // look at the plane from the front while C is held
    if (keys && glfwGetKey(keys, GLFW_KEY_C) == GLFW_PRESS){
        glm::vec3 ahead = glm::normalize(glm::vec3(nose.x, 0.0f, nose.z));
        ChaseCamera::lookFrom(*camera, this->pos, ahead * 7.6f - glm::cross(ahead, Y_AXIS) * 4.8f + Y_AXIS * 1.6f);
    }

    // not below the water, and not in the beach behind the plane
    if (!floats.water.depth) return;
    const float depth = floats.water.depth({camera->position.x, camera->position.z});
    if (depth > 0.0f) camera->position.y = std::max(camera->position.y, floats.water.height + 0.8f);
    else camera->position.y = std::max(camera->position.y, floats.water.height - depth + 0.8f);
}

void Airplane::setEngineSound(float volume, float pitch){
    if (!audioMgr || (!enginePlaying && volume <= 0.0f)) return; // silent until somebody needs it
    if (!enginePlaying) audioMgr->play2D(engineSound, true);
    enginePlaying = true;
    audioMgr->setLoop(engineSound, volume, pitch);
}

void Airplane::bindOnDrop(std::function<void()> func){
    onDrop = func;
}

const std::vector<Packet> &Airplane::getPackets()
{
    return packets;
}

void Airplane::addSettings(Menu& menu){
    Menu::Page& page = menu.page("Airplane");
    page.toggle("Landing light", &landingLight);
    page.slider("Camera follows", &cameraFollow, 1.0f, 15.0f, 1);
    page.slider("Camera distance", &cameraDistance, 9.0f, 35.0f, 1);
    flight.addSettings(page);
}
