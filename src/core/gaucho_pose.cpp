#include "gaucho_pose.h"
#include "limbs.h"
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>

using glm::vec2;
using glm::vec3;
using glm::mat3;
using namespace Limbs;

std::vector<GauchoPose::Clip> GauchoPose::load(const std::string& path, size_t bones){
    std::vector<Clip> clips;
    std::ifstream file(path, std::ios::binary);
    char magic[4] = {};
    uint32_t head[2] = {}; // clips, bones
    file.read(magic, 4);
    file.read(reinterpret_cast<char*>(head), sizeof(head));
    if (!file || std::memcmp(magic, "CLP1", 4) != 0 || head[0] > 64 || head[1] != bones){
        std::cerr << "Couldn't load the movements: " << path << std::endl;
        return clips;
    }
    for (uint32_t i = 0; i < head[0]; ++i){
        Clip clip;
        char name[17] = {};
        uint32_t frames = 0;
        file.read(name, 16);
        file.read(reinterpret_cast<char*>(&frames), 4);
        file.read(reinterpret_cast<char*>(&clip.seconds), 4);
        file.read(reinterpret_cast<char*>(&clip.way), 4);
        if (!file || frames == 0 || frames > 10000) break;
        clip.name = name;
        clip.frames = (int)frames;
        for (uint32_t f = 0; f < frames; ++f){
            vec3 p;
            file.read(reinterpret_cast<char*>(&p), 12);
            clip.hips.push_back(p);
            for (size_t b = 0; b < bones; ++b){
                int16_t q[4]; // x, y, z, w
                file.read(reinterpret_cast<char*>(q), sizeof(q));
                clip.turns.push_back(glm::normalize(glm::quat(q[3] / 32767.0f, q[0] / 32767.0f, q[1] / 32767.0f, q[2] / 32767.0f)));
            }
        }
        if (!file) break;
        clips.push_back(clip);
    }
    if (clips.size() != head[0]) std::cerr << "The file of the movements is too short: " << path << std::endl;
    return clips;
}

GauchoPose::GauchoPose(const std::vector<HorseModel::Bone>& b, std::vector<Clip> c)
    :bones(b), clips(std::move(c)), joints(b.size(), vec3(0.0f)), turns(b.size(), mat3(1.0f)), locals(b.size(), glm::quat(1, 0, 0, 0)), matrices(b.size(), glm::mat4(1.0f))
{
    if (clips.size() < 3) bones.clear(); // then he just isn't there
    if (bones.empty()) return;
    // the recordings belong to somebody as tall as the gaucho
    const float size = bones[find("Hips")].position.y / 0.946f;
    for (Clip& clip : clips){
        clip.way *= size;
        for (vec3& p : clip.hips) p *= size;
    }
    hips = find("Hips"); waist = find("Waist"); breast = find("Breast"); neck = find("Neck"); head = find("Head");
    for (int i = 0; i < 2; ++i){
        const std::string s = i ? "R" : "L";
        auto f = [&](const char* name){ return find((name + s).c_str()); };
        sides[i] = {f("UpperArm"), f("LowerArm"), f("Hand"), f("Thigh"), f("Calf"), f("Foot"), f("Toes")};
    }
}

int GauchoPose::find(const char* name) const{
    for (size_t i = 0; i < bones.size(); ++i) if (bones[i].name == name) return (int)i;
    std::cerr << "The gaucho has no bone " << name << std::endl;
    return 0;
}

glm::mat4 GauchoPose::getModel(const Body& body){
    return glm::rotate(glm::translate(glm::mat4(1.0f), body.position), -body.heading, vec3(0.0f, 1.0f, 0.0f));
}

glm::vec3 GauchoPose::getJoint(const Body& body, const std::string& name) const{
    if (bones.empty()) return body.position;
    return vec3(getModel(body) * glm::vec4(joints[find(name.c_str())], 1.0f));
}

bool GauchoPose::stepped(Step& step){
    if (steps.empty()) return false;
    step = steps.back();
    steps.pop_back();
    return true;
}

void GauchoPose::place(const Body& body, const Ground& ground){
    phase = standing = sunk = lean = 0.0f;
    whistling = 100.0f;
    tilt[0] = tilt[1] = 0.0f;
    steps.clear();
    update(1.0f, body, ground);
}

