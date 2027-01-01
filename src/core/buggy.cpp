#include "buggy.h"
#include "engine_consts.h"
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

using glm::vec2;
using glm::vec3;

namespace {
    constexpr float GRAVITY = 9.81f;
    constexpr float SPRING = 12.0f, BUMP = 110.0f, DAMP_IN = 1.5f, DAMP_OUT = 2.3f, STABILIZER = 7.0f;
    constexpr float PULL = 6.8f, POWER = 98.0f, BRAKES = 9.5f;
    const vec3 INERTIA(0.95f, 1.15f, 0.55f); // to pitch, to turn, to roll
    // these parts touch the ground when the wheels don't help any more: below, and the roll cage
    const vec3 CORNERS[] = {{-0.62f, -0.12f, -1.55f}, {0.62f, -0.12f, -1.55f}, {-0.70f, -0.12f, 1.45f}, {0.70f, -0.12f, 1.45f},
                            {-0.58f, 1.12f, -0.10f}, {0.58f, 1.12f, -0.10f}, {-0.58f, 1.12f, 0.60f}, {0.58f, 1.12f, 0.60f}};

    vec2 flat(vec3 v){ return {v.x, v.z}; }
}

void Buggy::place(vec2 p, float degrees){
    velocity = turning = vec3(0.0f);
    gas = wheel = pedal = steering = wading = revs = crash = helpless = drowned = sinceSafe = 0.0f;
    gear = 0;
    for (Wheel& w : wheels) w = Wheel{};
    placed = true;
    putBack(p, glm::radians(degrees));
    cameraHeight = position.y;
    chase.reset();
}

// it stands on the slope with all four wheels
void Buggy::putBack(vec2 p, float heading){
    const float h = ground(p);
    const vec3 up = glm::normalize(normalAt(p, h) + vec3(0.0f, 0.3f, 0.0f));
    const vec3 ahead(std::sin(heading), 0.0f, -std::cos(heading)), right = glm::normalize(glm::cross(ahead, up));
    turned = glm::normalize(glm::quat_cast(glm::mat3(right, up, glm::cross(right, up))));
    position = vec3(p.x, h, p.y) + up * (RADIUS + 0.22f - MOUNT + 0.10f);
    velocity = turning = vec3(0.0f);
    safePlace = p;
    safeHeading = heading;
    helpless = drowned = 0.0f;
}

void Buggy::readKeys(GLFWwindow* window){
    auto down = [window](int a, int b){ return glfwGetKey(window, a) == GLFW_PRESS || glfwGetKey(window, b) == GLFW_PRESS; };
    steer((float)down(GLFW_KEY_W, GLFW_KEY_UP) - (float)down(GLFW_KEY_S, GLFW_KEY_DOWN),
          (float)down(GLFW_KEY_D, GLFW_KEY_RIGHT) - (float)down(GLFW_KEY_A, GLFW_KEY_LEFT), glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS);
    const bool pressed = glfwGetKey(window, GLFW_KEY_L) == GLFW_PRESS;
    if (pressed && !lightKeyDown) lamps = !lamps;
    lightKeyDown = pressed;
}

vec3 Buggy::getDirection() const{
    const vec3 nose = turned * vec3(0.0f, 0.0f, -1.0f);
    return glm::normalize(vec3(nose.x, 0.0f, nose.z) + vec3(0.0f, 0.0f, -1e-5f));
}

float Buggy::getHeading() const{
    const vec3 d = getDirection();
    return std::atan2(d.x, -d.z);
}

glm::mat4 Buggy::getMatrix() const{ return glm::translate(glm::mat4(1.0f), position) * glm::mat4_cast(turned); }

glm::mat4 Buggy::getWheelMatrix(int i) const{
    const Wheel& w = wheels[i];
    glm::mat4 m = glm::translate(getMatrix(), vec3(i % 2 ? 0.5f * TRACK : -0.5f * TRACK, MOUNT - w.length, i < 2 ? -0.5f * BASE : 0.5f * BASE));
    m = glm::rotate(m, -w.steer, Y_AXIS);
    return glm::rotate(m, -w.rolled, X_AXIS);
}

