#include "horse_pose.h"
#include "engine_consts.h"
#include "limbs.h"
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>

namespace {
    using glm::vec2;
    using glm::vec3;
    using glm::mat3;
    using namespace Limbs;

    // like aroundX, in the plane of a leg: (y, z)
    vec2 turned(vec2 v, float a){
        const float s = std::sin(a), c = std::cos(a);
        return {v.x * c - v.y * s, v.x * s + v.y * c};
    }
    float angle(vec2 from, vec2 to){ return std::atan2(from.x * to.y - from.y * to.x, glm::dot(from, to)); }
    vec2 side(vec3 v){ return {v.y, v.z}; }

    float fract(float x){ return x - std::floor(x); }
    float smooth(float a, float b, float x){ return glm::smoothstep(a, b, x); }

    // The middle joint between a and c, which are that far away from it. towards tells which one of the two
    vec2 middle(vec2 a, vec2 c, float ab, float bc, vec2 towards){
        const vec2 way = c - a;
        const float d = std::max(glm::length(way), 1e-4f);
        const float along = glm::clamp((d * d + ab * ab - bc * bc) / (2.0f * d), -ab, ab);
        const float across = std::sqrt(std::max(ab * ab - along * along, 0.0f));
        const vec2 dir = way / d, normal(-dir.y, dir.x);
        return a + dir * along + normal * (glm::dot(normal, towards) >= 0.0f ? across : -across);
    }

    const vec3 LIPS(0.0f, -0.575f, -0.375f); // from the joint of the head

    const float WALK_OFFSETS[]   = {0.0f, 0.50f, 0.25f, 0.75f}; // one after the other
    const float TROT_OFFSETS[]   = {0.0f, 0.50f, 0.50f, 1.00f}; // always two across
    const float GALLOP_OFFSETS[] = {0.0f, 0.13f, 0.36f, 0.50f}; // then all are in the air
}

HorsePose::HorsePose(const std::vector<HorseModel::Bone>& b)
    :bones(b), joints(b.size(), vec3(0.0f)), turns(b.size(), mat3(1.0f)), matrices(b.size(), glm::mat4(1.0f))
{
    if (bones.empty()) return;
    pelvis = find("Pelvis"); loin = find("Loin"); chest = find("Chest"); head = find("Head");
    neck[0] = find("Neck1"); neck[1] = find("Neck2"); neck[2] = find("Neck3");
    ear[0] = find("EarL"); ear[1] = find("EarR");
    for (int i = 0; i < 4; ++i) tail[i] = find(("Tail" + std::to_string(i + 1)).c_str());
    for (int leg = 0; leg < LEGS; ++leg){
        const std::string s = leg % 2 ? "R" : "L";
        const char* front[] = {"Scapula", "Humerus", "Forearm", "FrontCannon", "FrontPastern", "FrontHoof"};
        const char* hind[]  = {"Femur", "Tibia", "HindCannon", "HindPastern", "HindHoof", "HindHoof"};
        for (int i = 0; i < 6; ++i) legs[leg].b[i] = find(((leg >= FRONT_LEFT ? front : hind)[i] + s).c_str());
    }
    hips = find("Hips"); waist = find("Waist"); breast = find("Breast"); face = find("Face");
    for (int i = 0; i < 2; ++i){
        const std::string s = i ? "R" : "L";
        sides[i] = {find(("UpperArm" + s).c_str()), find(("LowerArm" + s).c_str()), find(("Hand" + s).c_str()),
                    find(("Thigh" + s).c_str()), find(("Calf" + s).c_str()), find(("Foot" + s).c_str())};
    }
}

int HorsePose::find(const char* name) const{
    for (size_t i = 0; i < bones.size(); ++i) if (bones[i].name == name) return (int)i;
    std::cerr << "The horse has no bone " << name << std::endl;
    return 0;
}

glm::mat4 HorsePose::getModel(const Body& body){
    return glm::rotate(glm::translate(glm::mat4(1.0f), body.position), -body.heading, Y_AXIS);
}

glm::vec3 HorsePose::getJoint(const Body& body, const std::string& name) const{
    for (size_t i = 0; i < bones.size(); ++i)
        if (bones[i].name == name) return vec3(getModel(body) * glm::vec4(joints[i], 1.0f));
    return body.position;
}

glm::vec3 HorsePose::getLips(const Body& body) const{
    if (bones.empty()) return body.position;
    return vec3(getModel(body) * glm::vec4(joints[head] + turns[head] * LIPS, 1.0f));
}

std::vector<glm::mat4> HorsePose::getMatrices(const Body& body, vec3 reins) const{
    std::vector<glm::mat4> moved = matrices;
    if (bones.empty()) return moved;
    const vec3 there(glm::inverse(getModel(body)) * glm::vec4(reins, 1.0f));
    for (int i = 0; i < 2; ++i){
        const int hand = sides[i].hand;
        moved[hand] = glm::translate(glm::mat4(1.0f), there - joints[hand] + vec3(i ? 0.02f : -0.02f, 0.0f, 0.0f)) * matrices[hand];
    }
    return moved;
}

