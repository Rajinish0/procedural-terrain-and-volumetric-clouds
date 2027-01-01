#include "horse.h"
#include "engine_consts.h"
#include "waves.h"
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

Horse::Horse(const std::string& directory, float waterHeight, std::function<float(glm::vec2)> ground)
    :directory(directory), data(HorseModel::share(directory + "/horse.mesh")), pose(data->bones), waterHeight(waterHeight), ground(ground) {}

HorsePose::Body Horse::own(HorsePose::Body b) const{
    b.position /= size;
    b.speed /= size;
    b.water /= size;
    b.calm /= size;
    return b;
}

bool Horse::stepped(HorsePose::Step& step){
    if (!pose.stepped(step)) return false;
    step.position *= size;
    step.strength *= size;
    return true;
}

const std::vector<Horse::Colors>& Horse::coats(){
    static const std::vector<Colors> all = {
        {{0.040f, 0.036f, 0.034f, 1.0f}, {0.35f, 0.33f, 0.33f, 1.0f}}, {{0.085f, 0.050f, 0.030f, 1.0f}, {0.30f, 0.25f, 0.22f, 1.0f}},
        {{0.36f, 0.35f, 0.34f, 1.0f}, {4.5f, 6.0f, 7.5f, 1.0f}}, {{0.38f, 0.235f, 0.105f, 1.0f}, {6.5f, 8.0f, 8.5f, 1.0f}}, {},
        // chestnut, dun with a dark mane, nearly white
        {{0.145f, 0.070f, 0.036f, 1.0f}, {1.9f, 1.7f, 1.5f, 1.0f}}, {{0.27f, 0.185f, 0.105f, 1.0f}, {0.45f, 0.42f, 0.42f, 1.0f}}, {{0.60f, 0.58f, 0.54f, 1.0f}, {7.5f, 10.5f, 13.5f, 1.0f}}};
    return all;
}

glm::vec2 Horse::slopeAt(glm::vec2 p) const{
    const float r = 0.9f;
    return glm::vec2(ground(p + glm::vec2(r, 0.0f)) - ground(p - glm::vec2(r, 0.0f)),
                     ground(p + glm::vec2(0.0f, r)) - ground(p - glm::vec2(0.0f, r))) / (2.0f * r);
}

bool Horse::canStand(glm::vec2 p) const{
    return ground(p) > waterHeight + 0.4f && glm::length(slopeAt(p)) < 0.35f;
}

bool Horse::canRoam(glm::vec2 p, Cells& closed) const{
    const float step = 6.0f;
    const size_t enough = 800; // about 170 x 170 m
    const std::pair<int, int> first((int)std::lround(p.x / step), (int)std::lround(p.y / step));
    if (closed.count(first)) return false;
    Cells seen = {first};
    std::vector<std::pair<std::pair<int, int>, float>> open = {{first, ground(glm::vec2(first.first, first.second) * step)}};
    for (size_t i = 0; i < open.size(); ++i){
        if (open.size() >= enough) return true;
        const auto [cell, height] = open[i];
        for (const auto& [x, y] : {std::pair<int, int>(1, 0), {-1, 0}, {0, 1}, {0, -1}}){
            const std::pair<int, int> next(cell.first + x, cell.second + y);
            if (seen.count(next)) continue;
            const float h = ground(glm::vec2(next.first, next.second) * step);
            // some cells are steeper in the middle than between their corners
            if (h < waterHeight - 0.6f * DEEPEST || std::fabs(h - height) > 0.75f * STEEPEST * step) continue;
            seen.insert(next);
            open.push_back({next, h});
        }
    }
    closed.insert(seen.begin(), seen.end());
    return false;
}

void Horse::place(glm::vec2 p, float degrees){
    body = HorsePose::Body{};
    body.heading = glm::radians(degrees);
    body.position = {p.x, ground(p), p.y};
    body.rider = ridden;
    body.alert = ridden || alert;
    body.petted = petted;
    gas = wheel = wading = 0.0f;
    placed = true;
    pose.place(own(body), [this](glm::vec2 q){ return groundOf(q); });
    chase.reset();
}

void Horse::readKeys(GLFWwindow* window){
    auto down = [window](int a, int b){ return glfwGetKey(window, a) == GLFW_PRESS || glfwGetKey(window, b) == GLFW_PRESS; };
    steer((float)down(GLFW_KEY_W, GLFW_KEY_UP) - (float)down(GLFW_KEY_S, GLFW_KEY_DOWN),
          (float)down(GLFW_KEY_D, GLFW_KEY_RIGHT) - (float)down(GLFW_KEY_A, GLFW_KEY_LEFT));
}