// adds a clip to the pose
void GauchoPose::sample(const Clip& clip, float at, float weight){
    if (weight <= 0.0f) return;
    const float x = (at - std::floor(at)) * clip.frames;
    const int a = (int)x % clip.frames, b = (a + 1) % clip.frames;
    const float f = x - std::floor(x);
    hipsAt += weight * glm::mix(clip.hips[a], clip.hips[b], f);
    for (size_t i = 0; i < bones.size(); ++i){
        const glm::quat& q0 = clip.turns[a * bones.size() + i];
        glm::quat q = clip.turns[b * bones.size() + i];
        if (glm::dot(q0, q) < 0.0f) q = -q;
        q = q0 * (1.0f - f) + q * f;
        if (glm::dot(locals[i], q) < 0.0f) q = -q;
        locals[i] = locals[i] + q * weight;
    }
}

void GauchoPose::update(float dt, const Body& body, const Ground& ground, float up, const Saddle& saddle, float side){
    if (bones.empty()) return;
    const Clip &idle = clips[0], &walk = clips[1], &run = clips[2];
    const float speed = std::fabs(body.speed);
    const float moves = glm::smoothstep(0.05f, 1.0f, speed), runs = glm::smoothstep(1.7f, 3.4f, speed);

    // the feet move as fast as the ground below them
    const float before = phase, way = glm::mix(walk.way, run.way, runs) * glm::mix(0.6f, 1.0f, moves);
    phase += body.speed * dt / way;
    standing += dt / idle.seconds;
    standing -= std::floor(standing);
    whistling += dt;
    waving += dt;
    talking += ((talks && clips.size() > 3 ? 1.0f : 0.0f) - talking) * (1.0f - std::exp(-3.5f * dt));
    talks = false;
    auto crossed = [&](float at){ return std::floor(phase - at) != std::floor(before - at); }; // backwards too
    const bool left = crossed(0.0f), right = crossed(0.5f);
    phase -= std::floor(phase);

    hipsAt = vec3(0.0f);
    for (glm::quat& q : locals) q = glm::quat(0, 0, 0, 0);
    sample(idle, standing, (1.0f - moves) * (1.0f - talking));
    if (clips.size() > 3) sample(clips[3], standing, (1.0f - moves) * talking);
    sample(walk, phase, moves * (1.0f - runs));
    sample(run, phase, moves * runs);
    for (glm::quat& q : locals) q = glm::normalize(q);

    lean += (glm::clamp(body.turn * speed * 0.035f, -0.16f, 0.16f) - lean) * (1.0f - std::exp(-7.0f * dt));
    solve(body, ground, dt);
    turnHead(body, dt);
    if (waving < WAVE) waveHand();
    if (whistling < WHISTLE) raiseHand();
    if (stroking > 0.0f) strokeNeck(body, dt);
    else strokeTime = 0.0f;
    stroking = 0.0f;
    if (up > 0.0f) climb(body, up, saddle, side);
    if (up < 1.0f) carries = 0.0f;
    if (carries > 0.0f){
        const glm::mat4 toModel = glm::inverse(getModel(body));
        for (int i = 0; i < 2; ++i) reins[i] = vec3(toModel * glm::vec4(saddle.hand[i], 1.0f));
        reins[0] = glm::mix(reins[0], 0.5f * (reins[0] + reins[1]) - vec3(0.03f, 0.0f, 0.0f), glm::smoothstep(0.0f, 1.0f, carries)); // both in one hand
        holdInSaddle(reins);
    }
    if (aiming > 0.0f) pointGun(body);
    aiming = 0.0f;
    loadGun(dt);
    carries = 0.0f;

    for (size_t i = 0; i < bones.size(); ++i)
        matrices[i] = glm::translate(glm::mat4(1.0f), joints[i]) * glm::mat4(turns[i]) * glm::translate(glm::mat4(1.0f), -bones[i].position);

    if (up <= 0.0f && speed > 0.25f)
        for (int i = 0; i < 2; ++i)
            if (i ? right : left){
                const vec3 p = getJoint(body, i ? "FootR" : "FootL");
                steps.push_back({vec3(p.x, ground({p.x, p.z}), p.z), glm::clamp(0.25f + 0.17f * speed, 0.0f, 1.0f), i == 0});
            }
    if (steps.size() > 8) steps.erase(steps.begin(), steps.end() - 8);
}

