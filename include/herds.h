#ifndef HERDS_H
#define HERDS_H

#include <glm/glm.hpp>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>
#include "horse.h"

/*
Wild horses. The world is divided into cells and some of them have a herd that grazes on a meadow, walks
around and goes to the water. Whoever is loud or fast scares them away. But who comes slowly wins their
trust, until the lead horse walks up to him. When he strokes its neck, all of them follow him. When he
leads them to the pasture at home, they stay there and don't live in their cell any more.
*/
class Herds{
public:
    static constexpr float CELL = 560.0f;
    static constexpr float NEAR = 330.0f, GONE = 430.0f; // from the camera
    static constexpr float SEEN = 340.0f;
    static constexpr int   FEWEST = 4, MOST = 8;
    static constexpr int   MOST_AT_HOME = 40;            // horses, then the pasture is full
    static constexpr float WON = 2.5f;                   // seconds, so long the lead horse has to be stroked

    enum Mood {PEACEFUL, WARY, FLEEING, TAME, HOME};
    using Cell = std::pair<int, int>;

    struct Wild{
        std::unique_ptr<Horse> horse;
        glm::vec2 goal = glm::vec2(0.0f), next = glm::vec2(0.0f); // next: on the way there
        glm::vec2 place = glm::vec2(0.0f); // in the herd while it runs
        float pause = 0.0f, pace = 1.3f;   // seconds until it goes somewhere, m/s
        bool going = false;
        bool known = false;                // the player was there, so it is a good way
        int mother = -1;                   // only the foals have one
        float look = 0.0f;                 // seconds until it looks for its way again
        float stuck = 0.0f, measure = 0.0f, sunlit = 1.0f, late = 0.0f;
        glm::vec2 last = glm::vec2(0.0f);
        float outside = 0.0f;              // seconds, it belongs on the pasture but isn't there yet
        std::shared_ptr<float> feet;       // how high it is, for the ground below it
        glm::vec2 at() const { const glm::vec3 p = horse->getPos(); return {p.x, p.z}; }
    };
    struct Herd{
        Cell cell;                         // of the pasture: AT_HOME
        std::vector<Cell> from;            // only there: where its horses lived before
        std::vector<Wild> horses;          // the first one leads
        glm::vec2 home = glm::vec2(0.0f);  // around that point they graze
        Mood mood = PEACEFUL;
        float nervous = 0.0f, trust = 0.0f; // 0..1
        float change = 60.0f;              // seconds until they go to another meadow
        float calm = 0.0f, running = 0.0f, stroked = 0.0f; // seconds
        glm::vec2 refuge = glm::vec2(0.0f);
        bool follows = false, rests = false, comes = false; // comes: the lead horse goes to the player
        glm::vec2 middle() const;
    };

    struct Player{
        enum Kind {ON_FOOT, RIDING, SAILING, FLYING} kind = FLYING;
        glm::vec3 position = glm::vec3(1e6f);
        glm::vec3 velocity = glm::vec3(0.0f);
        glm::vec2 ahead = glm::vec2(0.0f, -1.0f);
        const Horse* visits = nullptr;     // he goes to the neck of that one
        bool strokes = false;              // and now he strokes it
        const Horse* horse = nullptr;      // his own, when it is around
        bool onLand() const { return kind == ON_FOOT || kind == RIDING; }
    };

    // the place where he brings them, with a fence around it
    struct Pasture{
        std::function<bool(glm::vec2 p, float margin)> contains; // empty: there is none
        glm::vec2 middle = glm::vec2(0.0f);
        float radius = 0.0f;
        glm::vec2 outside = glm::vec2(0.0f), inside = glm::vec2(0.0f); // in front of the gate and behind it
    };

    struct World{
        // feet: how high the horse is, it can be on a bridge or below it
        std::function<float(glm::vec2 p, float feet)> ground;
        std::function<bool(glm::vec2)> isKnown;    // is everything there already?
        std::function<bool(glm::vec2)> isMeadow;   // dry, nearly flat, no forest, no houses, no rails
        std::function<bool(glm::vec2)> isPassable; // no deep water, no cliffs, no houses
        std::function<void(glm::vec3, float, std::vector<Boat::Obstacle>&)> obstacles;
        std::function<float(glm::vec3)> sunlit;
        Pasture pasture;
    };

    Herds(const std::string& directory, float waterHeight, World world);

    void update(float dt, glm::vec3 camera, glm::vec3 view, const Player& player);

