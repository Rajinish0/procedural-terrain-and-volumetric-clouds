#ifndef DYNAMIC_SYSTEM_H
#define DYNAMIC_SYSTEM_H
#include "camera.h"
#include "endless_terrain.h"
#include "shader.h"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include "airplane.h"
#include "framebuffer.h"
#include "lighting.h"
#include "birds.h"
#include "villages.h"
#include "trees.h"
#include "boat.h"
#include "wake.h"
#include "traffic.h"
#include "sea_life.h"
#include "waves.h"

class DynamicSystem{
public:
    DynamicSystem(Camera& camera, Shader& shader, Shader& normalShader, 
                  Shader& airplaneShader, Shader& waterShader,
                  Airplane& airplane, float maxHeight, float waterHeight,
                  glm::vec3 sunDirection);

    void update(float dt);
    void draw(FrameBuffer& fbo);
    // on top of the finished picture. depthTexture belongs to the scene, fade 0 is black
    void drawRain(GLuint depthTexture, float fade);
    void addConfigParamsToImgui();

    void setLighting(const Lighting& lighting);

    // silhouette of the airplane in the alpha channel, and the matrix that looks along the sunlight
    GLuint getShadowTexture() const { return shadowTexture; }
    const glm::mat4& getShadowMatrix() const { return shadowMatrix; }
    void moveAirplane(float dt);
    // the one that nobody flies is only there when it lies on the water
    bool isAirplaneVisible() const { return !sailing || airplane.isFloating(); }

    float getShadowSize() const { return sailing ? 5.0f : REngine::PLANE_SHADOW_SIZE; }

    // The player is either in the airplane or in the boat, the other one waits.
    // Without a boat nearby it starts at the nearest pier. False if there is none
    bool setSailing(bool sail);
    bool isSailing() const { return sailing; }
    glm::vec3 getPlayerPos() const { return sailing ? boat.getPos() : airplane.getPos(); }
    glm::vec3 getPlayerDirection() const { return sailing ? boat.getDirection() : airplane.getDirection(); }

    // for the keyboard and the mouse
    void attach(GLFWwindow* window) { this->window = window; }

private:
    void drawReflection();
    void drawWaterPlane();
    void createShadowTarget();
    void drawAirplaneShadow();
    void drawBirds(bool reflected);
    void drawVillages(bool reflected);
    void drawTrees(bool reflected);
    void drawBoat(bool reflected);
    void createWaterMesh();
    void drawCrates(bool reflected);
    void drawTraffic(bool reflected);
    void drawAnimals(bool reflected);
    float isSunlit(glm::vec3 p) const; // 0 in the shadow of the mountains

public:
    Camera& camera;
    Shader& shader;
    Shader& normalShader;
    Shader& airplaneShader;
    Shader& waterShader;
    Airplane& airplane;
    EndlessTerrain terrain;
    float waterHeight;
    FrameBuffer reflection, refraction;
    GLuint noiseTexture;
    Texture normalMap;
    Plane plane;
    float moveFac;
    float moveVel = 0.015f;
    bool drawWater = true;
    glm::vec3 sunDirection; // see Lighting::direction
    Shader shadowShader{"shaders/model-vshader.glsl", "shaders/model-fshader.glsl"};
    GLuint shadowFBO = 0, shadowTexture = 0;
    glm::mat4 shadowMatrix = glm::mat4(1.0f);
    Shader birdShader{"shaders/bird_v.glsl", "shaders/bird_f.glsl"};
    Birds birds;
    float sunHeight = 1.0f;
    Shader villageShader{"shaders/village_v.glsl", "shaders/village_f.glsl"},
           villageShadowShader{"shaders/village_v.glsl", "shaders/depth_f.glsl"};
    Villages villages;
    Shader treeShader{"shaders/tree_v.glsl", "shaders/tree_f.glsl"},
           treeShadowShader{"shaders/tree_v.glsl", "shaders/tree_depth_f.glsl"};
    Trees trees;
    Shader boatShader{"shaders/boat_v.glsl", "shaders/boat_f.glsl"};
    Boat boat;
    Wake wake;
    Traffic traffic;
    Shader animalShader{"shaders/animal_v.glsl", "shaders/animal_f.glsl"}, sprayShader{"shaders/spray_v.glsl", "shaders/spray_f.glsl"};
    SeaLife seaLife;
    std::vector<glm::vec2> ships; // where the others are, for the animals
    std::vector<Deliveries::Pier> piers; // around the player
    bool sailing = false;
    std::vector<glm::mat4> crates; // packages of the boat, see Deliveries::place
    float waveStrength = 1.0f;
    bool waiting = false;     // nobody has started yet, the airplane stays where it is
    float storm = 0.0f, rain = 0.0f;
    Shader rainShader{"shaders/rain_v.glsl", "shaders/rain_f.glsl"}, splashShader{"shaders/splash_v.glsl", "shaders/rain_f.glsl"};
    glm::vec3 rainVelocity = {0.0f, -5.5f, 0.0f}, rainFallen = glm::vec3(0.0f); // see rain_v.glsl
    float frameTime = 1.0f / 60.0f;
    GLuint rainVAO = 0;
    glm::vec3 cameraVelocity = glm::vec3(0.0f), lastCamera = glm::vec3(0.0f);
    float getWaves() const; // they are higher in a storm
    float waveTime = 0.0f; // see Lighting::time
    GLFWwindow* window = nullptr;
    GLuint waterVAO = 0, waterBuffers[2] = {};
    int waterIndices = 0;
    bool drawNormals = false;
    bool lineMode = false;
};

#endif