bool HorsePose::gulped(){
    const bool now = swallowed;
    swallowed = false;
    return now;
}

bool HorsePose::stepped(Step& step){
    if (steps.empty()) return false;
    step = steps.back();
    steps.pop_back();
    return true;
}

// ------------------------------------------------------------------------- the hooves

float HorsePose::period(float speed) const{
    struct Key{ float speed, seconds; };
    static const Key keys[] = {{0.0f, 1.45f}, {0.8f, 1.25f}, {1.7f, 1.05f}, {2.6f, 0.86f}, {4.0f, 0.70f}, {6.0f, 0.60f}, {9.0f, 0.52f}, {14.0f, 0.46f}};
    speed = std::fabs(speed);
    for (size_t i = 1; i < sizeof(keys) / sizeof(keys[0]); ++i)
        if (speed < keys[i].speed)
            return glm::mix(keys[i - 1].seconds, keys[i].seconds, (speed - keys[i - 1].speed) / (keys[i].speed - keys[i - 1].speed));
    return 0.46f;
}

glm::vec3 HorsePose::home(int leg) const{
    const vec3 hoof = bones[legs[leg].b[leg >= FRONT_LEFT ? 5 : 4]].position;
    // the faster it is, the closer they come to the line below the middle
    return {hoof.x * glm::mix(1.0f, 0.55f, std::max(0.45f * trotting, galloping)), 0.0f, hoof.z};
}

// where the hoof will be needed in the middle of its time on the ground
void HorsePose::land(int leg, const Body& body, const Ground& ground, float after){
    const float standing = moving * duty * period(body.speed) * 0.5f;
    const float later = after + standing;
    const float heading = body.heading + body.turn * later, between = body.heading + body.turn * later * 0.5f;
    const vec3 h = home(leg);
    const vec2 ahead(std::sin(heading), -std::cos(heading)), right(-ahead.y, ahead.x), way(std::sin(between), -std::cos(between));
    const vec2 p = vec2(body.position.x, body.position.z) + way * (body.speed * later) + right * h.x - ahead * h.z;
    feet[leg].to = {p.x, ground(p), p.y};
    feet[leg].slope = std::atan((ground(p + ahead * 0.15f) - ground(p - ahead * 0.15f)) / 0.3f);
}

void HorsePose::place(const Body& body, const Ground& ground){
    if (bones.empty()) return;
    moving = trotting = galloping = grazing = idle = lowered = dripping = gulp = bend = braking = pitch = bob = lastSpeed = 0.0f;
    hair = hairVelocity = glm::vec3(0.0f);
    gait = WALK;
    cycle = 0.0f;
    duty = 0.62f;
    std::copy(WALK_OFFSETS, WALK_OFFSETS + LEGS, offsets);
    steps.clear();
    for (int i = 0; i < LEGS; ++i){
        feet[i] = Foot{};
        land(i, body, ground, 0.0f);
        feet[i].at = feet[i].from = feet[i].to;
    }
    solve(body, ground);
}