void GauchoPose::hangOn(int i){
    const int p = bones[i].parent;
    joints[i] = joints[p] + turns[p] * (bones[i].position - bones[p].position);
    turns[i] = turns[p] * glm::mat3_cast(locals[i]);
}

void GauchoPose::setLimb(int upper, int lower, int end, const mat3& endTurn, vec3 from, vec3 to, vec3 out){
    const Limb l = reachOut(bones[upper].position, bones[lower].position, bones[end].position, from, to, out);
    joints[upper] = from; turns[upper] = l.upper;
    joints[lower] = l.middle; turns[lower] = l.lower;
    joints[end] = l.end; turns[end] = endTurn;
}

void GauchoPose::solve(const Body& body, const Ground& ground, float dt){
    for (int i = 0; i < (int)bones.size(); ++i){
        if (bones[i].parent < 0){
            joints[i] = hipsAt;
            turns[i] = aroundZ(-lean) * glm::mat3_cast(locals[i]);
            joints[i].x += lean * hipsAt.y; // he leans into the curve from his feet
        }
        else hangOn(i);
    }
    standOnGround(body, ground, dt);
}

void GauchoPose::standOnGround(const Body& body, const Ground& ground, float dt){
    const glm::mat4 model = getModel(body);
    auto below = [&](vec3 p){
        const vec3 w = vec3(model * glm::vec4(p, 1.0f));
        return glm::clamp(ground({w.x, w.z}) - body.position.y, -0.5f, 0.5f);
    };
    const float approach = 1.0f - std::exp(-12.0f * dt);
    vec3 ankle[2];
    float lowest = 1.0f;
    for (int i = 0; i < 2; ++i){
        const vec3 p = joints[sides[i].foot];
        const float height = below(p);
        ankle[i] = p + vec3(0.0f, height, 0.0f);
        lowest = std::min(lowest, height);
        const float slope = std::atan((below(p + vec3(0, 0, -0.14f)) - below(p + vec3(0, 0, 0.10f))) / 0.24f);
        tilt[i] += (glm::clamp(slope, -0.6f, 0.6f) - tilt[i]) * approach;
    }
    // the hips go down until the lower foot stands on the ground
    sunk += (glm::clamp(lowest, -0.40f, 0.05f) - sunk) * approach;
    const vec3 down(0.0f, sunk, 0.0f);
    for (vec3& p : joints) p += down;
    for (int i = 0; i < 2; ++i){
        const Side& s = sides[i];
        // in the air it only follows the slope a little
        const float high = joints[s.foot].y - sunk - bones[s.foot].position.y;
        const mat3 onSlope = aroundX(tilt[i] * glm::mix(1.0f, 0.3f, glm::smoothstep(0.03f, 0.20f, high)));
        const mat3 foot = onSlope * turns[s.foot], toes = onSlope * turns[s.toes];
        const vec3 knee = joints[s.calf] - 0.5f * (joints[s.thigh] + joints[s.foot]);
        const vec3 forwards = turns[hips] * vec3(0.0f, 0.0f, -0.05f); // a straight leg has no side
        setLimb(s.thigh, s.calf, s.foot, foot, joints[s.thigh], ankle[i], knee + forwards);
        hangOn(s.toes);
        turns[s.toes] = toes;
    }
}

void GauchoPose::turnHead(const Body& body, float dt){
    const vec3 there = vec3(glm::inverse(getModel(body)) * glm::vec4(lookAt, 1.0f)) - joints[head];
    const float yaw = std::atan2(-there.x, -there.z), pitch = std::atan2(there.y, glm::length(vec2(there.x, there.z)));
    const bool can = looks && std::fabs(yaw) < 1.9f;
    looks = false;
    const float approach = 1.0f - std::exp(-5.0f * dt);
    regard += ((can ? 1.0f : 0.0f) - regard) * approach;
    if (can){
        headYaw += (glm::clamp(yaw, -1.15f, 1.15f) - headYaw) * approach;
        headPitch += (glm::clamp(pitch, -0.5f, 0.5f) - headPitch) * approach;
    }
    if (regard < 0.01f) return;
    // the shoulders turn a bit too
    for (int i : {breast, neck, head}){
        const mat3 was = turns[i];
        if (i != breast) hangOn(i);
        const float part = regard * (i == breast ? 0.15f : i == neck ? 0.40f : 1.0f);
        turns[i] = aroundY(headYaw * part) * aroundX(headPitch * (i == breast ? 0.0f : part)) * was;
    }
    for (const Side& s : sides) for (int i : {s.upper, s.lower, s.hand}) hangOn(i);
}