void Horse::update(float dt){
    if (!placed || dt <= 0.0f) return;
    // small equal steps, so it doesn't ride differently when the frame rate changes
    dt = std::min(dt, 0.25f);
    body.rider = ridden;
    body.alert = ridden || alert;
    body.petted = petted;
    body.watch = watch;
    body.wary = wary;
    const int steps = (int)std::ceil(dt * 60.0f - 1e-3f);
    for (int i = 0; i < steps; ++i) step(dt / steps);
    gas = wheel = 0.0f;
}

bool Horse::comeTo(glm::vec2 p, float closest){
    const glm::vec2 way = p - glm::vec2(body.position.x, body.position.z);
    const float distance = glm::length(way) - closest;
    if (distance < 0.3f){
        steer(body.speed > 0.0f ? -0.6f : 0.0f, 0.0f);
        return body.speed < 0.3f;
    }
    const float off = std::remainder(std::atan2(way.x, -way.y) - body.heading, glm::two_pi<float>());
    // a gallop when it is far away, and it brakes in time
    float wanted = glm::clamp(0.9f + 0.55f * distance, 1.0f, 10.5f);
    wanted *= glm::mix(1.0f, 0.12f, glm::smoothstep(0.5f, 1.8f, std::fabs(off)));
    const float dodge = distance > 2.0f ? avoid(p) : 0.0f;
    float turn = glm::clamp(off * 1.8f + 1.6f * dodge, -1.0f, 1.0f);
    if (std::fabs(turn) < 0.11f) turn = 0.0f;
    steer(glm::clamp((wanted - body.speed) * 1.5f, -0.8f, 1.0f), turn);
    return false;
}

void Horse::goTo(glm::vec2 p, float speed){
    const glm::vec2 way = p - glm::vec2(body.position.x, body.position.z);
    const float off = std::remainder(std::atan2(way.x, -way.y) - body.heading, glm::two_pi<float>());
    speed *= glm::mix(1.0f, 0.15f, glm::smoothstep(0.6f, 1.8f, std::fabs(off)));
    float turn = glm::clamp(off * 1.6f + 1.6f * avoid(p), -1.0f, 1.0f);
    if (std::fabs(turn) < 0.11f) turn = 0.0f;
    steer(glm::clamp((speed - body.speed) * 1.5f, -0.6f, 0.8f), turn);
}

float Horse::avoid(glm::vec2 goal) const{
    if (body.speed < 1.0f) return 0.0f;
    const glm::vec2 ahead(std::sin(body.heading), -std::cos(body.heading)), right(-ahead.y, ahead.x);
    const float far = 2.0f + body.speed * 1.1f;
    float push = 0.0f;
    for (const Boat::Obstacle& o : obstacles){
        const glm::vec2 way = 0.5f * (o.a + o.b) - glm::vec2(body.position.x, body.position.z);
        const float along = glm::dot(way, ahead), across = glm::dot(way, right), room = o.radius + 0.9f;
        if (along < 0.5f || along > far || std::fabs(across) > room || glm::distance(o.a, o.b) > 1.0f || glm::distance(o.a, goal) < 1.0f) continue;
        push += (across > 0.0f ? -1.0f : 1.0f) * (1.0f - std::fabs(across) / room) * (1.0f - 0.7f * along / far);
    }
    return glm::clamp(push * 1.3f, -0.9f, 0.9f);
}

