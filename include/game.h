#ifndef _GAME_H
#define _GAME_H

#include "airplane.h"
#include "textrender.h"
#include <functional>
#include <memory>
#include <set>
#include <string>
#include "menu.h"
#include "g_types.h"
#include "mini_map.h"
#include "camera.h"
#include "dynamic_system.h"
#include "cloud_system.h"
#include "lighting.h"
#include "deliveries.h"
#include "route.h"
#include "savegame.h"
#include "weather.h"
#include <interfaces/audio_manager_interface.h>

namespace game {
    struct GameParameters{
        TextRenderer &textRenderer;
        Airplane &airplane;
        Camera &camera;
        DynamicSystem &terrainSystem;
        CloudSystem &cloudSystem;


        //change these directly if you want to 
        glm::vec3 coordsTextColor = {0.23921f, 0.415686f, 0.44705f};
        glm::vec3 tCoordsTextColor = {0.83921f, 0.415686f, 0.44705f};
        // how far away the next village for a package is
        float minRange = 220.0f;
        float maxRange = 700.0f;
        float distThresholdSqr = 80.0f * 80.0f; // the circle in which package can be dropped

        std::shared_ptr<IAudioManager> audio; // may be empty

        GameParameters(TextRenderer &textRenderer, Airplane &airplane, Camera &camera,
                       DynamicSystem &terrainSystem, CloudSystem &cloudSystem)
            :textRenderer(textRenderer), airplane(airplane), camera(camera),
             terrainSystem(terrainSystem), cloudSystem(cloudSystem)
            {}

    };

    class Game{
    public:
        Game(std::shared_ptr<GameParameters> params);

        void update(float dt);
        void draw(Shader &textShader, Shader &screenShader);

        // in pixels, not empty
        void setWindowSize(glm::ivec2 size);

        // M opens it. The world stands still as long as it is open
        Menu menu;
        std::function<float()> framesPerSecond; // to show it, may be empty

        void onDrop();

        // from the boat to the horse to the airplane. The picture goes dark for a moment
        void switchVehicle();

        // begin in the boat at the nearest pier, as soon as there is one
        void startSailing();

        // goes on where it was the last time, and remembers there what happens from now on
        void load(const std::string& file);

        DayCycle clock;
        Weather weather;

    private:
    /*
    why not add every field of params here?
    because if i want to add some other field to params at a later stage
    i only want to add it to one place (in the above struct) and just access
    it from this params field
    */
        std::shared_ptr<GameParameters> params;
        glm::vec2 targetCoords = glm::vec2(0.0f); // the middle of a village
        glm::vec3 targetPos = glm::vec3(0.0f);
        bool hasTarget = false; // the villages around are still being built at the start
        bool showTarget = true;
        float fog = 0.3f;
        void findTarget();

        // --- the boat
        Deliveries deliveries;
        std::vector<Deliveries::Pier> piers; // around the boat
        glm::vec3 pointer = glm::vec3(0.0f); // where to go: a pier for the boat, a village for the airplane
        glm::vec3 flareStart = glm::vec3(0.0f);
        float flareTime = -1.0f; // seconds since it was fired
        float aurora = 1.0f;
        Route route;
        int unreachable = 0; // targets in a row that the boat can't get to
        void updateRoute();
        void updateDeliveries(float dt);
        void updatePointer();
        void addFlare(Lighting& lighting) const;
        bool dropped = false;
        bool nightKeyDown = false, boatKeyDown = false;
        enum Switching {NOT, LEAVING, ARRIVING} switching = NOT;
        float brightness = 1.0f, darkTime = 0.0f;
        void updateSwitching(float dt);
        DynamicSystem::Vehicle nextVehicle(int steps) const;
        DynamicSystem::Vehicle wantedVehicle = DynamicSystem::VEHICLES; // or the next one
        void createMenu();
        void updatePaused(float dt);
        float volume = 1.0f, engineVolume = 1.0f; // engineVolume: of the buggies
        float sinceCrash = 1.0f, sinceBang = 1.0f;
        bool starting = false, rainKeyDown = false, winterKeyDown = false, climbKeyDown = false, gunKeyDown = false, whistleKeyDown = false, petKeyDown = false;
        std::set<std::string> loops; // the endless sounds that have been started
        float startTime = 0.0f;
        void updateStart(float dt);
        void updateWeather(float dt);
        void playSeaSounds();
        void playLoop(const std::string& file, float volume, float pitch);
        void playRaceSounds();
        void playGunSounds();
        void drawAimDot(float width, float height);
        std::unique_ptr<Shader> dotShader;
        GLuint dotVAO = 0;
        float smoothBrightness() const { return glm::smoothstep(0.0f, 1.0f, brightness); }

        std::string saveFile; // empty: nothing is saved
        void save() const;
        void updateStory();

        MiniMap map;
        bool showMap = true;
        float mapReach = 360.0f; // m
        float reachOfMap() const;
        void drawMap(const glm::mat4& proj, glm::vec2 middle, float night);
        void drawHud(Shader &textShader, float night);
        glm::ivec2 windowSize = glm::ivec2(REngine::WIDTH, REngine::HEIGHT);
        static constexpr float MAX_PIXELS = 800.0f * 600.0f * 1.5f; // larger windows start with a lower resolution
        float resolution = 1.0f; // of the scene, compared to the window
        FrameBuffer fbo; // the scene without clouds and sky
    };
};

#endif