vec3 Buggy::normalAt(vec2 p, float height) const{
    const float r = 0.45f;
    return glm::normalize(vec3(height - ground(p + vec2(r, 0.0f)), r, height - ground(p + vec2(0.0f, r))));
}

vec3 Buggy::spin(vec3 torque) const{ return turned * ((glm::conjugate(turned) * torque) / INERTIA); }

void Buggy::update(float dt){
    if (!placed || dt <= 0.0f) return;
    // small equal steps, so it doesn't drive differently when the frame rate changes
    dt = std::min(dt, 0.25f);
    const int steps = (int)std::ceil(dt * 240.0f - 1e-3f);
    for (int i = 0; i < steps; ++i) step(dt / steps);
    rescue(dt);
    gas = wheel = 0.0f;
    handbrake = false;
}

void Buggy::step(float dt){
    auto approach = [dt](float rate){ return 1.0f - std::exp(-rate * dt); };
    const vec3 up = turned * Y_AXIS, right = turned * X_AXIS, nose = turned * vec3(0.0f, 0.0f, -1.0f);
    const float forwards = glm::dot(velocity, nose), fast = std::fabs(forwards);
    pedal += (gas - pedal) * approach(gas == 0.0f ? 9.0f : 6.0f);
    braking = gas < 0.0f && forwards > 0.8f;

    // as much as the front wheels can use at that speed, and a bit more, so that it can be overdone
    const float widest = std::min(0.55f, 0.055f + 1.35f * BASE * GRAVITY * grip / std::max(forwards * forwards, 1.0f));
    steering += (wheel * widest - steering) * approach(wheel == 0.0f ? 9.0f : 5.5f);

    // --- the engine drives all wheels, the back ones more
    float drive = 0.0f, brake = 0.35f;
    if (gas > 0.0f) drive = pedal > 0.0f ? pedal * std::min(PULL, POWER * power / std::max(fast, 1.0f)) : 0.0f;
    else if (braking) brake = BRAKES * -gas;
    else if (gas < 0.0f) drive = forwards > -6.0f ? 4.0f * std::min(pedal, 0.0f) : 0.0f;
    else brake = fast < 1.5f ? 5.0f : 0.9f; // it doesn't roll down the hill
    if (gas > 0.0f && forwards < -0.8f) brake = BRAKES;

    // --- the wheels
    float squeezed[4];
    vec3 normals[4], anchors[4];
    for (int i = 0; i < 4; ++i){
        Wheel& w = wheels[i];
        w.steer = i < 2 ? steering : 0.0f;
        anchors[i] = position + turned * vec3(i % 2 ? 0.5f * TRACK : -0.5f * TRACK, MOUNT, i < 2 ? -0.5f * BASE : 0.5f * BASE);
        const vec3 c = anchors[i] - up * w.length;
        const float h = ground(flat(c));
        normals[i] = normalAt(flat(c), h);
        const float facing = glm::dot(up, normals[i]);
        const float room = facing > 0.25f ? glm::dot(anchors[i] - vec3(c.x, h, c.z), normals[i]) / facing - RADIUS : 1.0f;
        const float before = w.length;
        w.touches = room < DROOP;
        w.length = glm::clamp(w.touches ? room : before + 2.5f * dt, 0.02f, DROOP); // it falls down in the air
        squeezed[i] = 0.0f;
        if (!w.touches) continue;
        const float x = DROOP - w.length, faster = (before - w.length) / dt;
        squeezed[i] = SPRING * x * (1.0f + 1.2f * x) + BUMP * std::max(0.08f - room, 0.0f) + glm::clamp(faster, -6.0f, 6.0f) * (faster > 0.0f ? DAMP_IN : DAMP_OUT);
    }
    vec3 force(0.0f), torque(0.0f);
    for (int i = 0; i < 4; ++i){
        Wheel& w = wheels[i];
        const float free = forwards / RADIUS + (i >= 2 ? 9.0f : 3.0f) * std::max(pedal, 0.0f); // in the air it spins faster
        w.slide = 0.0f;
        if (!w.touches){ w.rolled += (handbrake && i >= 2 ? 0.0f : free) * dt; continue; }
        const vec3 n = normals[i];
        const float other = DROOP - wheels[i ^ 1].length;
        const float load = glm::clamp(squeezed[i] + STABILIZER * (DROOP - w.length - other), 0.0f, 30.0f);
        const vec3 down = anchors[i] - up * (w.length + RADIUS) - position;
        force += n * load;
        torque += glm::cross(down, n * load);
        if (load <= 0.0f) continue;

        // --- how the tire slides over the ground
        vec3 along = std::cos(w.steer) * nose + std::sin(w.steer) * right;
        along = glm::normalize(along - n * glm::dot(along, n));
        const vec3 across = glm::cross(along, n);
        const vec3 v = velocity + glm::cross(turning, down);
        const float ahead = glm::dot(v, along), aside = glm::dot(v, across), most = grip * load;
        float push = drive * (i < 2 ? 0.2f : 0.3f);
        const bool locked = handbrake && i >= 2;
        const float stop = locked ? 1e3f : brake * (braking && i < 2 ? 0.30f : braking ? 0.20f : 0.25f);
        push -= glm::clamp(ahead * 12.0f, -stop, stop);
        push = glm::clamp(push, -most, most);
        const float slip = std::atan2(aside, std::fabs(ahead) + 1.2f);
        float hold = -most * std::sin(1.45f * std::atan(8.0f * slip)) * (locked ? 0.45f : 1.0f);
        hold = glm::clamp(hold, -std::fabs(aside) * 40.0f, std::fabs(aside) * 40.0f);
        const float left = std::sqrt(std::max(most * most - 0.75f * push * push, 0.0f));
        hold = glm::clamp(hold, -left, left);
        // not at the ground but higher up, a real car has springs that keep it from falling over
        const vec3 tire = along * push + across * hold;
        force += tire;
        torque += glm::cross(down + up * 0.24f, tire);
        w.contact = position + down;
        w.slide = std::fabs(aside) + (locked ? std::fabs(ahead) : std::max(std::fabs(drive) * (i < 2 ? 0.2f : 0.3f) - most, 0.0f) * 3.0f);
        w.rolled += (locked ? 0.0f : ahead / RADIUS + (i >= 2 ? 1.5f : 0.5f) * std::max(std::fabs(drive) * 0.3f - most, 0.0f)) * dt;
    }
    for (Wheel& w : wheels) w.rolled = std::remainder(w.rolled, glm::two_pi<float>());

    // --- air and water
    const float speed = glm::length(velocity);
    force -= velocity * (0.015f + 0.0045f * speed);
    wading = std::max(waterHeight - (position.y - RADIUS - 0.18f), 0.0f);
    if (wading > 0.05f){
        const float deep = std::min(wading, 1.3f);
        force -= velocity * deep * (0.45f + 0.12f * speed);
        force.y += GRAVITY * 1.1f * glm::smoothstep(0.75f, 1.9f, wading);
        turning *= std::exp(-1.5f * deep * dt);
    }
    // it falls over less often than a real one, and when it lies on its side it rolls back
    if (getTouching() == 0){
        torque += INERTIA * (helpless > 0.35f ? 26.0f : 2.2f) * glm::cross(up, up.y > -0.95f ? Y_AXIS : right);
        turning *= std::exp(-0.7f * dt);
    }
    else torque += INERTIA * 7.0f * glm::cross(up, glm::normalize(normals[0] + normals[1] + normals[2] + normals[3]));
    turning *= std::exp(-0.35f * dt);

    velocity += (force - vec3(0.0f, GRAVITY, 0.0f)) * dt;
    turning += spin(torque) * dt;
    if (glm::length(turning) > 9.0f) turning *= 9.0f / glm::length(turning);
    position += velocity * dt;
    turned = glm::normalize(turned + glm::quat(0.0f, turning.x, turning.y, turning.z) * turned * (0.5f * dt));
    hitGround();
    collide();

    // --- the sound of it
    static const float GEARS[] = {7.5f, 13.0f, 19.5f, 29.0f};
    if (gear < 3 && fast > GEARS[gear] * 0.95f){
        ++gear;
        if (pedal > 0.5f){ pops = 1; untilPop = 0.0f; }
    }
    else if (gear > 0 && fast < GEARS[gear - 1] * 0.75f) --gear;
    const float wanted = glm::clamp(fast / GEARS[gear], 0.0f, 1.0f) * 0.85f + 0.15f * std::max(pedal, 0.0f) + (getTouching() < 2 ? 0.25f * std::max(pedal, 0.0f) : 0.0f);
    revs += (std::min(wanted, 1.1f) - revs) * approach(9.0f);
    burn(dt);
    dirt = glm::clamp(dirt + (wading > 0.35f ? -0.5f : 0.004f * fast * (float)getTouching() * 0.25f) * dt, 0.0f, 1.0f);
}