void HorsePose::moveFeet(float dt, const Body& body, const Ground& ground){
    const float T = period(std::max(std::fabs(body.speed), 1.1f * std::fabs(body.turn)));
    const bool walking = std::fabs(body.speed) > 0.12f || std::fabs(body.turn) > 0.12f;

    // changes with some reserve, so it doesn't go back and forth between two of them
    if (gait == WALK && body.speed > 2.7f) gait = TROT;
    else if (gait == TROT && body.speed > 6.3f) gait = GALLOP;
    else if (gait == GALLOP && body.speed < 5.5f) gait = TROT;
    else if (gait == TROT && body.speed < 2.2f) gait = WALK;

    if (walking) cycle += dt / T;
    const float* wanted = gait == WALK ? WALK_OFFSETS : gait == TROT ? TROT_OFFSETS : GALLOP_OFFSETS;
    for (int i = 0; i < LEGS; ++i) // slower than the cycle, no leg may run backwards
        offsets[i] += glm::clamp(wanted[i] - offsets[i], -0.55f * dt / T, 0.45f * dt / T);
    const float wantedDuty = gait == WALK ? 0.62f : gait == TROT ? glm::mix(0.50f, 0.38f, smooth(2.6f, 6.0f, body.speed))
                                                                 : glm::mix(0.32f, 0.21f, smooth(5.5f, 13.0f, body.speed));
    duty += (wantedDuty - duty) * (1.0f - std::exp(-5.0f * dt));

    int lifted = 0;
    for (const Foot& f : feet) lifted += f.swinging;

    for (int i = 0; i < LEGS; ++i){
        Foot& f = feet[i];
        const float phase = fract(cycle - offsets[i]);
        const vec3 h = home(i);
        const vec2 ahead(std::sin(body.heading), -std::cos(body.heading)), right(-ahead.y, ahead.x);
        const vec2 below = vec2(body.position.x, body.position.z) + right * h.x - ahead * h.z;
        const float away = glm::distance(below, vec2(f.at.x, f.at.z));

        if (!f.swinging){
            f.stand = glm::clamp(phase / duty, 0.0f, 1.0f);
            bool lift = false;
            float duration = 0.42f;
            if (walking && phase >= duty && phase < 0.93f){
                lift = true;
                duration = std::max((1.0f - phase) * T, 0.16f);
            }
            else if (away > 0.95f){ lift = true; duration = 0.22f; }       // it can't reach any further
            else if (!walking && away > 0.12f && lifted == 0) lift = true; // sorts its legs
            if (lift){
                f.swinging = true;
                f.duration = duration;
                f.swing = -dt / duration; // it begins now, at the end of this step
                f.from = f.at;
                ++lifted;
            }
        }
        if (f.swinging){
            const float ago = std::max((f.swing - 1.0f) * f.duration + dt, 0.0f); // if it lands now
            f.swing = std::min(f.swing + dt / f.duration, 1.0f);
            f.stand = 0.0f;
            const float left = (1.0f - f.swing) * f.duration;
            if (left > 0.03f || f.swing <= dt / f.duration) land(i, body, ground, left);
            const float s = f.swing, slow = s * s * s * (s * (s * 6.0f - 15.0f) + 10.0f);
            const float x = glm::mix(s, slow, 0.55f);
            f.at = glm::mix(f.from, f.to, x);
            const bool front = i >= FRONT_LEFT;
            const float high = (front ? 0.11f : 0.09f) + (front ? 0.13f : 0.08f) * trotting + (front ? 0.20f : 0.16f) * galloping;
            const float up = std::sin(glm::pi<float>() * std::pow(s, 0.85f));
            f.lift = high * up * glm::mix(0.6f, 1.0f, moving);
            // over what is between the two places
            const float bump = ground({f.at.x, f.at.z});
            f.at.y = std::max(f.at.y, bump);
            if (f.swing >= 1.0f){
                f.swinging = false;
                f.at = f.to;
                f.lift = 0.0f;
                steps.push_back({f.at, glm::clamp(0.25f + 0.06f * std::fabs(body.speed), 0.0f, 1.0f) * glm::mix(0.5f, 1.0f, moving), ago});
                if (steps.size() > 16) steps.erase(steps.begin());
            }
        }
    }
}

bool HorsePose::pat(){
    if (patting < PATS || gait == GALLOP || lowered > 0.0f) return false;
    patting = 0.0f;
    return true;
}

glm::vec3 HorsePose::getSkin(const Body& body, const std::string& bone, glm::vec3 rest) const{
    if (bones.empty()) return body.position;
    return vec3(getModel(body) * matrices[find(bone.c_str())] * glm::vec4(rest, 1.0f));
}

void HorsePose::update(float dt, const Body& body, const Ground& ground){
    if (bones.empty() || dt <= 0.0f) return;
    auto approach = [dt](float rate){ return 1.0f - std::exp(-rate * dt); };
    time += dt;
    for (Step& step : steps) step.ago += dt; // still waiting to be heard
    const float speed = std::fabs(body.speed);
    moving    += (smooth(0.1f, 1.2f, std::max(speed, std::fabs(body.turn))) - moving) * approach(6.0f);
    trotting  += ((gait == TROT ? 1.0f : 0.0f) - trotting) * approach(4.0f);
    galloping += ((gait == GALLOP ? 1.0f : 0.0f) - galloping) * approach(4.0f);
    bend      += (glm::clamp(body.turn, -1.2f, 1.2f) - bend) * approach(4.0f);
    const float acceleration = glm::clamp((body.speed - lastSpeed) / dt, -8.0f, 8.0f);
    braking += (acceleration - braking) * approach(4.0f);
    lastSpeed = body.speed;
    idle = moving < 0.05f ? idle + dt : 0.0f;
    // Water within reach: it drinks for a while, looks around and drinks again. The head comes up at once when it has to go
    const float pause = std::fmod(std::max(idle - 1.4f, 0.0f), 52.0f);
    drinks = idle > 1.4f && reaches && (pause < 14.0f || (pause > 21.0f && pause < 32.0f));
    lowered = glm::clamp(lowered + (drinks ? dt / 1.7f : -dt / glm::mix(1.5f, 0.6f, moving)), 0.0f, 1.0f);
    if (lowered >= 1.0f){
        dripping = 1.0f;
        gulp += dt / GULP;
        if (gulp >= 1.0f){ gulp -= 1.0f; swallowed = true; }
    }
    else dripping = std::max(dripping - dt / 3.5f, 0.0f);
    // nobody holds the reins, and the grass looks good
    const bool eats = !body.alert && !reaches && idle > 5.0f && std::fmod(idle, 34.0f) > 9.0f;
    grazing += ((eats ? 1.0f : 0.0f) - grazing) * approach(1.3f);
    enjoys += ((body.petted != 0.0f ? 1.0f : 0.0f) - enjoys) * approach(1.6f);
    friendly += (body.petted - friendly) * approach(1.6f);
    watching += (glm::clamp(body.watch, -1.5f, 1.5f) - watching) * approach(2.6f);
    raised += (body.wary - raised) * approach(3.0f);
    patting += dt;
    waving += dt;
    looking += (wantedLook - looking) * approach(4.0f);
    wantedLook = 0.0f;

    const float before = bob;
    moveFeet(dt, body, ground);
    solve(body, ground);
    // Is there water where the mouth would be? It decides that once, and not again with every wave
    if (idle < 1.2f) reaches = false;
    else if (!reaches && lowered <= 0.0f) reaches = lowest < body.calm - body.position.y && bottom < body.calm - body.position.y - 0.06f;

    // the hair swings on a soft spring
    const float rising = glm::clamp((bob - before) / dt, -1.5f, 1.5f);
    const glm::vec3 wanted(-0.06f * bend, -0.15f * rising + 0.045f * galloping, std::min(0.011f * body.speed, 0.13f) - 0.012f * glm::clamp(braking, -4.0f, 4.0f));
    for (int i = 0; i < 4; ++i){
        const float h = std::min(dt, 0.1f) / 4.0f;
        hairVelocity += ((wanted - hair) * 130.0f - hairVelocity * 8.0f) * h;
        hair += hairVelocity * h;
    }
}