// the arm goes up and the hand from side to side
void GauchoPose::waveHand(){
    const Side& s = sides[1];
    const float size = bones[hips].position.y / 0.946f;
    const float w = glm::smoothstep(0.0f, 0.45f, waving) * glm::smoothstep(WAVE, WAVE - 0.5f, waving);
    const float swing = std::sin(waving * 11.0f) * glm::smoothstep(0.25f, 0.5f, waving);
    const vec3 shoulder = joints[s.upper], elbow = joints[s.lower] - shoulder;
    const vec3 to = shoulder + turns[breast] * vec3(0.27f + 0.07f * swing, 0.30f, -0.16f) * size;
    const mat3 up = turns[breast] * layHand(s.hand, s.lower, vec3(0.28f * swing, 1.0f, -0.05f), vec3(0.0f, 0.0f, -1.0f));
    const mat3 hand = glm::mat3_cast(glm::slerp(glm::quat_cast(turns[s.hand]), glm::quat_cast(up), w));
    const vec3 goal = glm::mix(joints[s.hand], to, w) + turns[breast] * vec3(0.10f, 0.0f, -0.12f) * std::sin(w * glm::pi<float>()) * size;
    setLimb(s.upper, s.lower, s.hand, hand, shoulder, goal, glm::mix(elbow, turns[breast] * vec3(0.7f, -0.7f, 0.1f), w));
}

// ------------------------------------------------------------------------- the revolver

namespace {
    // Its barrel looks to -z and it stands on its grip. In the hand that hangs down the barrel continues the
    // arm, and the thumb is above
    const mat3 IN_HAND(vec3(1.0f, 0.0f, 0.0f), vec3(0.0f, 0.0f, -1.0f), vec3(0.0f, 1.0f, 0.0f));

    mat3 pointing(vec3 way, vec3 up){
        const vec3 z = -glm::normalize(way), x = glm::normalize(glm::cross(up, z));
        return mat3(x, glm::cross(z, x), z);
    }
    mat3 between(const mat3& a, const mat3& b, float t){ return glm::mat3_cast(glm::slerp(glm::quat_cast(a), glm::quat_cast(b), t)); }
}

glm::mat4 GauchoPose::gripMatrix(){ return glm::translate(glm::mat4(1.0f), GRIP) * glm::mat4(IN_HAND); }

void GauchoPose::closeHand(HorseModel::Data& data){
    int hand = -1;
    for (size_t i = 0; i < data.bones.size(); ++i) if (data.bones[i].name == "HandR") hand = (int)i;
    for (HorseModel::Vertex& v : data.vertices){
        int weight = 0;
        for (int k = 0; k < 4; ++k) if (v.bones[k] == hand) weight += v.weights[k];
        const vec3 rest = v.position;
        if (weight < 128 || rest.y > 0.866f || (rest.y > 0.843f && rest.x < 0.3635f)) continue; // the thumb stays
        const float index = glm::smoothstep(0.030f, 0.038f, -rest.z);
        auto bend = [&](vec3 around, float degrees){
            const mat3 turn = aroundZ(-glm::radians(degrees));
            v.position = around + turn * (v.position - around);
            v.normal = turn * v.normal;
        };
        bend({0.378f, 0.836f, rest.z}, glm::smoothstep(-0.843f, -0.833f, -rest.y) * (75.0f - 45.0f * index));
        bend({0.383f, 0.860f, rest.z}, glm::smoothstep(-0.866f, -0.852f, -rest.y) * (72.0f - 38.0f * index));
    }
}

glm::vec2 GauchoPose::besideTheNeck(float angle){
    const float right = glm::smoothstep(0.10f, -0.04f, angle) * glm::smoothstep(-1.1f, -0.5f, angle);
    const float above = glm::smoothstep(-0.04f, 0.10f, angle) * glm::smoothstep(0.95f, 0.65f, angle);
    return {glm::mix(-0.085f, 0.17f, right), 0.055f + 0.245f * above};
}