// Gas that didn't burn in the engine burns in the pipe
void Buggy::burn(float dt){
    if (gas > 0.0f) pressure += (pedal * revs - pressure) * (1.0f - std::exp(-2.5f * dt));
    else {
        if (pressure > 0.45f){ pops = 1 + (int)(2.6f * random()); untilPop = 0.05f; }
        pressure = 0.0f;
    }
    fire *= std::exp(-9.0f * dt);
    if (pops <= 0 || (untilPop -= dt) > 0.0f) return;
    --pops;
    untilPop = 0.07f + 0.16f * random();
    if (wading > 0.6f) return; // the pipe is wet
    bang = std::max(bang, 0.55f + 0.45f * random());
    fire = std::max(fire, 0.70f + 0.30f * random());
}

void Buggy::hitGround(){
    for (const vec3& corner : CORNERS){
        const vec3 at = turned * corner, p = position + at;
        const float deep = ground(flat(p)) - p.y;
        if (deep <= 0.0f) continue;
        const vec3 n = normalAt(flat(p), p.y + deep);
        position += n * std::min(deep * n.y, 0.4f) * 0.3f;
        const vec3 v = velocity + glm::cross(turning, at);
        const float into = glm::dot(v, n);
        if (into >= 0.0f) continue;
        thump = std::max(thump, -into);
        const float j = -1.15f * into / (1.0f + glm::dot(glm::cross(spin(glm::cross(at, n)), at), n));
        const vec3 slide = v - n * into;
        const float s = glm::length(slide);
        push(n * j - (s > 1e-3f ? slide / s * std::min(0.45f * j, 0.4f * s) : vec3(0.0f)), at);
    }
}

