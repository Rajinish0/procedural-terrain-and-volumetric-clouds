#ifndef DYNAMIC_SYSTEM_H
#define DYNAMIC_SYSTEM_H

#include <glm/glm.hpp>
#include <vector>
#include "airplane.h"
#include "birds.h"
#include "boat.h"
#include "camera.h"
#include "deliveries.h"
#include "endless_terrain.h"
#include "framebuffer.h"
#include "grass.h"
#include "ground.h"
#include "lighting.h"
#include "rain.h"
#include "rocks.h"
#include "sea_life.h"
#include "shader.h"
#include "traffic.h"
#include "trees.h"
#include "vehicle_shadow.h"
#include "villages.h"
#include "water_surface.h"

/*
The world: it owns everything that is in it, moves it, and draws it in the right order. How a thing
looks and behaves is in its own class.
*/
class DynamicSystem{
public:
    DynamicSystem(Camera& camera, Shader& shader, Shader& normalShader,
                  Shader& airplaneShader, Shader& waterShader,
                  Airplane& airplane, float maxHeight, float waterHeight);

    void update(float dt);
    void draw(FrameBuffer& fbo);
    // on top of the finished picture, see Rain::draw
    void drawRain(GLuint depthTexture, float fade);
    void addConfigParamsToImgui();

    void setLighting(const Lighting& lighting);

    // The player is either in the airplane or in the boat, the other one waits.
    // Without a boat nearby it starts at the nearest pier. False if there is none
    bool setSailing(bool sail);
    bool isSailing() const { return sailing; }
    glm::vec3 getPlayerPos() const { return sailing ? boat.getPos() : airplane.getPos(); }
    glm::vec3 getPlayerDirection() const { return sailing ? boat.getDirection() : airplane.getDirection(); }

    const VehicleShadow& getShadow() const { return shadow; }

    // for the keyboard and the mouse
    void attach(GLFWwindow* window) { this->window = window; }

    const float waterHeight;
    EndlessTerrain terrain;
    Villages villages;
    Trees trees;
    Rocks rocks;
    Grass grass;
    Birds birds;
    Boat boat;
    Traffic traffic;
    SeaLife seaLife;
    std::vector<glm::mat4> crates; // packages of the boat, see Deliveries::place
    bool waiting = false;          // nobody has started yet, the airplane stays where it is
    GLFWwindow* window = nullptr;

private:
    Camera& camera;
    Airplane& airplane;
    Shader& shader; // of the terrain
    Shader& normalShader;
    Shader& airplaneShader;
    Shader& waterShader;
    Shader shadowShader{"shaders/model-vshader.glsl", "shaders/model-fshader.glsl"},
           birdShader{"shaders/bird_v.glsl", "shaders/bird_f.glsl"},
           villageShader{"shaders/village_v.glsl", "shaders/village_f.glsl"},
           villageShadowShader{"shaders/village_v.glsl", "shaders/depth_f.glsl"},
           treeShader{"shaders/tree_v.glsl", "shaders/tree_f.glsl"},
           treeShadowShader{"shaders/tree_v.glsl", "shaders/tree_depth_f.glsl"},
           rockShader{"shaders/rock_v.glsl", "shaders/rock_f.glsl"},
           rockShadowShader{"shaders/rock_v.glsl", "shaders/depth_f.glsl"},
           farTerrainShader{"shaders/e_v.glsl", "shaders/e_far_f.glsl"},
           grassShader{"shaders/grass_v.glsl", "shaders/grass_f.glsl"},
           boatShader{"shaders/boat_v.glsl", "shaders/boat_f.glsl"},
           animalShader{"shaders/animal_v.glsl", "shaders/animal_f.glsl"},
           sprayShader{"shaders/spray_v.glsl", "shaders/spray_f.glsl"};

    GLuint noiseTexture;
    Ground ground;
    WaterSurface water;
    VehicleShadow shadow;
    Rain rain;

    bool sailing = false;
    float waveStrength = 1.0f;
    float waveTime = 0.0f; // see Lighting::time
    float storm = 0.0f, sunHeight = 1.0f;
    glm::vec3 sunDirection = glm::vec3(0.0f, 1.0f, 0.0f); // see Lighting::direction
    glm::vec3 cameraVelocity = glm::vec3(0.0f), lastCamera = glm::vec3(0.0f);
    std::vector<glm::vec2> ships;         // where the others are, for the animals
    std::vector<Deliveries::Pier> piers;  // around the player
    bool drawNormals = false, lineMode = false;

    float getWaves() const; // they are higher in a storm
    // the one that nobody flies is only there when it lies on the water
    bool isAirplaneVisible() const { return !sailing || airplane.isFloating(); }
    float isSunlit(glm::vec3 p) const; // 0 in the shadow of the mountains

    void steerBoat();
    void moveAirplane(float dt);
    void updateWake(float dt);
    void updateCameraVelocity(float dt);
    void updateSeaLife(float dt);

    // The view for a shader, everything below the water is cut off in the reflection
    void setView(Shader& shader, bool reflected);
    // the same with the shadows of the villages and the trees
    void setViewAndShadows(Shader& shader, bool reflected);

    void drawShadow();
    void drawTerrain(bool reflected);
    void drawVillages(bool reflected);
    void drawTrees(bool reflected);
    void drawRocks(bool reflected);
    void drawGrass();
    void drawBoat(bool reflected);
    void drawCrates(bool reflected);
    void drawTraffic(bool reflected);
    void drawAnimals(bool reflected);
    void drawAirplane(bool reflected);
    void drawBirds(bool reflected);
    void drawSpray();
    void drawWater(const FrameBuffer& scene);
};

#endif