// after the upper body has turned
void GauchoPose::holdInSaddle(const vec3 hands[2]){
    const float w = glm::smoothstep(0.0f, 1.0f, carries), size = bones[hips].position.y / 0.946f;
    for (const Side& s : sides) for (int i : {s.upper, s.lower, s.hand}) hangOn(i);
    for (int i = 0; i < 2; ++i){
        const Side& s = sides[i];
        const mat3 was = turns[s.hand];
        setLimb(s.upper, s.lower, s.hand, was, joints[s.upper], hands[i], turns[breast] * vec3(i ? 0.5f : -0.5f, -0.6f, 0.6f));
        turns[s.hand] = turns[s.lower];
    }
    const Side& s = sides[1];
    const vec3 to = joints[hips] + vec3(0.235f, 0.16f, -0.20f) * size;
    const mat3 gun = pointing({0.10f, -0.16f, -1.0f}, {0.0f, 1.0f, 0.0f}) * glm::transpose(IN_HAND);
    setLimb(s.upper, s.lower, s.hand, between(turns[s.hand], gun, w), joints[s.upper], glm::mix(joints[s.hand], to, w), turns[breast] * vec3(0.5f, -0.5f, 0.7f));
}

// He looks along his right arm, and that shoulder is in front
void GauchoPose::pointGun(const Body& body){
    const float w = glm::smoothstep(0.0f, 1.0f, aiming), size = bones[hips].position.y / 0.946f;
    const vec3 target = vec3(glm::inverse(getModel(body)) * glm::vec4(aimAt, 1.0f));
    const vec3 eyes = joints[head] + vec3(0.0f, 0.06f, 0.0f);
    vec3 to = target - eyes;
    if (glm::length(vec2(to.x, to.z)) < 0.3f) to = {0.0f, to.y, -0.3f};
    // in the saddle only his upper body turns, and the arm goes further
    const float there = std::atan2(-to.x, -to.z), yaw = carries > 0.0f ? glm::clamp(there, -1.45f, 1.55f) : there;
    const float pitch = std::atan2(to.y, glm::length(vec2(to.x, to.z)));
    for (int i : {waist, breast, neck, head}){
        const mat3 was = turns[i];
        hangOn(i);
        const float twist = i == waist ? 0.5f * (yaw + 0.30f) : i == breast ? yaw + 0.30f : i == neck ? yaw + 0.10f : yaw;
        const float nod = pitch * (i == waist ? 0.10f : i == breast ? 0.25f : i == neck ? 0.6f : 1.0f) + (i == head ? 0.0f : 0.05f * kicked);
        // the hips still move with his steps, the rest is quiet
        const mat3 quiet = i == neck || i == head ? mat3(1.0f) : between(was, mat3(1.0f), 0.6f);
        turns[i] = between(was, aroundY(twist) * aroundX(nod) * quiet, w);
    }
    if (carries > 0.0f) holdInSaddle(reins);
    else for (const Side& s : sides) for (int i : {s.upper, s.lower, s.hand}) hangOn(i);

    const Side& s = sides[1];
    const vec3 shoulder = joints[s.upper], elbow = joints[s.lower] - shoulder, handWas = joints[s.hand];
    // the sights are in front of his eyes: a bit higher than the shoulder and closer to the middle
    const vec3 ahead = glm::normalize(target - shoulder), side = glm::normalize(glm::cross(ahead, vec3(0.0f, 1.0f, 0.0f)));
    const vec2 aside = carries > 0.0f ? besideTheNeck(there) : vec2(-0.085f, 0.055f);
    const float forward = std::sqrt(0.465f * 0.465f - glm::dot(aside, aside)); // as far as the arm goes
    const vec3 wrist = shoulder + (ahead * (forward - 0.05f * kicked) + side * aside.x + vec3(0.0f, aside.y + 0.05f * kicked, 0.0f)) * size;
    const vec3 way = glm::normalize(target - wrist);
    const mat3 up = pointing(glm::normalize(way + vec3(0.0f, 0.34f * kicked, 0.0f)), {0.0f, 1.0f, 0.0f}) * glm::transpose(IN_HAND);
    const vec3 goal = glm::mix(handWas, wrist, w) + turns[breast] * vec3(0.05f, 0.0f, -0.10f) * std::sin(w * glm::pi<float>()) * size;
    setLimb(s.upper, s.lower, s.hand, between(turns[s.hand], up, w), shoulder, goal, glm::mix(elbow, vec3(0.55f, -0.8f, 0.1f), w));
}