void Buggy::shove(vec2 away, vec2 impulse, vec2 at){
    position.x += away.x;
    position.z += away.y;
    velocity += vec3(impulse.x, 0.0f, impulse.y);
    turning.y += glm::clamp((at.y * impulse.x - at.x * impulse.y) * 0.45f / INERTIA.y, -1.6f, 1.6f);
}

void Buggy::collide(){
    const vec2 ahead = flat(getDirection());
    for (const Boat::Obstacle& o : obstacles)
        for (float along : {1.05f, 0.35f, -0.35f, -1.05f}){
            const vec2 p = flat(position) + ahead * along, line = o.b - o.a;
            const float t = glm::clamp(glm::dot(p - o.a, line) / std::max(glm::dot(line, line), 1e-4f), 0.0f, 1.0f);
            const vec2 off = p - (o.a + line * t);
            const float distance = glm::length(off), closest = o.radius + (std::fabs(along) > 1.0f ? 0.58f : 0.80f);
            if (distance >= closest || distance < 1e-4f) continue;
            const vec2 n = off / distance;
            const float into = glm::dot(flat(velocity), n);
            if (into < 0.0f) crash = std::max(crash, -into);
            const vec2 slide = flat(velocity) - n * into;
            shove(n * std::min(closest - distance, 0.25f), into < 0.0f ? -n * into * 1.25f - slide * 0.06f : vec2(0.0f), ahead * along);
        }
}