void Horse::step(float dt){
    auto approach = [dt](float rate){ return 1.0f - std::exp(-rate * dt); };
    const glm::vec2 ahead(std::sin(body.heading), -std::cos(body.heading));
    glm::vec2 p(body.position.x, body.position.z);

    // --- how fast it can be here
    const glm::vec2 front = p + ahead * (0.9f + 0.10f * std::fabs(body.speed));
    const float uphill = glm::dot(slopeAt(front), ahead);
    wading = std::max(waterHeight - ground(p), 0.0f);
    float fastest = MAX_SPEED * swiftness * glm::clamp(1.0f - 1.15f * std::max(uphill - 0.12f, 0.0f) - 0.55f * std::max(-uphill - 0.30f, 0.0f), 0.14f, 1.0f);
    fastest *= glm::mix(1.0f, 0.14f, glm::smoothstep(0.10f, 0.75f, wading));

    // --- the longer you hold the key, the faster it gets
    if (gas > 0.0f) body.speed += gas * agility * glm::mix(2.6f, 1.5f, glm::smoothstep(1.0f, 7.0f, body.speed)) * dt;
    else if (gas < 0.0f) body.speed = body.speed > 0.0f ? std::max(body.speed + gas * 6.5f * dt, 0.0f) : std::max(body.speed + gas * 1.5f * dt, -1.0f);
    else if (body.speed > 0.0f) body.speed = std::max(body.speed - (0.7f + 0.10f * body.speed) * dt, 0.0f);
    else body.speed = std::min(body.speed + 2.0f * dt, 0.0f);
    if (body.speed > fastest) body.speed = std::max(body.speed - 7.0f * dt, fastest);

    // --- it turns on the spot, and in the gallop only in wide curves
    const float side = std::fabs(wheel) > 0.1f ? wheel : avoid();
    const float sharpest = agility * std::min(1.25f, 7.0f / std::max(std::fabs(body.speed), 0.1f));
    body.turn += (side * sharpest - body.turn) * approach(5.0f);
    body.heading = std::remainder(body.heading + body.turn * dt, glm::two_pi<float>());

    glm::vec2 velocity = ahead * body.speed;
    // it doesn't climb walls and doesn't jump down either: only the part of the way along the slope is left
    const glm::vec2 next = p + (body.speed < 0.0f ? -ahead : ahead) * 1.1f, slope = slopeAt(next);
    const float steep = glm::length(slope);
    if (steep > 0.6f){
        const glm::vec2 up = slope / steep;
        const float into = glm::dot(velocity, up);
        const float refused = glm::smoothstep(STEEPEST - 0.2f, STEEPEST, steep) * (into > 0.0f ? 1.0f : glm::smoothstep(STEEPEST, STEEPEST + 0.3f, steep));
        velocity -= up * into * refused;
    }
    // the same where the water gets too deep
    const float depth = waterHeight - ground(next);
    if (depth > DEEPEST - 0.2f && steep > 1e-3f){
        const glm::vec2 down = -slope / steep;
        const float into = std::max(glm::dot(velocity, down), 0.0f);
        velocity -= down * into * glm::smoothstep(DEEPEST - 0.2f, DEEPEST, depth);
    }
    const float left = glm::dot(velocity, ahead);
    if (std::fabs(left) < std::fabs(body.speed)) body.speed += (left - body.speed) * approach(9.0f);
    body.position.x += velocity.x * dt;
    body.position.z += velocity.y * dt;
    collide();

    // --- on the ground
    p = {body.position.x, body.position.z};
    const glm::vec2 now(std::sin(body.heading), -std::cos(body.heading)), right(-now.y, now.x);
    const float f = ground(p + now * 0.5f), b = ground(p - now * 0.5f), r = ground(p + right * 0.35f), l = ground(p - right * 0.35f);
    const float height = 0.25f * (f + b + r + l);
    body.position.y += (height - body.position.y) * approach(14.0f);
    if (std::fabs(height - body.position.y) > 0.5f) body.position.y = height;
    body.slope += (glm::clamp(std::atan(f - b), -0.8f, 0.8f) - body.slope) * approach(9.0f);
    body.tilt  += (glm::clamp(std::atan((l - r) / 0.7f), -0.5f, 0.5f) - body.tilt) * approach(9.0f);

    waveTime += dt; // the steps are smaller than the frames
    body.water = waterHeight + Waves::height(p + now * 1.75f, waveTime, waveStrength);
    body.calm = waterHeight;
    pose.update(dt, own(body), [this](glm::vec2 q){ return groundOf(q); });
}

void Horse::collide(){
    const glm::vec2 ahead(std::sin(body.heading), -std::cos(body.heading));
    for (const Boat::Obstacle& o : obstacles){
        for (float along : {1.25f, 0.55f, -0.10f, -0.75f}){
            const glm::vec2 p = glm::vec2(body.position.x, body.position.z) + ahead * along, line = o.b - o.a;
            const float t = glm::clamp(glm::dot(p - o.a, line) / std::max(glm::dot(line, line), 1e-4f), 0.0f, 1.0f);
            const glm::vec2 away = p - (o.a + line * t);
            const float distance = glm::length(away), closest = o.radius + (along > 1.0f ? 0.25f : 0.42f);
            if (distance >= closest || distance < 1e-4f) continue;
            const glm::vec2 normal = away / distance;
            body.position.x += normal.x * std::min(closest - distance, 0.3f);
            body.position.z += normal.y * std::min(closest - distance, 0.3f);
            const float into = -glm::dot(ahead, normal);
            if (into * body.speed > 0.0f) body.speed *= 1.0f - 0.35f * std::fabs(into) * std::fabs(into);
        }
    }
}