// It lies in front of his breast, and the left hand puts one cartridge after the other into it
void GauchoPose::loadGun(float dt){
    loading += ((loads ? 1.0f : 0.0f) - loading) * (1.0f - std::exp(-9.0f * dt));
    loads = false;
    if (loading < 0.01f) return;
    const float w = glm::smoothstep(0.0f, 1.0f, loading), size = bones[hips].position.y / 0.946f;
    for (int i : {neck, head}){ // he looks at it
        const mat3 was = turns[i];
        hangOn(i);
        turns[i] = between(was, turns[breast] * aroundX(i == neck ? -0.25f : -0.55f), w);
    }
    const vec3 middle = joints[breast] + turns[breast] * vec3(0.04f, 0.06f, -0.34f) * size;
    const mat3 gun = turns[breast] * pointing({-0.62f, 0.42f, -0.66f}, {0.45f, 0.9f, 0.1f});
    const mat3 hands[2] = {turns[breast] * layHand(sides[0].hand, sides[0].lower, {0.85f, 0.25f, -0.45f}, {0.2f, 0.3f, 1.0f}), gun * glm::transpose(IN_HAND)};
    const float busy = std::sin(loadTime * 6.0f * glm::two_pi<float>());
    const vec3 to[2] = {middle + turns[breast] * vec3(-0.150f, -0.045f + 0.022f * busy, 0.015f + 0.02f * busy) * size, middle + turns[breast] * vec3(0.075f, -0.09f, 0.055f) * size};
    for (int i = 0; i < 2; ++i){
        const Side& s = sides[i];
        if (carries <= 0.0f) hangOn(s.upper);
        const vec3 elbow = joints[s.lower] - joints[s.upper];
        setLimb(s.upper, s.lower, s.hand, between(turns[s.hand], hands[i], w), joints[s.upper], glm::mix(joints[s.hand], to[i], w), glm::mix(elbow, turns[breast] * vec3(i ? 0.6f : -0.6f, -0.8f, 0.2f), w));
    }
}

// two fingers to the mouth
void GauchoPose::raiseHand(){
    const Side& s = sides[1];
    const float w = glm::smoothstep(0.0f, 0.32f, whistling) * glm::smoothstep(WHISTLE, WHISTLE - 0.35f, whistling);
    const vec3 mouth = joints[head] + turns[head] * vec3(0.005f, 0.005f, -0.125f), wrist = mouth + turns[head] * vec3(0.085f, -0.105f, -0.045f);
    const vec3 elbow = joints[s.lower] - joints[s.upper];
    // the hand continues the arm, now it points to the mouth
    const mat3 up = turning(bones[s.hand].position - bones[s.lower].position, mouth - wrist);
    const mat3 hand = glm::mat3_cast(glm::slerp(glm::quat_cast(turns[s.hand]), glm::quat_cast(up), w));
    // over the breast, not through it
    const vec3 to = glm::mix(joints[s.hand], wrist, w) + turns[breast] * vec3(0.12f, 0.0f, -0.10f) * std::sin(w * glm::pi<float>());
    setLimb(s.upper, s.lower, s.hand, hand, joints[s.upper], to, glm::mix(elbow, turns[breast] * vec3(0.5f, -0.7f, 0.25f), w));
}

glm::mat3 GauchoPose::layHand(int hand, int lower, vec3 fingers, vec3 palm) const{
    auto basis = [](vec3 along, vec3 up){
        along = glm::normalize(along);
        const vec3 across = glm::normalize(glm::cross(up, along));
        return mat3(along, across, glm::cross(along, across));
    };
    // the arms of the model hang down and the palms look back
    return basis(fingers, palm) * glm::transpose(basis(bones[hand].position - bones[lower].position, vec3(0.0f, 0.0f, 1.0f)));
}

