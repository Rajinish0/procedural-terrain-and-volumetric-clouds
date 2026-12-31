#ifndef AIRPLANE_H
#define AIRPLANE_H

#include <functional>
#include <memory>
#include "menu.h"
#include "airplane_model.h"
#include "camera.h"
#include "chase_camera.h"
#include "engine_consts.h"
#include "flight_model.h"
#include "floats.h"
#include "packet.h"
#include "rigid_body.h"
#include "window.h"
#include <interfaces/audio_manager_interface.h>


struct AirplaneParameters
{
    const std::string &modelPath;
    const std::string &airDropPath;
    const std::string &aircraftSound;
    const std::string &packetSound;

    std::shared_ptr<IAudioManager> audioManager;
};

/*
A seaplane: it can land on the water, sail around on its floats and take off again.
It connects the parts that do the work, and has the keyboard, the camera and the packages:
    FlightModel     how it flies
    Floats          how it behaves on the water
    AirplaneModel   what it looks like
*/
class Airplane : public RigidBody {
public:
    FlightModel flight;
    Floats floats;

    Airplane(const AirplaneParameters &parameters);

    void update(float dt);

    void draw(Shader& shader);
    void drawModel(Shader& shader); // without the packets
    // only the package without its parachute, for the boat
    void drawCrate(Shader& shader, const glm::mat4& matrix) const;

    void addLights(Lighting& lighting) const;
    bool landingLight = true;

    // degrees, 0 looks towards -z and 90 towards +x
    void setHeading(float degrees);

    void mount(Camera *camera);
    void attach(Window *window);
    // puts the camera behind the plane at once
    void placeCamera();
    // turns the camera around the plane, in degrees. It returns by itself after a while
    void lookAround(float yaw, float pitch);
    float cameraFollow = REngine::CAMERA_FOLLOW,
          cameraDistance = REngine::CAMERA_DISTANCE;

    // 1 is as loud and as high as the recording
    void setEngineSound(float volume, float pitch);

    void addSettings(Menu& menu);

    // Steers for the next update like the keyboard does, everything in [-1, 1].
    // Positive is nose up, left wing down, nose left and more throttle
    void steer(float pitch, float roll, float yaw, float throttle);
    bool dropPackage = false;

    bool crewed = true; // otherwise the engine stops, and it only rocks on the water
    bool isFloating() const { return floats.isFloating(); }

    // see AirplaneModel
    glm::mat4 getPartTransform(const std::string& name) const { return model.getPartTransform(name); }

    void bindOnDrop(std::function<void()> func);
    const std::vector<Packet> &getPackets();

private:
    AirplaneModel model;
    std::shared_ptr<Model> airDropModel;
    std::shared_ptr<IAudioManager> audioMgr;
    std::string packetSound, engineSound;
    bool enginePlaying = false;

    FlightModel::Controls controls; // only for the next update
    Window *window = nullptr;
    bool lightKeyDown = false;
    void readKeys();

    std::vector<Packet> packets;
    std::function<void()> onDrop = [](){};
    float coolDown = -0.1f;
    static constexpr float MAX_COOL_DOWN = 3.0f, MIN_COOL_DOWN = -0.5f;
    void updatePackets(float dt);

    Camera *camera = nullptr;
    ChaseCamera chase;
    float cameraDown = 0.0f;
    void updateCamera(float dt);
};

#endif
