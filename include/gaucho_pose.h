#ifndef GAUCHO_POSE_H
#define GAUCHO_POSE_H

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <functional>
#include <string>
#include <vector>
#include "horse_model.h"

/*
How the gaucho and the people in the villages move on foot. Standing, walking and running are recordings of real people (see
models/gaucho/Read-Me.txt), blended by the speed. The legs then follow the ground. Getting on the horse
and off again is made of a few positions of the hips, the hands and the feet.
No OpenGL needed.
*/
class GauchoPose{
public:
    struct Clip{
        std::string name;
        int frames = 0;
        float seconds = 0.0f, way = 0.0f; // meters for one round, both feet once. The left heel touches the ground first
        std::vector<glm::vec3> hips;
        std::vector<glm::quat> turns;     // frames * bones, relative to the parent
    };
    static std::vector<Clip> load(const std::string& path, size_t bones);

    struct Body{
        glm::vec3 position = glm::vec3(0.0f); // on the ground
        float heading = 0.0f;                 // radians, 0 looks towards -z, to the right
        float speed = 0.0f;                   // forwards
        float turn = 0.0f;                    // radians per second, to the right
    };
    // where the horse has its rider, in the world
    struct Saddle{
        glm::vec3 position = glm::vec3(0.0f); // of the horse
        float heading = 0.0f;
        glm::vec3 hips = glm::vec3(0.0f), foot[2] = {}, hand[2] = {}, knee[2] = {}, breast = glm::vec3(0.0f); // left, right
    };
    // the neck of the horse, in the world: between the ears and the shoulder, where a hand strokes it. out: away from the skin
    struct Neck{ glm::vec3 from = glm::vec3(0.0f), to = glm::vec3(0.0f), out = glm::vec3(0.0f, 0.0f, 1.0f), cheek = glm::vec3(0.0f); };
    struct Step{ glm::vec3 position; float strength; bool left; };
    using Ground = std::function<float(glm::vec2)>;

    GauchoPose(const std::vector<HorseModel::Bone>& bones, std::vector<Clip> clips);

    void place(const Body& body, const Ground& ground);
    // up: 0 he stands on the ground .. 1 he sits in the saddle, on which side he gets on: -1 left, 1 right
    void update(float dt, const Body& body, const Ground& ground, float up = 0.0f, const Saddle& saddle = {}, float side = -1.0f);
    void whistle() { whistling = 0.0f; }
    // for the next update. weight: 0..1, side: of the horse, -1 left, 1 right
    void stroke(float weight, const Neck& neck, float side){ stroking = weight; mane = neck; strokeSide = side; }
    static constexpr float STROKE = 1.8f; // seconds, down the neck and back
    void wave() { if (waving > WAVE) waving = 0.0f; }
    bool isWaving() const { return waving < WAVE; }
    static constexpr float WAVE = 2.1f; // seconds
    // for the next update: looks at that place in the world, if his neck is long enough
    void look(glm::vec3 at) { looks = true; lookAt = at; }
    // for the next update: tells somebody something, with his hands. Only when that clip is there
    void talk() { talks = true; }
    // For the next update: the revolver in his right hand points to that place in the world. weight: 0 the arm hangs
    // down .. 1, kick: 0..1, after a shot
    void aim(float weight, glm::vec3 at, float kick) { aiming = weight; aimAt = at; kicked = kick; }
    // For the next update, in the saddle: the revolver is in his right hand, above his thigh, and the left one has the
    // reins. weight: 0 both hands at the reins .. 1. He can aim and load there too
    void carryGun(float weight) { carries = weight; }
    static constexpr float FURTHEST = 2.35f; // radians to both sides, so far he can aim in the saddle
    // Where he holds it then, seen from his shoulder: to the right and up. Ahead is the head of the horse, so it goes
    // past its neck on the right, and above it on the left. angle: to the left
    static glm::vec2 besideTheNeck(float angle);
    // for the next update: he loads it, in front of him. time: 0..1
    void load(float time) { loads = true; loadTime = time; }
    // How the revolver lies in the closed right hand, see closeHand. It is relative to the matrix of that bone
    static glm::mat4 gripMatrix();
    static constexpr glm::vec3 GRIP = glm::vec3(0.352f, 0.866f, -0.024f); // in the model that stands still
    // bends the fingers around it, the index finger to the trigger
    static void closeHand(HorseModel::Data& data);
    static constexpr float WHISTLE = 1.25f; // seconds, the sound comes in the middle

    const std::vector<glm::mat4>& getMatrices() const { return matrices; } // see HorsePose
    static glm::mat4 getModel(const Body& body);
    bool stepped(Step& step);
    // in the world
    glm::vec3 getJoint(const Body& body, const std::string& name) const;
    float getPhase() const { return phase; }

private:
    void sample(const Clip& clip, float at, float weight);
    void solve(const Body& body, const Ground& ground, float dt);
    void standOnGround(const Body& body, const Ground& ground, float dt);
    void climb(const Body& body, float up, const Saddle& saddle, float side);
    void raiseHand();
    void waveHand();
    void turnHead(const Body& body, float dt);
    void strokeNeck(const Body& body, float dt);
    void pointGun(const Body& body);
    void loadGun(float dt);
    void holdInSaddle(const glm::vec3 hands[2]);
    // that hand flat on something: where the fingers and the palm point
    glm::mat3 layHand(int hand, int lower, glm::vec3 fingers, glm::vec3 palm) const;
    void setLimb(int upper, int lower, int end, const glm::mat3& endTurn, glm::vec3 from, glm::vec3 to, glm::vec3 out);
    void hangOn(int bone); // moves with its parent
    int find(const char* name) const;

    std::vector<HorseModel::Bone> bones;
    std::vector<Clip> clips;
    std::vector<glm::vec3> joints;
    std::vector<glm::mat3> turns;
    std::vector<glm::quat> locals;
    std::vector<glm::mat4> matrices;
    std::vector<Step> steps;
    glm::vec3 hipsAt = glm::vec3(0.0f);
    float phase = 0.0f, standing = 0.0f, whistling = 100.0f;
    Neck mane;
    float stroking = 0.0f, strokeSide = -1.0f, strokeTime = 0.0f;
    float aiming = 0.0f, kicked = 0.0f, loadTime = 0.0f, loading = 0.0f;
    glm::vec3 aimAt = glm::vec3(0.0f);
    bool loads = false;
    float carries = 0.0f;
    glm::vec3 reins[2] = {}; // in the model
    float waving = 100.0f, talking = 0.0f, regard = 0.0f, headYaw = 0.0f, headPitch = 0.0f;
    glm::vec3 lookAt = glm::vec3(0.0f);
    bool looks = false, talks = false;
    float sunk = 0.0f, tilt[2] = {}, lean = 0.0f;
    int hips, waist, breast, neck, head;
    struct Side{ int upper, lower, hand, thigh, calf, foot, toes; } sides[2];
};

#endif