// One hand goes down the neck again and again, the other one is at the cheek
void GauchoPose::strokeNeck(const Body& body, float dt){
    strokeTime += dt;
    const glm::mat4 toModel = glm::inverse(getModel(body));
    auto local = [&](vec3 world){ return vec3(toModel * glm::vec4(world, 1.0f)); };
    const float w = glm::smoothstep(0.0f, 1.0f, stroking);
    const vec3 from = local(mane.from), to = local(mane.to), cheek = local(mane.cheek), out = glm::normalize(mat3(toModel) * mane.out);
    // slowly down, and back through the air
    const float t = std::fmod(strokeTime / STROKE, 1.0f), down = 0.64f;
    const float along = t < down ? glm::smoothstep(0.0f, 1.0f, t / down) : 1.0f - glm::smoothstep(0.0f, 1.0f, (t - down) / (1.0f - down));
    const float away = t < down ? 0.0f : 0.07f * std::sin(glm::pi<float>() * (t - down) / (1.0f - down));

    // he leans towards the horse and looks at it
    const float sway = 0.05f * (along - 0.5f) * strokeSide;
    for (int i : {waist, breast, neck, head}){
        const mat3 was = turns[i];
        hangOn(i);
        const float part = i == waist ? 0.4f : i == breast ? 1.0f : i == neck ? 0.8f : 0.6f;
        turns[i] = glm::mat3_cast(glm::slerp(glm::quat(1, 0, 0, 0), glm::quat_cast(aroundY(sway + (i == head ? 0.22f * strokeSide : 0.0f)) * aroundX(-0.13f)), w * part)) * was;
    }
    const int rear = strokeSide < 0.0f ? 1 : 0; // the hand closer to the shoulder of the horse
    for (int i = 0; i < 2; ++i){
        const Side& s = sides[i];
        const vec3 handWas = joints[s.hand], elbowWas = joints[s.lower] - joints[s.upper];
        const glm::quat turnWas = glm::quat_cast(turns[s.hand]);
        const vec3 shoulder = joints[breast] + turns[breast] * (bones[s.upper].position - bones[breast].position);
        const bool strokes = i == rear;
        const vec3 skin = strokes ? glm::mix(from, to, along) : cheek;
        const vec3 up = glm::normalize(strokes ? 0.7f * glm::normalize(from - to) + vec3(0.0f, 0.9f, 0.0f) : 0.8f * glm::normalize(from - to) + vec3(0.0f, 0.4f, 0.0f));
        const vec3 fingers = glm::normalize(up - out * glm::dot(up, out) - out * 0.10f);
        const vec3 wrist = skin + out * (0.035f + away * (strokes ? 1.0f : 0.0f)) - fingers * 0.085f;
        const mat3 hand = glm::mat3_cast(glm::slerp(turnWas, glm::quat_cast(layHand(s.hand, s.lower, fingers, -out)), w));
        const vec3 elbow(i ? 0.45f : -0.45f, -0.9f, 0.1f);
        // on its way the hand comes from the front, not through the poncho
        const vec3 goal = glm::mix(handWas, wrist, w) + vec3(0.0f, 0.0f, -0.12f) * std::sin(w * glm::pi<float>());
        setLimb(s.upper, s.lower, s.hand, hand, shoulder, goal, glm::mix(elbowWas, elbow, w));
    }
}

