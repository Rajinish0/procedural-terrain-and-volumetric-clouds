#ifndef DYNAMIC_SYSTEM_H
#define DYNAMIC_SYSTEM_H

#include <glm/glm.hpp>
#include <vector>
#include "menu.h"
#include "airplane.h"
#include "birds.h"
#include "boat.h"
#include "buggy.h"
#include "camera.h"
#include "deliveries.h"
#include "endless_terrain.h"
#include "framebuffer.h"
#include "gaucho.h"
#include "people.h"
#include "riders.h"
#include "herds.h"
#include "homestead.h"
#include "grass.h"
#include "ground.h"
#include "horse.h"
#include "lighting.h"
#include "race.h"
#include "railway.h"
#include "rain.h"
#include "rocks.h"
#include "sea_life.h"
#include "shader.h"
#include "targets.h"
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
    void drawRain(GLuint depthTexture, float fade); // and the smoke of the trains
    void addSettings(Menu& menu);
    // instead of update, while the menu is open
    void updatePaused(float dt);
    // for the sound: is there a rock next to it, and not a tree
    bool isAtRock(glm::vec3 p) const;

    void setLighting(const Lighting& lighting);

    // The player is in the airplane, in the boat, on the horse or in the buggy, the others wait. Without a boat nearby
    // it starts at the nearest pier, the horse on the nearest land, and the buggy at the start of the nearest race
    // track. False if there is none
    enum Vehicle {AIRPLANE, BOAT, HORSE, BUGGY, VEHICLES};
    bool setVehicle(Vehicle next);
    Vehicle getVehicle() const { return vehicle; }
    bool isFlying() const { return vehicle == AIRPLANE; }
    bool isSailing() const { return vehicle == BOAT; }
    bool isRiding() const { return vehicle == HORSE; }
    bool isDriving() const { return vehicle == BUGGY; }
    bool isOnFoot() const { return isRiding() && gaucho.isOnFoot(); } // he got off the horse
    glm::vec3 getPlayerPos() const { return isOnFoot() ? gaucho.getPos() : isRiding() ? horse.getPos() : isDriving() ? buggy.getPos() : isSailing() ? boat.getPos() : airplane.getPos(); }
    glm::vec3 getPlayerDirection() const { return isOnFoot() ? gaucho.getDirection() : isRiding() ? horse.getDirection() : isDriving() ? buggy.getDirection() : isSailing() ? boat.getDirection() : airplane.getDirection(); }

    // off the horse, it stops first, and on again when it is close
    void climb();
    // he strokes the neck of the horse or of a wild one that trusts him, or pats his horse from the saddle
    void pet();
    // he raises his hand, and who sees it does the same
    void greet();
    // the horse comes to him. False when he can't whistle now
    bool whistle();

    // The revolver, only on foot: he takes it out or puts it away. The mouse aims and shoots, see readMouse.
    // Nobody can hit people or animals: when one of them is in the way, he holds it down
    void switchGun();
    void aimGun(bool aiming, bool trigger); // for the next update, without a window
    float getAimDot() const { return gaucho.getAim() * (inTheWay ? 0.18f : 1.0f); } // 0..1
    struct Shot{
        enum What {NOTHING, EARTH, STONE, WATER, WOOD, THING, LIVING} what = NOTHING;
        float distance = Revolver::REACH;
        glm::vec3 at = glm::vec3(0.0f);
        Targets::Hit target;
    };
    // what a bullet hits from there. way: its length is 1
    Shot trace(glm::vec3 from, glm::vec3 way) const;
    struct GunSound{ enum Kind {SHOT, LOAD, TAKE, EARTH, STONE, WATER, WOOD} kind; glm::vec3 position; };
    bool hear(GunSound& sound);

    // of the hooves, and of the boots of the gaucho
    struct HoofSound{ enum Ground {SOFT, HARD, WATER, SNOW} ground; float volume; glm::vec3 position; float ago; bool boot, saddle; }; // ago: seconds
    bool hear(HoofSound& sound);

    const VehicleShadow& getShadow() const { return shadow; }
    const VehicleShadow* getCrowdShadow() const { return crowded ? &crowdShadow : nullptr; }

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
    Horse horse;
    Gaucho gaucho;
    Buggy buggy;
    Race race;
    Traffic traffic;
    Railway railway;
    People people;
    Riders riders;
    Homestead homestead;
    Herds herds;
    Targets targets;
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
           tunnelTerrainShader{"shaders/e_v.glsl", "shaders/e_tunnel_f.glsl"},
           smokeShader{"shaders/smoke_v.glsl", "shaders/smoke_f.glsl"},
           grassShader{"shaders/grass_v.glsl", "shaders/grass_f.glsl"},
           boatShader{"shaders/boat_v.glsl", "shaders/boat_f.glsl"},
           horseShader{"shaders/horse_v.glsl", "shaders/horse_f.glsl"},
           raceShader{"shaders/race_v.glsl", "shaders/race_f.glsl"},
           raceShadowShader{"shaders/race_v.glsl", "shaders/depth_f.glsl"},
           railwayShader{"shaders/railway_v.glsl", "shaders/railway_f.glsl"},
           railwayShadowShader{"shaders/railway_v.glsl", "shaders/depth_f.glsl"},
           homesteadShader{"shaders/homestead_v.glsl", "shaders/homestead_f.glsl"},
           homesteadShadowShader{"shaders/homestead_v.glsl", "shaders/depth_f.glsl"},
           targetsShader{"shaders/targets_v.glsl", "shaders/targets_f.glsl"},
           targetsShadowShader{"shaders/targets_v.glsl", "shaders/depth_f.glsl"},
           animalShader{"shaders/animal_v.glsl", "shaders/animal_f.glsl"},
           sprayShader{"shaders/spray_v.glsl", "shaders/spray_f.glsl"};

    GLuint noiseTexture;
    Ground ground;
    WaterSurface water;
    VehicleShadow shadow, crowdShadow{1024}; // of the player, and of the others around him
    bool crowded = false;
    float greeting = 100.0f; // seconds since then
    glm::vec3 lastPlayer = glm::vec3(0.0f);
    Rain rain;

    Vehicle vehicle = AIRPLANE;
    std::vector<HoofSound> hoofSounds;
    std::vector<GunSound> gunSounds;
    bool triggerDown = true, wantsAim = false, inTheWay = false;
    float wantsShot = 0.0f; // seconds, so long he still shoots after the click
    glm::vec3 aimAt = glm::vec3(0.0f);
    std::vector<Boat::Obstacle> houses; // around the gaucho
    bool wantsOff = false;              // he gets off as soon as the horse stands
    bool called = false;                // it is on the way to him
    const Horse* stroked = nullptr;     // one of the herds, otherwise it is his own
    float dirtTime = 0.0f; // since the wheels have thrown something up
    float callTime = 0.0f, stuckTime = 0.0f, nearest = 0.0f;
    float waveStrength = 1.0f;
    float waveTime = 0.0f; // see Lighting::time
    float storm = 0.0f, winter = 0.0f, sunHeight = 1.0f;
    glm::vec3 sunDirection = glm::vec3(0.0f, 1.0f, 0.0f); // see Lighting::direction
    glm::vec3 cameraVelocity = glm::vec3(0.0f), lastCamera = glm::vec3(0.0f);
    std::vector<glm::vec2> ships;         // where the others are, for the animals
    std::vector<Deliveries::Pier> piers;  // around the player
    bool drawNormals = false, lineMode = false; // for debugging

    float getWaves() const; // they are higher in a storm
    // the one that nobody flies is only there when it lies on the water
    bool isAirplaneVisible() const { return isFlying() || airplane.isFloating(); }
    float isSunlit(glm::vec3 p) const; // 0 in the shadow of the mountains

    void steerBoat();
    void moveHorse(float dt);
    void moveGaucho(float dt);
    void readMouse();
    void aim(float dt);
    void shoot();
    void burnPowder();
    void rideWithGun(float dt);
    void moveBuggy(float dt);
    void findLiving(glm::vec3 p, float around, std::vector<Boat::Obstacle>& obstacles) const; // people and animals
    void throwDirt(const Buggy& car, float dt);
    void burnExhaust(const Buggy& car, float dt);
    static constexpr float TO_RACE = 700.0f; // so far away the buggy still starts at a race track
    void movePeople(float dt);
    People::World worldOfPeople();
    Riders::World worldOfRiders();
    Herds::World worldOfHerds();
    void moveHerds(float dt);
    void bringHorse(float dt);
    void placeHorseNear(glm::vec2 to);
    // what is in the way on land
    // on foot one can walk on the piers, for the others they are in the way
    void findObstacles(glm::vec3 position, float around, std::vector<Boat::Obstacle>& obstacles, bool onFoot = false) const;
    void stepOn(glm::vec3 position, glm::vec2 velocity, float strength, float ago, bool boot, glm::vec3 normal, bool saddle = false);
    bool findPasture(glm::vec2 from, glm::vec2& p, float& heading, bool roomy = false) const; // a place for the horse
    bool findMeadow(glm::vec2 from, glm::vec2& place, float& heading) const;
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
    void drawHorse(bool reflected); // and the gaucho
    void drawPeople(bool reflected); // and the horses
    void drawRace(bool reflected);   // and the buggy
    void drawCrowdShadow();
    void drawHomestead(bool reflected);
    void drawCrates(bool reflected);
    void drawTraffic(bool reflected);
    void drawRailway(bool reflected);
    void drawAnimals(bool reflected);
    void drawTargets(bool reflected); // and the revolver
    void drawAirplane(bool reflected);
    void drawBirds(bool reflected);
    void drawSpray();
    void drawWater(const FrameBuffer& scene);
};

#endif