// ------------------------------------------------------------------------- the bones

void HorsePose::setBone(int i, glm::vec3 position, const glm::mat3& rotation){
    joints[i] = position;
    turns[i] = rotation;
    glm::mat4 m(rotation);
    m[3] = glm::vec4(position - rotation * bones[i].position, 1.0f);
    matrices[i] = m;
}

void HorsePose::solve(const Body& body, const Ground& ground){
    auto rest = [this](int i){ return bones[i].position; };
    // position of a joint that hangs on another one
    auto follow = [&](int child, int parent, const mat3& r){ return joints[parent] + r * (rest(child) - rest(parent)); };
    const float turn = glm::two_pi<float>(), c = cycle * turn;
    const float still = 1.0f - moving, breath = std::sin(time * 1.5f);

    // In the walk and the trot the back goes up and down twice in every round. In the gallop it rocks once:
    // up in front when the hind legs push, down when the front legs catch it
    const float walks = moving * (1.0f - trotting) * (1.0f - galloping);
    bob = -0.015f - 0.02f * moving - 0.02f * trotting - 0.045f * galloping
        + walks * 0.017f * std::cos(2.0f * c - 0.8f)
        + moving * trotting * 0.042f * std::cos(2.0f * (c - (offsets[HIND_LEFT] + 0.5f * duty) * turn) + glm::pi<float>())
        + moving * galloping * 0.072f * std::cos(c - 0.86f * turn) + 0.003f * still * breath;
    pitch = walks * 0.012f * std::cos(2.0f * c) + moving * galloping * 0.105f * std::cos(c - 0.13f * turn)
          + 0.012f * glm::clamp(braking, -5.0f, 4.0f) * moving - 0.08f * getDrinking(); // it leans down to the water
    const float flex = moving * galloping * 0.16f * std::cos(c - 0.90f * turn); // the back is round when the legs come together
    const float lean = -0.055f * glm::clamp(bend * body.speed, -7.0f, 7.0f) * 0.5f;
    const float sway = walks * 0.034f * std::sin(c - 0.6f) + 0.010f * still * std::sin(time * 0.37f); // the weight goes from side to side

    const mat3 back = aroundX(body.slope * 0.85f + pitch) * aroundZ(lean - body.tilt * 0.45f + sway);
    const vec3 pivot(0.0f, 1.25f, 0.08f);
    auto onBack = [&](vec3 p){ return pivot + vec3(sway * 0.35f, bob, 0.0f) + back * (p - pivot); };

    setBone(loin, onBack(rest(loin)), back);
    const mat3 croup = back * aroundY(bend * 0.09f + walks * 0.055f * std::cos(c) + 0.02f * trotting * std::cos(c)) * aroundX(-flex * 1.25f)
                     * aroundZ(walks * 0.075f * std::sin(c) + 0.03f * trotting * std::sin(c) + 0.025f * still * std::sin(time * 0.37f));
    setBone(pelvis, follow(pelvis, loin, croup), croup);
    const mat3 ribs = back * aroundY(-bend * 0.05f - walks * 0.035f * std::cos(c)) * aroundX(-flex * 0.35f) * aroundZ(-walks * 0.030f * std::sin(c - 1.2f));
    setBone(chest, onBack(rest(chest)), ribs);

    // --- neck and head. They nod against the movement of the body
    const float nod = walks * 0.120f * std::cos(2.0f * c + 0.6f) + moving * trotting * 0.035f * std::cos(2.0f * c)
                    + moving * galloping * 0.18f * std::cos(c - 0.05f * turn) + 0.02f * std::sin(time * 0.53f) + 0.012f * std::sin(time * 1.37f);
    const float look = still * (1.0f - grazing) * (1.0f - getDrinking()) * (1.0f - 0.85f * enjoys) * (1.0f - 0.8f * raised) * (0.22f * std::sin(time * 0.31f) + 0.13f * std::sin(time * 0.83f + 1.0f)) - walks * 0.05f * std::cos(c + 0.5f) + 0.03f * moving * std::sin(time * 0.61f);
    const float up = glm::mix(glm::mix(0.36f, 0.24f, moving), 0.30f, trotting) * (1.0f - 0.45f * galloping) - 0.9f * pitch - 0.45f * body.slope + 0.22f * raised * still;
    const float chew = grazing * 0.03f * std::sin(time * 7.0f);
    // the head sinks a little when somebody is nice to it, and comes closer to him
    const float sinks = enjoys * (0.13f + 0.02f * std::sin(time * 0.9f));
    const float raise[] = {glm::mix(up * 0.75f + nod - sinks, -0.86f, grazing), glm::mix(up * 0.45f + nod * 0.4f - sinks, -0.52f, grazing),
                           glm::mix(up * 0.05f, -0.22f, grazing), glm::mix(-up * 0.75f - nod * 0.7f + 1.2f * sinks, 0.62f + chew, grazing)};
    const float side = -bend * 0.13f - look * 0.33f - watching * 0.27f * (1.0f - grazing) + grazing * 0.10f * std::sin(time * 0.4f);
    const float aside[] = {side, side - 0.04f * friendly, side - 0.10f * friendly, -bend * 0.10f - look * 0.3f - watching * 0.22f * (1.0f - grazing) - 0.16f * friendly};
    solveNeck(body, ground, ribs, raise, aside);
    const mat3 skull = turns[head];
    for (int i = 0; i < 2; ++i){
        const float s = i ? 1.0f : -1.0f;
        // they listen to all sides, and lie back in the gallop
        const float listen = std::sin(time * 0.7f + 2.4f * i) * std::sin(time * 0.43f + i), twitch = std::pow(std::max(std::sin(time * 1.1f + 2.0f * i), 0.0f), 24.0f);
        // and they move with every gulp
        const float swallow = lowered >= 1.0f ? std::pow(std::sin(glm::pi<float>() * gulp), 6.0f) : 0.0f;
        const mat3 e = skull * aroundY(-s * (1.0f - raised) * (0.35f * listen + 0.4f * twitch) * (1.0f - 0.7f * galloping) * (1.0f - 0.7f * enjoys) - s * 0.45f * enjoys) * aroundX(-0.55f * galloping - 0.22f * enjoys - 0.05f - 0.30f * swallow);
        setBone(ear[i], follow(ear[i], head, skull), e);
    }

    // --- the tail streams behind and swings from side to side
    const float streams = 0.10f + 0.20f * trotting + 0.62f * galloping;
    mat3 r = croup;
    int parent = pelvis;
    for (int i = 0; i < 4; ++i){
        const mat3 before = r;
        const float late = 0.75f * i, swish = std::pow(std::max(std::sin(time * 0.62f), 0.0f), 6.0f) * still;
        const float wave = moving * (0.045f * trotting + 0.13f * galloping) * std::sin(c - 1.0f - late) + 0.03f * moving * std::sin(2.0f * c - late);
        const float across = (0.07f * moving * std::sin(c - late) + 0.30f * swish * std::sin(time * 3.6f - late) + 0.03f * std::sin(time * 0.9f - late)
                           + bend * 0.07f) * (i ? 1.0f : 0.45f);
        const float bow = (i == 0 ? 0.75f : i == 1 ? 0.35f : -0.22f) * streams - (i == 0 ? 0.75f * (body.slope * 0.85f + pitch - flex * 1.25f) : 0.0f);
        r = r * aroundZ(across) * aroundX(-bow - wave);
        setBone(tail[i], follow(tail[i], parent, before), r);
        parent = tail[i];
    }

    for (int i = 0; i < LEGS; ++i) i >= FRONT_LEFT ? solveFront(i, body) : solveHind(i, body);
    solveRider(body);
}