// Back on the wheels when it lies on its roof, and out of deep water
void Buggy::rescue(float dt){
    const vec3 up = getUp();
    const float speed = glm::length(velocity);
    helpless = up.y < 0.6f && getTouching() < 3 && speed < 6.0f ? helpless + dt : 0.0f;
    drowned = wading > DEEPEST ? drowned + dt : 0.0f;
    if (helpless > 2.2f) putBack(flat(position), getHeading());
    if (drowned > 0.9f) putBack(safePlace, safeHeading);
    sinceSafe += dt;
    if (sinceSafe < 0.5f || up.y < 0.88f || wading > 0.1f || getTouching() < 4 || normalAt(flat(position), ground(flat(position))).y < 0.92f) return;
    sinceSafe = 0.0f;
    // not at the very edge of the water
    if (waterHeight + 0.7f > ground(flat(position))) return;
    safePlace = flat(position);
    safeHeading = getHeading();
}

void Buggy::moveCamera(Camera& camera, GLFWwindow* window, float dt){
    if (dt <= 0.0f || std::fabs(cameraHeight - position.y) > 7.0f) cameraHeight = position.y;
    cameraHeight += (position.y - cameraHeight) * (1.0f - std::exp(-7.0f * dt)); // without the bumps
    const vec3 nose = getDirection();
    // in a slide you look to where it goes
    const vec2 way = flat(velocity), look = flat(nose) * 8.0f + (glm::dot(way, flat(nose)) > 0.0f ? way * 0.8f : vec2(0.0f));
    const float climb = glm::clamp(velocity.y / std::max(glm::length(way), 6.0f), -0.5f, 0.5f);
    const vec3 target(position.x, cameraHeight + 1.15f, position.z);
    chase.returns = glm::smoothstep(0.5f, 4.0f, std::fabs(getSpeed()));
    chase.follow(camera, window, target, std::atan2(look.y, look.x), glm::radians(-10.0f) + 0.45f * climb,
                 5.6f, glm::clamp(getSpeed() * 0.075f, 0.0f, 2.0f), 3.6f, dt);
    if (window && glfwGetKey(window, GLFW_KEY_C) == GLFW_PRESS)
        ChaseCamera::lookFrom(camera, target - Y_AXIS * 0.5f, nose * 4.6f - glm::cross(nose, Y_AXIS) * 2.4f + Y_AXIS * 0.4f);
    const float height = covered ? position.y - 0.6f : std::max(ground(flat(camera.position)), waterHeight);
    camera.position.y = std::max(camera.position.y, height + 0.75f);
}

void Buggy::addLights(Lighting& lighting) const{
    const float on = lamps ? glm::smoothstep(0.30f, 0.70f, std::max(lighting.night, lighting.storm)) : 0.0f;
    const glm::mat4 m = getMatrix();
    lighting.beamPos = vec3(m * glm::vec4(0.0f, 0.45f, -1.60f, 1.0f));
    lighting.beamDir = glm::normalize(turned * vec3(0.0f, -0.09f, -1.0f));
    lighting.beamStrength = 5.5f * on;
    lighting.lampPos[0] = vec3(m * glm::vec4(0.0f, 0.25f, 1.75f, 1.0f));
    lighting.lampColor[0] = on * (braking ? 0.9f : 0.30f) * vec3(1.0f, 0.05f, 0.02f);
}