glm::vec3 Horse::getGroundNormal() const{
    const glm::vec2 s = slopeAt({body.position.x, body.position.z});
    return glm::normalize(glm::vec3(-s.x, 1.0f, -s.y));
}

bool Horse::isInTheWay(glm::vec3 from, glm::vec3 way) const{
    const glm::vec3 chest = getJoint("Neck1"), rump = getJoint("Pelvis"), poll = getJoint("Head"), lips = getLips();
    struct Part{ glm::vec3 a, b; float radius; };
    for (const Part& p : {Part{rump, chest, 0.34f}, Part{chest, poll, 0.20f}, Part{poll, lips, 0.16f}, Part{poll, poll + glm::vec3(0.0f, 0.18f, 0.0f), 0.10f}})
        for (int i = 0; i <= 8; ++i){
            const glm::vec3 to = glm::mix(p.a, p.b, i / 8.0f) - from;
            const float along = glm::dot(to, way);
            if (along > 0.0f && glm::length(to - way * along) < p.radius) return true;
        }
    return false;
}

void Horse::moveCamera(Camera& camera, GLFWwindow* window, float dt, float aiming){
    const glm::vec3 nose = getDirection();
    if (dt <= 0.0f || std::fabs(cameraHeight - body.position.y) > 6.0f) cameraHeight = body.position.y;
    cameraHeight += (body.position.y - cameraHeight) * (1.0f - std::exp(-6.0f * dt)); // without the bumps
    const glm::vec3 target(body.position.x, cameraHeight + 1.95f, body.position.z);
    const float over = glm::smoothstep(0.0f, 1.0f, aiming);
    chase.returns = glm::smoothstep(0.3f, 1.6f, body.speed) * (1.0f - over);
    chase.speed = glm::mix(1.0f, 0.55f, over);
    if (over > 0.0f) chase.keep(); // it stays where he aims, also when the horse turns
    chase.follow(camera, window, target, std::atan2(nose.z, nose.x), glm::radians(-9.0f) + 0.45f * body.slope,
                 glm::mix(5.4f, 2.3f, over), glm::clamp(body.speed * 0.13f, 0.0f, 1.7f) * (1.0f - over), 2.4f * (1.0f - over), dt);
    if (over > 0.0f) camera.position += over * (glm::normalize(glm::cross(camera.direction, Y_AXIS)) * 0.62f + Y_AXIS * 0.42f);
    if (window && glfwGetKey(window, GLFW_KEY_C) == GLFW_PRESS)
        ChaseCamera::lookFrom(camera, target - Y_AXIS * 0.4f, nose * 4.2f - glm::cross(nose, Y_AXIS) * 2.6f + Y_AXIS * 0.3f);

    const float height = covered ? body.position.y : std::max(ground({camera.position.x, camera.position.z}), waterHeight);
    camera.position.y = std::max(camera.position.y, height + 0.7f);
}

void Horse::loadModel(){
    if (!model) model = std::make_shared<HorseModel>(directory, *data);
}

void Horse::draw(Shader& shader, int detail){
    if (!placed) return;
    loadModel();
    shader.setVec4("coat", colors.coat);
    shader.setVec4("mane", colors.mane);
    shader.setVec4("poncho", colors.poncho);
    const glm::mat4 place = glm::scale(glm::mat4(1.0f), glm::vec3(size)) * HorsePose::getModel(own(body));
    if (ridden && riderHidden && saddled){
        model->draw(shader, place, pose.getMatrices(own(body), reinsAt / size), pose.getHair(), HorseModel::REINS);
        return;
    }
    model->draw(shader, place, pose.getMatrices(), pose.getHair(),
                !saddled ? (HorseModel::Part)(HorseModel::BARE + glm::clamp(detail, 0, HorseModel::DETAILS - 1)) : ridden && !riderHidden ? HorseModel::ALL : HorseModel::FIRST);
}