// Neck and head hang on the chest. raise: how much every joint turns up, aside: to the left
void HorsePose::solveNeck(const Body& body, const Ground& ground, const glm::mat3& ribs, const float raise[4], const float aside[4]){
    const int joint[] = {neck[0], neck[1], neck[2], head};
    auto lay = [&](const float (&up)[4], float stretch){ // returns the height of the lips
        mat3 r = ribs;
        int parent = chest;
        for (int i = 0; i < 4; ++i){
            const vec3 position = joints[parent] + r * (bones[joint[i]].position - bones[parent].position) * (i ? 1.0f + 0.10f * stretch : 1.0f);
            r = r * aroundY(aside[i]) * aroundX(up[i]);
            setBone(joint[i], position, r);
            parent = joint[i];
        }
        return (joints[head] + r * LIPS).y;
    };
    // The more the neck goes down, the more the head has to bend forwards, so that the face stays like that
    auto reach = [&](float down, float (&up)[4]){
        up[0] = glm::mix(0.25f, -1.20f, down); up[1] = glm::mix(0.12f, -0.56f, down); up[2] = glm::mix(0.0f, -0.24f, down);
        const float above = std::atan2(ribs[1].z, ribs[1].y); // the ribs are already turned that much
        up[3] = glm::clamp(-0.10f - (above + up[0] + up[1] + up[2]), -0.6f, 1.20f);
    };
    float drink[4];
    reach(1.0f, drink);
    lowest = lay(drink, 1.0f);
    float down = 0.0f;
    if (lowered > 0.0f || idle > 1.0f){
        // the lips just below the surface, and they move a little. Sometimes a wave goes back, then they wait above the ground
        const float wanted = body.water - body.position.y - 0.025f + 0.006f * std::sin(glm::two_pi<float>() * gulp);
        const glm::mat4 model = getModel(body);
        float lo = 0.0f, hi = 1.0f;
        for (int i = 0; i < 14; ++i){
            const float m = 0.5f * (lo + hi);
            reach(m, drink);
            const float height = lay(drink, m);
            target = joints[head] + turns[head] * LIPS;
            const vec3 there = vec3(model * glm::vec4(target, 1.0f));
            bottom = ground({there.x, there.z}) - body.position.y;
            (height > std::max(wanted, bottom + 0.02f) ? lo : hi) = m;
        }
        down = lo;
    }
    float up[4];
    for (int i = 0; i < 4; ++i) up[i] = glm::mix(raise[i], drink[i], getDrinking());
    lay(up, down * getDrinking());
}

