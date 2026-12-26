#ifndef AIRPLANE_H
#define AIRPLANE_H

#include "model.h"
#include "rigid_body.h"
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtx/quaternion.hpp>
#include "camera.h"
#include "chase_camera.h"
#include "window.h"
#include "engine_consts.h"
#include "packet.h"
#include "audio_manager.h"
#include "lighting.h"
#include "boat.h"
#include "shape_mesh.h"
#include <memory>
#include <functional>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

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
*/
class Airplane : public Model, public RigidBody {
public:
    Airplane(const AirplaneParameters &parameters);

    void update(float dt);

    void draw(Shader& shader);
    void drawModel(Shader& shader); // without the packets
    // only the package without its parachute, for the boat
    void drawCrate(Shader& shader, const glm::mat4& matrix) const;

    // position lights and the landing light, they are only switched on when it gets dark
    void addLights(Lighting& lighting) const;
    bool landingLight = true;

    // degrees, 0 looks towards -z and 90 towards +x
    void setHeading(float degrees);

    void mount(Camera *camera);

    void attach(Window *window);
    void updateCameraFeatures(float dt);
    // puts the camera behind the plane at once
    void placeCamera();

    // turns the camera around the plane, in degrees. It returns by itself after a while
    void lookAround(float yaw, float pitch);

    // 1 is as loud and as high as the recording
    void setEngineSound(float volume, float pitch);

    void addConfigParamsToImgui();

    float rollFactor = REngine::ROLL_FACTOR,
          stabilizingRollFactor = REngine::STABILIZING_ROLL,
          pitchSpeed = REngine::PITCH_SPEED,
          yawSpeed = REngine::YAW_SPEED,
          rollSpeed = REngine::ROLL_SPEED,
          maxThrottle =  REngine::MAX_THROTTLE,
          inducedYawFactor = REngine::INDUCED_YAW_FACTOR,
          dragCoeff = 0.1f;

    // false: the original controls, true: gravity, lift, drag and a throttle that stays where it is
    bool realistic = true;
    float aileronRate  = REngine::AILERON_RATE,
          elevatorRate = REngine::ELEVATOR_RATE,
          cameraFollow = REngine::CAMERA_FOLLOW,
          cameraDistance = REngine::CAMERA_DISTANCE;

    // Steers for the next update like the keyboard does, everything in [-1, 1].
    // Positive is nose up, left wing down, nose left and more throttle
    void steer(float pitch, float roll, float yaw, float throttle);

    float getEngine() const { return engine; }
    float getBank() const;  // radians, positive when banked to the left
    float getClimb() const; // radians, positive when the nose is above the horizon
    bool isStalling() const { return stall > 0.3f; }

    // how a part of the model (by the start of its name) is currently moved, in model space
    glm::mat4 getPartTransform(const std::string& name) const;

    void bindOnDrop(std::function<void()> func);

    const std::vector<Packet> &getPackets();

    bool dropPackage;

    // Without a depth there isn't any water. The time is the one of the waves
    struct Water{
        float height = 0.0f;
        std::function<float(glm::vec2)> depth;
        float time = 0.0f, waves = 1.0f;
        std::vector<Boat::Obstacle> obstacles;
    };
    Water water;
    bool crewed = true; // otherwise the engine stops, and it only rocks on the water

    static constexpr float KEEL = 0.86f, DRAFT = 0.15f; // below its position, and how deep it lies in the water
    bool isFloating() const { return sinceWater < 0.4f; }
    float getContact() const { return contact; } // 0..1, how much the floats touch the water
    float getSkim() const { return skim; } // the same, but also a little above the water
    float sinceTouch() const { return sinceWater; }

    // where a float hits the water (landing), or cuts through it and throws it out to a side
    struct Splash{ glm::vec3 position, velocity; float strength; bool landing; glm::vec3 out; float seconds; };
    bool splashed(Splash& splash);

private:
    Camera *camera = nullptr;
    Window *window = nullptr;
    std::shared_ptr<Model> airDropModel;
    std::shared_ptr<IAudioManager> audioMgr;

    std::vector<Packet> packets;
    float coolDown = -0.1f;
    const float MAX_COOL_DOWN = 3.0f;
    const float MIN_COOL_DOWN = -0.5F;
    std::string packetSound, engineSound;

    std::function<void()> onDrop = [](){};
    
    float throttle =0.0f,
          pitch    =0.0f, 
          roll     =0.0f, 
          yaw      =0.0f;

    // state of the realistic flight model
    float engine = 0.5f, // position of the throttle lever
          stall  = 0.0f; // 0: air flows smoothly around the wing, 1: no more
    glm::vec3 surfaces = glm::vec3(0.0f); // elevator, aileron, rudder. They need a moment to move
    bool airborne = false;

    // parts of the model that move
    struct Part{
        enum Type {ELEVATOR, RUDDER, LEFT_FLAPERON, RIGHT_FLAPERON, PROPELLER} type;
        size_t mesh;
        glm::vec3 pivot, axis;
    };
    std::vector<Part> parts;
    glm::vec3 deflection = glm::vec3(0.0f); // elevator, aileron, rudder as drawn, in [-1, 1]
    float propellerSpeed = 0.0f, // radians per second
          propellerAngle = 0.0f,
          propellerBlur  = 0.0f; // angle covered while the "shutter" is open
    int frame = 0;

    ChaseCamera chase;

    bool lightKeyDown = false;
    glm::mat4 modelMatrix() const;

    void findParts();
    void moveParts(float dt);
    glm::mat4 partTransform(const Part& part, float propellerOffset = 0.0f) const;

    void flyOriginal(float dt);
    void flyRealistic(float dt);
    void stepRealistic(float dt);

    // --- on the water
    float contact = 0.0f, sinceWater = 1e6f, impact = 0.0f, skim = 0.0f;
    std::vector<Splash> splashes;
    float cameraDown = 0.0f;
    bool nearWater() const;
    // adds the forces of the water, and returns how it turns now
    glm::vec3 touchWater(float dt, glm::vec3& acc, glm::vec3 spin);
    void stayAfloat();
    void turnTowards(glm::vec3 spin, float amount);

    std::vector<bool> hidden; // the wheels
    ShapeMesh floats, waterRudder;
    void createFloats();
    void drawFloats(Shader& shader, const glm::mat4& base);

    void updateProperties();

    void resetProperties();
};

#endif