    void draw(Shader& shader, Horse& model, const glm::mat4& viewProj, glm::vec3 camera, bool reflected, const std::function<void(const Wild&)>& light);
    void drawShadows(Shader& shader, Horse& model, glm::vec3 center, float radius);
    bool isAnybody(glm::vec3 center, float radius) const;
    static int detailAt(float distance); // see HorseModel::bare

    // for the player and his horse
    void findObstacles(glm::vec2 p, float within, std::vector<Boat::Obstacle>& obstacles) const;
    // The nearest one that lets him stroke it, nullptr when there is none
    const Horse* friendly(glm::vec2 p, float within) const;

    // the hooves near the camera since the last update
    struct Step{ glm::vec3 position, normal; glm::vec2 velocity; float strength, ago; };
    bool stepped(Step& step);

    // Where the herd of a cell lives, false when it has none. It is always the same place
    bool findHome(glm::ivec2 cell, glm::vec2& home) const;

    // for the map: the herds around there and the homes of those that are too far away to be seen
    struct Sight{ glm::vec2 position; bool tame; };
    std::vector<Sight> findAround(glm::vec2 p, float within) const;

    // the cells of the herds that he brought home, to save them and to bring them back the next time
    const std::vector<Cell>& getSettled() const { return settled; }
    void settle(const std::vector<Cell>& cells);
    // they are wild again, everybody where they lived before
    void release();
    // true once after a herd has come home
    bool cameHome(){ const bool came = arrived; arrived = false; return came; }
    // a loud bang: the wild ones run away from it
    void scare(glm::vec2 from, float within);
    // does one follow him now?
    bool isFollowed() const;

    void forEach(const std::function<void(Wild&)>& f);
    const std::vector<std::unique_ptr<Herd>>& getHerds() const { return herds; }
    std::vector<std::unique_ptr<Herd>>& getHerds() { return herds; }

    bool enabled = true;

private:
    static constexpr int AT_HOME = 1 << 30;
    bool isAwake(const Herd& herd) const;
    bool appear(glm::vec3 camera); // true when it had something to do
    void explore(glm::vec3 camera);
    bool isKnown(Cell cell) const;
    std::unique_ptr<Herd> create(Cell cell, glm::vec2 home, bool atHome = false);
    bool isSettled(Cell cell) const;
    Herd* findPasture(); // nullptr while nobody is on it
    bool hasArrived(const Herd& herd, const Player& player) const;
    void bringHome(std::unique_ptr<Herd> herd);
    // is there room on the pasture for a horse?
    bool isGrass(glm::vec2 p);
    void enter(Herd& herd, Wild& w, float dt); // through the gate
    void feel(Herd& herd, float dt, const Player& player);
    void flee(Herd& herd, glm::vec2 from);
    void graze(Herd& herd, float dt, const Player& player);
    void wander(Herd& herd);
    void lead(Herd& herd, float dt, const Player& player);
    void run(Herd& herd, float dt, const Player& player);
    void follow(Herd& herd, float dt, const Player& player, int& row);
    void rememberWay(const Player& player);
    void walkTo(Wild& w, glm::vec2 goal, float speed);
    void move(Herd& herd, Wild& w, float dt, const Player& player);
    void lookAt(Wild& w, glm::vec3 p, float wary);
    bool drinks(glm::vec2 from, float angle, glm::vec2& p) const; // a place at the water
    bool isHidden(glm::vec2 p) const;
    // on the way of the player, that far behind him, and the direction there
    glm::vec2 behind(float far, glm::vec2& along) const;
    float random(float from, float to){ return std::uniform_real_distribution<float>(from, to)(generator); }

    std::string directory;
    float waterHeight;
    World world;
    std::mt19937 generator{std::random_device{}()};
    std::vector<std::unique_ptr<Herd>> herds;
    std::vector<Cell> settled;
    bool arrived = false;
    std::map<Cell, std::pair<bool, glm::vec2>> homes; // that were already searched
    std::map<Cell, std::pair<bool, glm::vec2>> guesses; // the same further away. The rails there may still be missing
    std::deque<glm::vec3> way;                        // where the player was, without loops. The newest is the last one
    std::vector<Step> steps;
    std::vector<Boat::Obstacle> around;
    glm::vec3 camera = glm::vec3(0.0f), view = glm::vec3(0.0f, 0.0f, -1.0f);
    float standing = 0.0f; // seconds since the player went somewhere
    glm::vec2 stood = glm::vec2(1e6f);
};

#endif