namespace {
    // hoof and pastern of one leg, seen from the side. Angles: the hoof rolls over its toe, then it folds back
    struct Hoof{ float hoof, pastern; };
    Hoof hoofAngles(bool front, bool swinging, float swing, float stand, float moving, float galloping){
        Hoof h{0.0f, 0.0f};
        const float rollOver = (front ? 0.55f : 0.70f) + 0.25f * galloping;
        if (!swinging){
            const float roll = glm::smoothstep(0.62f, 1.0f, stand) * rollOver * moving;
            h.hoof = -roll;
            h.pastern = 0.20f * std::sin(glm::pi<float>() * std::min(stand * 1.15f, 1.0f)) * moving * (0.7f + 0.8f * galloping) - roll * 0.75f; // it sinks
        }
        else {
            const float fold = std::sin(glm::pi<float>() * std::pow(swing, 0.62f));
            const float leave = 1.0f - glm::smoothstep(0.0f, 0.45f, swing);
            const float most = ((front ? 0.95f : 0.62f) + 0.55f * galloping) * glm::mix(0.45f, 1.0f, moving);
            h.hoof = -rollOver * leave * moving - most * fold + 0.10f * glm::smoothstep(0.6f, 0.9f, swing) * glm::smoothstep(1.0f, 0.9f, swing);
            h.pastern = -rollOver * 0.75f * leave * moving - most * 0.78f * fold;
        }
        return h;
    }
}

void HorsePose::solveFront(int leg, const Body& body){
    const int* b = legs[leg].b; // scapula, humerus, forearm, cannon, pastern, hoof
    vec3 rest[6];
    for (int i = 0; i < 6; ++i) rest[i] = bones[b[i]].position;
    const Foot& f = feet[leg];
    const Hoof angles = hoofAngles(true, f.swinging, f.swing, f.stand, moving, galloping);

    // --- from the ground upwards, in the model
    const float yaw = body.heading;
    const vec3 w = f.at + vec3(0.0f, f.lift, 0.0f) - body.position;
    const vec3 g(std::cos(yaw) * w.x + std::sin(yaw) * w.z, w.y, -std::sin(yaw) * w.x + std::cos(yaw) * w.z);
    const mat3 hoofTurn = aroundX(f.slope + angles.hoof), pasternTurn = aroundX(f.slope * 0.6f + angles.pastern);
    const vec3 toe(0.0f, -rest[5].y, -0.10f); // seen from the joint in the hoof
    const vec3 joint = g + aroundX(f.slope) * vec3(0.0f, 0.0f, toe.z) - hoofTurn * toe;
    const vec3 fetlock = joint - pasternTurn * (rest[5] - rest[4]);

    // --- the shoulder blade moves on the ribs, the leg hangs on it. First into the plane of the leg
    const mat3& ribs = turns[chest];
    const vec3 top = joints[chest] + ribs * (rest[0] - bones[chest].position);
    vec3 t = glm::transpose(ribs) * (fetlock - top);
    const vec3 t0 = rest[4] - rest[0];
    const float out = std::atan2(t.x, -t.y) - std::atan2(t0.x, -t0.y);
    t = aroundZ(-out) * t;
    const vec2 target = side(t);
    const float reachZ = target.y - side(t0).y; // negative: in front

    const vec2 H0 = side(rest[1] - rest[0]), HE0 = side(rest[2] - rest[1]), EK0 = side(rest[3] - rest[2]), KF0 = side(rest[4] - rest[3]);
    const float a = glm::length(HE0), upper = glm::length(EK0), lower = glm::length(KF0), straight = (upper + lower) * 0.998f;
    const float swung = glm::clamp(-reachZ * 0.48f, -0.36f, 0.27f);
    const vec2 H = turned(H0, swung);

    // on the ground the knee is straight, in the air it bends as much as the lifted hoof needs
    float air = 0.0f;
    if (f.swinging) air = smooth(0.0f, 0.22f, f.swing) * smooth(1.0f, 0.80f, f.swing);
    const float folded = swung + glm::clamp(-reachZ * 0.45f, -0.30f, 0.40f) - 0.30f * air;
    const float bent = glm::distance(target, H + turned(HE0, folded));
    float length = glm::clamp(glm::mix(straight, bent, air), 0.30f, straight);
    const float d = glm::distance(target, H);
    length = glm::clamp(length, std::fabs(d - a) + 1e-3f, straight); // the elbow stays where it can be
    const vec2 E = middle(H, target, a, length, vec2(0.0f, 1.0f));
    vec2 end = target;
    if (glm::distance(E, target) > straight) end = E + glm::normalize(target - E) * straight;
    const vec2 K = middle(E, end, upper, lower, vec2(0.0f, -1.0f));

    const mat3 plane = ribs * aroundZ(out);
    auto place = [&](int i, vec2 before, vec2 now, vec3 position){ setBone(b[i], position, plane * aroundX(angle(before, now))); };
    place(0, H0, H, top);
    auto next = [&](int i){ return joints[b[i - 1]] + turns[b[i - 1]] * (rest[i] - rest[i - 1]); };
    place(1, HE0, E - H, next(1));
    place(2, EK0, K - E, next(2));
    place(3, KF0, end - K, next(3));
    setBone(b[4], next(4), pasternTurn);
    setBone(b[5], next(5), hoofTurn);
}