/*
One foot into the stirrup, the hands on the withers, then the other leg over the back of the horse.
Getting off is the same backwards. It begins with how he stands there, whatever that is.
*/
void GauchoPose::climb(const Body& body, float up, const Saddle& saddle, float side){
    const glm::mat4 toModel = glm::inverse(getModel(body));
    auto local = [&](vec3 world){ return vec3(toModel * glm::vec4(world, 1.0f)); };
    // around the saddle: to that side, up and forwards
    const vec3 ahead(std::sin(saddle.heading), 0.0f, -std::cos(saddle.heading)), aside = vec3(-ahead.z, 0.0f, ahead.x) * side;
    auto at = [&](float out, float height, float forward){ return local(saddle.hips + aside * out + vec3(0, 1, 0) * height + ahead * forward); };
    auto smooth = [&](float a, float b){ return glm::smoothstep(a, b, up); };
    auto path = [](float t, vec3 a, vec3 b, vec3 c, vec3 d){ // through all four, t = 0..3
        const vec3 p[] = {2.0f * a - b, a, b, c, d, 2.0f * d - c};
        const int i = glm::clamp((int)t, 0, 2);
        const float f = t - i;
        const vec3 &p0 = p[i], &p1 = p[i + 1], &p2 = p[i + 2], &p3 = p[i + 3];
        return 0.5f * (2.0f * p1 + f * (p2 - p0) + f * f * (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) + f * f * f * (3.0f * p1 - p0 - 3.0f * p2 + p3));
    };
    const int first = side < 0.0f ? 0 : 1, second = 1 - first;

    vec3 footWas[2], handWas[2];
    for (int i = 0; i < 2; ++i){ footWas[i] = joints[sides[i].foot]; handWas[i] = joints[sides[i].hand]; }
    const mat3 footTurn[2] = {turns[sides[0].foot], turns[sides[1].foot]}, handTurn[2] = {turns[sides[0].hand], turns[sides[1].hand]};
    const vec3 hipsWas = joints[hips];

    // --- the body
    const float rising = 3.0f * smooth(0.14f, 1.0f);
    const vec3 seat = local(saddle.hips);
    joints[hips] = path(rising, hipsWas, at(0.36f, -0.10f, -0.04f), at(0.10f, 0.20f, 0.02f), seat);
    const float along = body.heading - saddle.heading; // the horse looks that much further to the left
    const float faces = std::remainder(along, glm::two_pi<float>()) * smooth(0.15f, 0.85f);
    const float bent = 0.55f * smooth(0.10f, 0.45f) * (1.0f - smooth(0.60f, 1.0f));
    const float over = 0.22f * smooth(0.25f, 0.5f) * (1.0f - smooth(0.6f, 0.95f)) * -side; // towards the horse
    auto turnBy = [&](float part){ return aroundY(faces) * aroundZ(-over * part) * aroundX(-bent * part); };
    for (int i : {hips, waist, breast, neck, head}){
        const mat3 was = turns[i];
        const float part = i == hips ? 0.8f : i == head ? 0.35f : 1.0f;
        if (i != hips) hangOn(i);
        turns[i] = turnBy(part) * was;
    }
    for (const Side& s : sides) for (int i : {s.upper, s.thigh}) hangOn(i);

    // --- the legs
    const mat3 inSaddle = aroundY(std::remainder(along, glm::two_pi<float>()));
    for (int i = 0; i < 2; ++i){
        const Side& s = sides[i];
        vec3 to = local(saddle.foot[i]);
        float t;
        if (i == first){
            t = smooth(0.0f, 0.24f);
            to = glm::mix(footWas[i], to, t) + vec3(0.0f, 0.14f * std::sin(t * glm::pi<float>()), 0.0f);
        }
        else {
            t = smooth(0.26f, 0.98f);
            to = path(3.0f * t, footWas[i], at(0.42f, -0.28f, -0.62f), at(-0.28f, 0.22f, -0.60f), to);
        }
        const mat3 foot = glm::mat3_cast(glm::slerp(glm::quat_cast(footTurn[i]), glm::quat_cast(inSaddle), t));
        const vec3 standing = turns[hips] * vec3(0.0f, 0.0f, -1.0f), sitting = local(saddle.knee[i]) - 0.5f * (seat + local(saddle.foot[i]));
        setLimb(s.thigh, s.calf, s.foot, foot, joints[s.thigh], to, glm::mix(standing, glm::normalize(sitting), smooth(0.55f, 1.0f)));
        hangOn(s.toes);
        turns[s.toes] = foot;
    }

    // --- the hands
    for (int i = 0; i < 2; ++i){
        const Side& s = sides[i];
        const float grab = smooth(i == first ? 0.0f : 0.08f, i == first ? 0.2f : 0.3f), leave = smooth(0.78f, 1.0f);
        const vec3 hold = i == first ? at(0.03f, 0.13f, 0.40f) : at(0.06f, 0.11f, 0.24f);
        const vec3 to = glm::mix(glm::mix(handWas[i], hold, grab), local(saddle.hand[i]), leave);
        const vec3 out = turns[breast] * vec3(i ? 0.5f : -0.5f, -0.6f, 0.6f);
        setLimb(s.upper, s.lower, s.hand, handTurn[i], joints[s.upper], to, out);
        turns[s.hand] = glm::mat3_cast(glm::slerp(glm::quat_cast(handTurn[i]), glm::quat_cast(turns[s.lower]), grab));
    }
}