void HorsePose::solveHind(int leg, const Body& body){
    const int* b = legs[leg].b; // femur, tibia, cannon, pastern, hoof
    vec3 rest[5];
    for (int i = 0; i < 5; ++i) rest[i] = bones[b[i]].position;
    const Foot& f = feet[leg];
    const Hoof angles = hoofAngles(false, f.swinging, f.swing, f.stand, moving, galloping);

    const float yaw = body.heading;
    const vec3 w = f.at + vec3(0.0f, f.lift, 0.0f) - body.position;
    const vec3 g(std::cos(yaw) * w.x + std::sin(yaw) * w.z, w.y, -std::sin(yaw) * w.x + std::cos(yaw) * w.z);
    const mat3 hoofTurn = aroundX(f.slope + angles.hoof), pasternTurn = aroundX(f.slope * 0.6f + angles.pastern);
    const vec3 toe(0.0f, -rest[4].y, -0.12f);
    const vec3 joint = g + aroundX(f.slope) * vec3(0.0f, 0.0f, toe.z) - hoofTurn * toe;
    const vec3 fetlock = joint - pasternTurn * (rest[4] - rest[3]);

    const mat3& croup = turns[pelvis];
    const vec3 hip = joints[pelvis] + croup * (rest[0] - bones[pelvis].position);
    vec3 t = glm::transpose(croup) * (fetlock - hip);
    const vec3 t0 = rest[3] - rest[0];
    const float out = std::atan2(t.x, -t.y) - std::atan2(t0.x, -t0.y);
    t = aroundZ(-out) * t;
    const vec2 target = side(t);

    // Stifle and hock are connected by tendons, they always bend together. So the thigh stays parallel to
    // the lower leg, and the bone between them turns
    const vec2 thigh = side(rest[1] - rest[0]), shank = side(rest[2] - rest[1]), cannon = side(rest[3] - rest[2]);
    auto shape = [&](float bent){ return thigh + turned(shank, -bent) + cannon; };
    float lo = -0.45f, hi = 1.75f; // the length only gets shorter in between
    const float wanted = glm::length(target);
    for (int i = 0; i < 22; ++i){
        const float m = 0.5f * (lo + hi);
        (glm::length(shape(m)) > wanted ? lo : hi) = m;
    }
    const float bent = 0.5f * (lo + hi), swung = angle(shape(bent), target);

    const mat3 plane = croup * aroundZ(out);
    auto next = [&](int i){ return joints[b[i - 1]] + turns[b[i - 1]] * (rest[i] - rest[i - 1]); };
    setBone(b[0], hip, plane * aroundX(swung));
    setBone(b[1], next(1), plane * aroundX(swung - bent));
    setBone(b[2], next(2), plane * aroundX(swung));
    setBone(b[3], next(3), pasternTurn);
    setBone(b[4], next(4), hoofTurn);
}

// The feet stay in the stirrups and the hands near the neck. The upper body balances
void HorsePose::solveRider(const Body& body){
    auto rest = [this](int i){ return bones[i].position; };
    const float turn = glm::two_pi<float>(), c = cycle * turn;
    const mat3& back = turns[loin];
    const vec3 saddle0 = 0.5f * (rest(loin) + rest(chest)), saddle = 0.5f * (joints[loin] + joints[chest]);
    auto onSaddle = [&](vec3 p){ return saddle + back * (p - saddle0); };

    // in the trot he stands up in the stirrups with every second step, in the gallop he stays above the saddle
    const float rises = moving * trotting * (0.5f - 0.5f * std::cos(c + 0.8f)) * 0.075f;
    const float gallops = moving * galloping;
    const vec3 seat = onSaddle(rest(hips)) + vec3(0.0f, rises + gallops * (0.035f - 0.55f * (bob + 0.09f)), -0.035f * rises / 0.075f - 0.05f * gallops);
    const float walks = moving * (1.0f - trotting) * (1.0f - galloping);

    const float pats = glm::smoothstep(0.0f, 0.45f, patting) * glm::smoothstep(PATS, PATS - 0.5f, patting);

    // the horse is tilted by the ground and the gait, he isn't
    const float upright = -(body.slope * 0.85f + pitch) * 0.72f;
    const float forward = -0.03f * moving - 0.10f * trotting - 0.36f * gallops - 0.12f * std::max(body.slope, 0.0f) - 0.10f * getDrinking() - 0.30f * pats - 0.012f * glm::clamp(braking, -6.0f, 6.0f);
    const float swing = walks * 0.045f * std::sin(2.0f * c - 0.4f) + gallops * 0.05f * std::cos(c - 0.35f * turn);
    const float breath = 0.008f * std::sin(time * 1.7f);
    const mat3 pelvisTurn = back * aroundX(upright + 0.55f * forward + swing);
    setBone(hips, seat, pelvisTurn);
    const mat3 middleTurn = pelvisTurn * aroundY(-0.06f * bend) * aroundX(0.25f * forward - 0.7f * swing);
    setBone(waist, seat + pelvisTurn * (rest(waist) - rest(hips)), middleTurn);
    const mat3 upperTurn = middleTurn * aroundY(-0.10f * bend) * aroundX(0.20f * forward - 0.4f * swing + breath);
    setBone(breast, joints[waist] + middleTurn * (rest(breast) - rest(waist)), upperTurn);
    // he looks where they are going
    const mat3 headTurn = upperTurn * aroundY(-looking) * aroundY(-0.28f * bend + 0.10f * (1.0f - moving) * std::sin(time * 0.23f)) * aroundX(-0.85f * forward + 0.2f * swing);
    setBone(face, joints[breast] + upperTurn * (rest(face) - rest(breast)), headTurn);

    const vec3 give = (joints[head] - (joints[chest] + turns[chest] * (rest(head) - rest(chest)))) * glm::mix(0.10f, 0.16f, getDrinking()); // the hands follow the mouth
    for (const ArmBones& s : sides){
        const vec3 shoulder = joints[breast] + upperTurn * (rest(s.upper) - rest(breast));
        const vec3 withHorse = joints[chest] + turns[chest] * (rest(s.hand) - rest(chest)), withRider = joints[breast] + upperTurn * (rest(s.hand) - rest(breast));
        vec3 hand = glm::mix(withHorse, withRider, 0.45f) + give + vec3(0.05f * bend, -0.03f * gallops, -0.05f * gallops);
        if (&s == &sides[1] && pats > 0.0f){
            // the flat hand on the side of the neck, up and down again
            const float lifted = 0.055f * std::fabs(std::sin(glm::pi<float>() * (patting - 0.45f) / 0.45f)) + 0.12f * (1.0f - pats);
            const vec3 neckAt = joints[neck[0]] + turns[neck[0]] * (vec3(0.165f + lifted, 1.655f + 0.5f * lifted, -0.60f) - rest(neck[0]));
            hand = glm::mix(hand, neckAt, pats);
        }
        const float waves = &s == &sides[1] ? glm::smoothstep(0.0f, 0.5f, waving) * glm::smoothstep(WAVE, WAVE - 0.6f, waving) : 0.0f;
        const float swing = std::sin(waving * 10.0f) * glm::smoothstep(0.3f, 0.6f, waving);
        if (waves > 0.0f) hand = glm::mix(hand, shoulder + upperTurn * vec3(0.27f + 0.07f * swing, 0.32f, -0.14f), waves) + upperTurn * vec3(0.12f, 0.0f, -0.10f) * std::sin(waves * glm::pi<float>());
        Limb arm = reach(rest(s.upper), rest(s.lower), rest(s.hand), shoulder, hand, upperTurn);
        if (waves > 0.0f){ // the elbow points down
            const vec3 across = arm.middle - 0.5f * (shoulder + hand);
            arm = reachOut(rest(s.upper), rest(s.lower), rest(s.hand), shoulder, hand, glm::mix(across, upperTurn * vec3(0.25f, -0.35f, 0.05f), waves));
        }
        setBone(s.upper, shoulder, arm.upper);
        setBone(s.lower, arm.middle, arm.lower);
        setBone(s.hand, arm.end, arm.lower);

        const vec3 hip = seat + pelvisTurn * (rest(s.thigh) - rest(hips));
        const Limb leg = reach(rest(s.thigh), rest(s.calf), rest(s.foot), hip, onSaddle(rest(s.foot)), back);
        setBone(s.thigh, hip, leg.upper);
        setBone(s.calf, leg.middle, leg.lower);
        setBone(s.foot, leg.end, back);
    }
}
