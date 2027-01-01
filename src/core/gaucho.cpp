#include "gaucho.h"
#include "engine_consts.h"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

Gaucho::Gaucho(const std::string& directory, float waterHeight, std::function<float(glm::vec2)> ground)
    :directory(directory), data(HorseModel::load(directory + "/gaucho.mesh")),
     clips(GauchoPose::load(directory + "/gaucho.clips", data.bones.size())), pose(data.bones, clips), waterHeight(waterHeight), ground(ground), revolver("models/revolver/revolver.mesh") {}

glm::vec2 Gaucho::slopeAt(glm::vec2 p) const{
    const float r = 0.5f;
    return glm::vec2(ground(p + glm::vec2(r, 0.0f)) - ground(p - glm::vec2(r, 0.0f)),
                     ground(p + glm::vec2(0.0f, r)) - ground(p - glm::vec2(0.0f, r))) / (2.0f * r);
}

// ------------------------------------------------------------------------- the horse

GauchoPose::Saddle Gaucho::saddleOf(const Horse& horse){
    const HorsePose::Body& b = horse.getBody();
    auto joint = [&](const char* name){ return horse.getJoint(name); };
    GauchoPose::Saddle s;
    s.position = b.position;
    s.heading = b.heading;
    s.hips = joint("Hips");
    s.breast = joint("Breast");
    s.foot[0] = joint("FootL"); s.foot[1] = joint("FootR");
    s.hand[0] = joint("HandL"); s.hand[1] = joint("HandR");
    s.knee[0] = joint("CalfL"); s.knee[1] = joint("CalfR");
    return s;
}

Boat::Obstacle Gaucho::shapeOf(const Horse& horse){
    const glm::vec3 p = horse.getPos(), nose = horse.getDirection();
    const glm::vec2 at(p.x, p.z), ahead(nose.x, nose.z);
    return {at + ahead * 1.15f, at - ahead * 0.95f, 0.38f};
}

glm::vec2 Gaucho::besides(const Horse& horse, float side) const{
    const glm::vec3 hips = horse.getJoint("Hips"), nose = horse.getDirection();
    return glm::vec2(hips.x, hips.z) + glm::vec2(-nose.z, nose.x) * side * 0.80f + glm::vec2(nose.x, nose.z) * 0.10f;
}

// next to the neck, looking at it
glm::vec2 Gaucho::atNeck(const Horse& horse, float side) const{
    const glm::vec3 p = horse.getPos(), nose = horse.getDirection();
    return glm::vec2(p.x, p.z) + glm::vec2(-nose.z, nose.x) * side * 0.60f + glm::vec2(nose.x, nose.z) * 1.02f;
}

GauchoPose::Neck Gaucho::neckOf(const Horse& horse, float side){
    auto skin = [&](const char* bone, glm::vec3 rest){ return horse.getSkin(bone, rest * glm::vec3(side, 1.0f, 1.0f)); };
    GauchoPose::Neck n;
    n.from = skin("Neck3", {0.150f, 1.66f, -1.12f});
    n.to = skin("Neck2", {0.185f, 1.55f, -0.74f});
    n.cheek = skin("Head", {0.130f, 1.50f, -1.44f});
    const glm::vec3 nose = horse.getDirection();
    n.out = glm::normalize(glm::vec3(-nose.z, 0.15f, nose.x) * glm::vec3(side, 1.0f, side));
    return n;
}

bool Gaucho::isClose(const Horse& horse) const{
    const glm::vec2 here(body.position.x, body.position.z);
    const Boat::Obstacle o = shapeOf(horse);
    const float t = glm::clamp(glm::dot(here - o.a, o.b - o.a) / glm::dot(o.b - o.a, o.b - o.a), 0.0f, 1.0f);
    return glm::distance(here, o.a + (o.b - o.a) * t) <= CLOSE && std::fabs(horse.getPos().y - body.position.y) <= 1.5f;
}

glm::vec3 Gaucho::getGroundNormal() const{
    const glm::vec2 s = slopeAt({body.position.x, body.position.z});
    return glm::normalize(glm::vec3(-s.x, 1.0f, -s.y));
}

bool Gaucho::isFree(glm::vec2 p, const Horse& horse, bool nothingAround) const{
    if (std::fabs(ground(p) - horse.getPos().y) > 0.7f || waterHeight - ground(p) > DEEPEST - 0.1f) return false;
    if (nothingAround) for (const Boat::Obstacle& o : obstacles){
        const glm::vec2 line = o.b - o.a;
        const float t = glm::clamp(glm::dot(p - o.a, line) / std::max(glm::dot(line, line), 1e-4f), 0.0f, 1.0f);
        if (glm::distance(p, o.a + line * t) < o.radius + 0.3f) return false;
    }
    return true;
}

bool Gaucho::climb(const Horse& horse){
    if (!horse.isPlaced()) return false;
    const glm::vec2 here(body.position.x, body.position.z);
    if (state == RIDING){
        if (std::fabs(horse.getSpeed()) > 0.6f) return false;
        // on the left if there is room. Between trees he pushes his way through
        side = 0.0f;
        for (bool nothingAround : {true, false})
            for (float s : {-1.0f, 1.0f})
                if (side == 0.0f && isFree(besides(horse, s), horse, nothingAround)) side = s;
        if (side == 0.0f){
            side = -1.0f;
            return false;
        }
        const glm::vec2 p = besides(horse, side);
        armed = false;
        aimed = raised = holding = 0.0f;
        body = GauchoPose::Body{};
        body.position = {p.x, ground(p), p.y};
        body.heading = horse.getBody().heading;
        pose.place(body, ground);
        pose.update(1e-4f, body, ground, 1.0f, saddleOf(horse), side);
        cameraHeight = body.position.y;
        cameraRoom = 1.0f;
        chase.reset();
        seat = horse.getPos() + Y_AXIS * 1.95f;
        seatHeading = body.heading;
        up = 1.0f;
        state = GETTING_OFF;
        return true;
    }
    if ((state != WALKING && state != PETTING) || std::fabs(horse.getSpeed()) > 3.0f || !isClose(horse)) return false; // it stops when he comes
    // on the side where he stands
    side = glm::distance(here, besides(horse, -1.0f)) <= glm::distance(here, besides(horse, 1.0f)) ? -1.0f : 1.0f;
    waited = 0.0f;
    state = GOING_TO_HORSE;
    return true;
}

bool Gaucho::pet(const Horse& horse){
    if (state == PETTING){
        if (leaving <= 0.0f) leaving = 1e-3f;
        return true;
    }
    if (state != WALKING || !horse.isPlaced() || std::fabs(horse.getSpeed()) > 3.0f || !isClose(horse)) return false;
    const glm::vec2 here(body.position.x, body.position.z);
    side = glm::distance(here, atNeck(horse, -1.0f)) <= glm::distance(here, atNeck(horse, 1.0f)) ? -1.0f : 1.0f;
    if (!isFree(atNeck(horse, side), horse, true) && isFree(atNeck(horse, -side), horse, true)) side = -side;
    waited = 0.0f;
    state = GOING_TO_NECK;
    return true;
}

bool Gaucho::takeGun(bool out){
    if (out && !canShoot()) return false;
    if (out != armed) aimed = raised = 0.0f;
    armed = out;
    return true;
}

void Gaucho::aim(glm::vec3 at, bool raised){
    aims = armed && canShoot();
    aimAt = at;
    raises = raised;
}

bool Gaucho::canReach(float heading, glm::vec3 way){
    return std::fabs(std::remainder(std::atan2(way.x, -way.z) - heading, glm::two_pi<float>())) < GauchoPose::FURTHEST;
}

glm::vec3 Gaucho::handAt(float heading, glm::vec3 shoulder, glm::vec3 way){
    const glm::vec2 aside = GauchoPose::besideTheNeck(-std::remainder(std::atan2(way.x, -way.z) - heading, glm::two_pi<float>()));
    return shoulder + glm::normalize(glm::cross(way, Y_AXIS)) * (0.17f + aside.x) + Y_AXIS * aside.y + way * 0.35f;
}

void Gaucho::raiseGun(float dt, bool looks){
    const float change = dt / (looks ? 0.24f : 0.34f);
    aimed = glm::clamp(aimed + (looks ? change : -change), 0.0f, 1.0f);
    raised = glm::clamp(raised + (looks && raises && !revolver.isLoading() ? change : -change), 0.0f, 1.0f);
}

// He sits where the horse has its rider, and the horse moves as always
void Gaucho::updateInSaddle(float dt, const Horse& horse){
    if (state != RIDING || dt <= 0.0f) return;
    dt = std::min(dt, 0.25f);
    if (armed) revolver.update(dt);
    raiseGun(dt, armed && aims);
    holding = glm::clamp(holding + (armed ? dt : -dt) / 0.28f, 0.0f, 1.0f);
    aims = false;
    if (holding <= 0.0f) return;
    body = GauchoPose::Body{};
    body.position = horse.getPos();
    body.heading = horse.getBody().heading;
    pose.carryGun(holding);
    if (armed && raised > 0.0f) pose.aim(raised, aimAt, revolver.getKick());
    if (armed && revolver.isLoading()) pose.load(revolver.getLoading());
    const GauchoPose::Saddle saddle = saddleOf(horse);
    pose.update(dt, body, ground, 1.0f, saddle, side);
    letGo += ((revolver.isLoading() ? 1.0f : 0.0f) - letGo) * (1.0f - std::exp(-9.0f * dt));
    reinsAt = glm::mix(pose.getJoint(body, "HandL"), 0.5f * (saddle.hand[0] + saddle.hand[1]) - Y_AXIS * 0.10f, letGo);
}

glm::mat4 Gaucho::getGun() const{
    for (size_t i = 0; i < data.bones.size(); ++i)
        if (data.bones[i].name == "HandR") return GauchoPose::getModel(body) * pose.getMatrices()[i] * GauchoPose::gripMatrix();
    return GauchoPose::getModel(body);
}

void Gaucho::kickCamera(){ chase.lookAround(glm::radians(0.12f), glm::radians(0.55f)); }

bool Gaucho::whistle(){
    if (state != WALKING || aimed > 0.0f || revolver.isLoading()) return false;
    pose.whistle();
    return true;
}

// ------------------------------------------------------------------------- moving

// like in most games: W is where the camera looks
void Gaucho::readKeys(GLFWwindow* window, const Camera& camera){
    auto down = [window](int a, int b){ return glfwGetKey(window, a) == GLFW_PRESS || glfwGetKey(window, b) == GLFW_PRESS; };
    const glm::vec2 keys((float)down(GLFW_KEY_D, GLFW_KEY_RIGHT) - (float)down(GLFW_KEY_A, GLFW_KEY_LEFT),
                         (float)down(GLFW_KEY_W, GLFW_KEY_UP) - (float)down(GLFW_KEY_S, GLFW_KEY_DOWN));
    const glm::vec2 view = glm::normalize(glm::vec2(camera.direction.x, camera.direction.z) + 1e-5f), right(-view.y, view.x);
    const glm::vec2 to = right * keys.x + view * keys.y;
    steer(glm::length(to) > 0.1f ? glm::normalize(to) : glm::vec2(0.0f), down(GLFW_KEY_LEFT_SHIFT, GLFW_KEY_RIGHT_SHIFT));
}

void Gaucho::update(float dt, const Horse& horse){
    if (state == RIDING || dt <= 0.0f) return;
    dt = std::min(dt, 0.25f);
    wish = way;
    if (state != WALKING) armed = false; // he needs his hands
    if (armed) revolver.update(dt);
    const int steps = (int)std::ceil(dt * 60.0f - 1e-3f);
    for (int i = 0; i < steps && state != RIDING; ++i) step(dt / steps, horse);
    way = glm::vec2(0.0f);
    running = aims = false;
}

void Gaucho::step(float dt, const Horse& horse){
    if (state == GETTING_OFF){
        up = std::max(up - dt / DISMOUNTING, 0.0f);
        if (up <= 0.0f) state = WALKING;
    }
    else if (state == GETTING_ON){
        up = std::min(up + dt / MOUNTING, 1.0f);
        body.speed = body.turn = 0.0f;
        if (up >= 1.0f){ state = RIDING; return; }
    }
    else if (state == PETTING){
        petted += dt;
        body.speed = body.turn = 0.0f;
        // until he has somewhere to go
        if (leaving <= 0.0f && (petted > PETS || glm::length(wish) > 0.1f || std::fabs(horse.getSpeed()) > 0.3f)) leaving = 1e-3f;
        if (leaving > 0.0f) leaving += dt;
        if (leaving > 0.45f) state = WALKING;
    }
    else {
        const bool toNeck = state == GOING_TO_NECK;
        if (toNeck && glm::length(wish) > 0.1f && waited > 0.3f) state = WALKING; // he changed his mind
        else if (state == GOING_TO_HORSE || toNeck){
            const glm::vec2 to = (toNeck ? atNeck(horse, side) : besides(horse, side)) - glm::vec2(body.position.x, body.position.z);
            const float distance = glm::length(to);
            waited += dt;
            const float off = std::remainder(horse.getBody().heading - (toNeck ? side * glm::half_pi<float>() : 0.0f) - body.heading, glm::two_pi<float>());
            if (distance > 0.12f && (waited < 3.0f || (distance > 0.45f && waited < 6.0f))){
                way = to / distance * glm::clamp(distance * 1.8f, 0.35f, 1.0f);
                running = false;
            }
            else {
                way = glm::vec2(0.0f);
                body.turn = glm::clamp(off * 6.0f, -5.0f, 5.0f);
                body.heading += body.turn * dt;
                if (distance < 0.7f && std::fabs(off) < 0.25f && body.speed < 0.2f && std::fabs(horse.getSpeed()) < 0.3f){
                    up = petted = leaving = 0.0f;
                    state = toNeck ? PETTING : GETTING_ON;
                }
            }
            if ((std::fabs(horse.getSpeed()) > 0.8f && waited > 3.0f) || waited > 8.0f) state = WALKING; // it went away, or something is in between
        }
        const bool looks = armed && aims && state == WALKING;
        raiseGun(dt, looks);
        if (looks) walkAiming(dt);
        else walk(dt);
        collide(obstacles);
        // on the way to the saddle he may touch it
        Boat::Obstacle shape = shapeOf(horse);
        if (state == GOING_TO_HORSE || toNeck) shape.radius -= toNeck ? 0.12f : 0.06f;
        collide({shape});
    }

    seat = horse.getPos() + Y_AXIS * 1.95f;
    seatHeading = horse.getBody().heading;
    const glm::vec2 p(body.position.x, body.position.z);
    const float height = ground(p);
    body.position.y += (height - body.position.y) * (1.0f - std::exp(-14.0f * dt));
    if (std::fabs(height - body.position.y) > 0.5f) body.position.y = height;
    if (isClimbing()) pose.update(dt, body, ground, glm::clamp(up, 1e-4f, 1.0f), saddleOf(horse), side);
    else {
        if (state == PETTING) pose.stroke(std::min(petted / 0.7f, 1.0f) * glm::clamp(1.0f - leaving / 0.45f, 0.0f, 1.0f), neckOf(horse, side), side);
        if (armed && raised > 0.0f) pose.aim(raised, aimAt, revolver.getKick());
        else if (armed && aimed > 0.0f) pose.look(aimAt);
        if (armed && revolver.isLoading()) pose.load(revolver.getLoading());
        pose.update(dt, body, ground);
    }
}

// not up the cliffs and not into deep water, like Horse::step
void Gaucho::stopAtCliffs(glm::vec2& velocity, glm::vec2 ahead) const{
    const glm::vec2 next = glm::vec2(body.position.x, body.position.z) + ahead * 0.5f, slope = slopeAt(next);
    const float steep = glm::length(slope);
    if (steep > 0.8f){
        const glm::vec2 above = slope / steep;
        const float into = glm::dot(velocity, above);
        velocity -= above * into * glm::smoothstep(STEEPEST - 0.25f, STEEPEST, steep) * (into > 0.0f ? 1.0f : glm::smoothstep(STEEPEST, STEEPEST + 0.5f, steep));
    }
    const float depth = waterHeight - ground(next);
    if (depth > DEEPEST - 0.2f && steep > 1e-3f){
        const glm::vec2 down = -slope / steep;
        velocity -= down * std::max(glm::dot(velocity, down), 0.0f) * glm::smoothstep(DEEPEST - 0.2f, DEEPEST, depth);
    }
}

// His legs go where he walks, or backwards, and the rest of him turns to the target
void Gaucho::walkAiming(float dt){
    auto approach = [dt](float rate){ return 1.0f - std::exp(-rate * dt); };
    auto between = [](float a, float b){ return std::remainder(a - b, glm::two_pi<float>()); };
    const float to = std::atan2(aimAt.x - body.position.x, body.position.z - aimAt.z), amount = std::min(glm::length(way), 1.0f);
    float legs = to - 0.45f; // while he stands, the right shoulder is in front
    if (amount > 0.05f){
        float off = between(std::atan2(way.x, -way.y), to);
        // straight to the side he can do both
        backwards = std::fabs(off) > (backwards ? 1.35f : 1.85f);
        if (backwards) off = between(off + glm::pi<float>(), 0.0f);
        legs = to + glm::clamp(off, -1.25f, 1.05f);
    }
    const float off = between(legs, body.heading);
    // small movements of the mouse don't turn his feet
    const float wanted = amount > 0.05f || std::fabs(off) > 0.5f || std::fabs(body.turn) > 0.4f ? glm::clamp(off * 9.0f, -7.0f, 7.0f) : 0.0f;
    body.turn += (wanted - body.turn) * approach(18.0f);
    body.heading = std::remainder(body.heading + body.turn * dt, glm::two_pi<float>());

    const glm::vec2 nose(std::sin(body.heading), -std::cos(body.heading));
    const float wading = std::max(waterHeight - ground({body.position.x, body.position.z}), 0.0f);
    const float speed = amount * WALK * (backwards ? -0.75f : 0.9f) * glm::mix(1.0f, 0.30f, glm::smoothstep(0.15f, 0.8f, wading));
    body.speed += glm::clamp(speed - body.speed, -7.0f * dt, 7.0f * dt);
    // exactly there where he wants to go
    glm::vec2 ahead = nose * (body.speed < 0.0f ? -1.0f : 1.0f);
    if (amount > 0.05f && glm::dot(ahead, way) > 0.5f * glm::length(way)) ahead = glm::normalize(way);
    glm::vec2 velocity = ahead * std::fabs(body.speed);
    stopAtCliffs(velocity, ahead);
    body.speed = glm::clamp(body.speed, -std::max(glm::dot(velocity, ahead), 0.0f) - 0.05f, std::max(glm::dot(velocity, ahead), 0.0f) + 0.05f);
    body.position.x += velocity.x * dt;
    body.position.z += velocity.y * dt;
}

void Gaucho::walk(float dt){
    auto approach = [dt](float rate){ return 1.0f - std::exp(-rate * dt); };
    const glm::vec2 p(body.position.x, body.position.z);
    glm::vec2 ahead(std::sin(body.heading), -std::cos(body.heading));

    float wanted = std::min(glm::length(way), 1.0f) * (running ? RUN : WALK);
    if (wanted > 0.0f){
        const float off = std::remainder(std::atan2(way.x, -way.y) - body.heading, glm::two_pi<float>());
        // he turns first when it is behind him
        wanted *= glm::mix(1.0f, 0.15f, glm::smoothstep(0.9f, 2.4f, std::fabs(off)));
        const float fastest = glm::mix(7.5f, 5.0f, glm::smoothstep(WALK, RUN, body.speed));
        body.turn += (glm::clamp(off * 9.0f, -fastest, fastest) - body.turn) * approach(18.0f);
    }
    else if (state != GOING_TO_HORSE && state != GOING_TO_NECK) body.turn -= body.turn * approach(14.0f);
    if (wanted > 0.0f || (state != GOING_TO_HORSE && state != GOING_TO_NECK)) body.heading = std::remainder(body.heading + body.turn * dt, glm::two_pi<float>());

    // --- slower uphill and in the water
    const float uphill = glm::dot(slopeAt(p + ahead * 0.4f), ahead), wading = std::max(waterHeight - ground(p), 0.0f);
    wanted *= glm::clamp(1.0f - 0.65f * std::max(uphill - 0.15f, 0.0f) - 0.4f * std::max(-uphill - 0.4f, 0.0f), 0.3f, 1.0f);
    wanted *= glm::mix(1.0f, 0.30f, glm::smoothstep(0.15f, 0.8f, wading));
    const float change = wanted > body.speed ? (body.speed < WALK ? 5.0f : 4.0f) : 8.0f;
    body.speed += glm::clamp(wanted - body.speed, -change * dt, change * dt);

    ahead = {std::sin(body.heading), -std::cos(body.heading)};
    glm::vec2 velocity = ahead * body.speed;
    stopAtCliffs(velocity, ahead);
    const float left = glm::dot(velocity, ahead);
    if (left < body.speed) body.speed += (std::max(left, 0.0f) - body.speed) * approach(10.0f);
    body.position.x += velocity.x * dt;
    body.position.z += velocity.y * dt;
}

void Gaucho::collide(const std::vector<Boat::Obstacle>& obstacles){
    const glm::vec2 ahead(std::sin(body.heading), -std::cos(body.heading));
    for (const Boat::Obstacle& o : obstacles){
        const glm::vec2 p(body.position.x, body.position.z), line = o.b - o.a;
        const float t = glm::clamp(glm::dot(p - o.a, line) / std::max(glm::dot(line, line), 1e-4f), 0.0f, 1.0f);
        const glm::vec2 away = p - (o.a + line * t);
        const float distance = glm::length(away), closest = o.radius + 0.27f;
        if (distance >= closest || distance < 1e-4f) continue;
        const glm::vec2 normal = away / distance;
        body.position.x += normal.x * std::min(closest - distance, 0.2f);
        body.position.z += normal.y * std::min(closest - distance, 0.2f);
        const float into = -glm::dot(ahead, normal);
        if (into > 0.0f) body.speed *= 1.0f - 0.25f * into * into;
    }
}

// ------------------------------------------------------------------------- seeing

void Gaucho::moveCamera(Camera& camera, GLFWwindow* window, float dt, const std::vector<Boat::Obstacle>& houses){
    if (dt <= 0.0f || std::fabs(cameraHeight - body.position.y) > 4.0f) cameraHeight = body.position.y;
    cameraHeight += (body.position.y - cameraHeight) * (1.0f - std::exp(-7.0f * dt));
    const glm::vec3 nose = getDirection();
    // while he climbs it glides between him and the place behind the horse
    const float high = isClimbing() ? glm::smoothstep(0.0f, 1.0f, up) : 0.0f;
    const glm::vec3 target = glm::mix(glm::vec3(body.position.x, cameraHeight + 1.25f, body.position.z), seat, high);
    // It only follows when he walks away from it. When he comes closer or stands still, it stays, and also while
    // the mouse turns it
    const glm::vec2 view = glm::normalize(glm::vec2(camera.direction.x, camera.direction.z) + 1e-5f);
    const float along = glm::dot(view, glm::vec2(nose.x, nose.z));
    const float over = glm::smoothstep(0.0f, 1.0f, aimed);
    const float still = state == WALKING ? glm::smoothstep(1.5f, 3.0f, chase.getSinceLook()) : 1.0f;
    const float rate = still * (1.0f - over) * (state == GETTING_ON ? 2.5f * high : 1.5f * glm::smoothstep(0.2f, 1.6f, body.speed) * glm::smoothstep(-0.55f, 0.5f, along));
    const float distance = glm::mix(glm::mix(3.6f, 5.4f, high), 1.75f, over);
    if (over > 0.0f || state == WALKING) chase.keep();
    chase.speed = glm::mix(1.0f, 0.55f, over);
    chase.follow(camera, window, target, std::atan2(nose.z, nose.x), glm::radians(-9.0f), distance, glm::clamp(body.speed * 0.12f, 0.0f, 0.6f), rate, dt);
    if (window && glfwGetKey(window, GLFW_KEY_C) == GLFW_PRESS)
        ChaseCamera::lookFrom(camera, target - Y_AXIS * 0.25f, nose * 2.7f - glm::cross(nose, Y_AXIS) * 1.2f + Y_AXIS * 0.2f);

    // over his right shoulder, so that he isn't in front of what he aims at
    if (over > 0.0f){
        const glm::vec3 right = glm::normalize(glm::cross(camera.direction, Y_AXIS));
        camera.position += over * (right * 0.52f + Y_AXIS * 0.36f);
    }

    // closer to him when a house is in the way
    const glm::vec3 back = camera.position - target;
    float room = 1.0f;
    for (float t = 0.1f; t <= 1.0f && room >= 1.0f; t += 0.05f){
        const glm::vec2 q(target.x + back.x * t, target.z + back.z * t);
        for (const Boat::Obstacle& o : houses){
            const glm::vec2 line = o.b - o.a;
            const float s = glm::clamp(glm::dot(q - o.a, line) / std::max(glm::dot(line, line), 1e-4f), 0.0f, 1.0f);
            if (glm::distance(q, o.a + line * s) < o.radius + 0.25f){ room = std::max(t - 0.05f, 0.2f); break; }
        }
    }
    cameraRoom = room < cameraRoom ? room : cameraRoom + (room - cameraRoom) * (1.0f - std::exp(-3.0f * dt));
    camera.position = target + back * cameraRoom;
    const float height = covered ? body.position.y : std::max(ground({camera.position.x, camera.position.z}), waterHeight);
    camera.position.y = std::max(camera.position.y, height + 0.45f);
}

void Gaucho::draw(Shader& shader){
    if (isDrawn()) drawAs(shader, GauchoPose::getModel(body), pose.getMatrices(), glm::vec4(0.0f));
}

void Gaucho::drawGun(Shader& shader){
    if (armed && canShoot() && (state == WALKING || holding > 0.0f)) revolver.draw(shader, getGun());
}

void Gaucho::drawAs(Shader& shader, const glm::mat4& matrix, const std::vector<glm::mat4>& bones, glm::vec4 poncho){
    if (data.indices.empty()) return;
    if (!model) model = std::make_unique<HorseModel>(directory, data, std::vector<std::string>{"gaucho.jpg"}, std::vector<std::string>{});
    if (armed != closed){
        closed = armed;
        HorseModel::Data bent = data;
        if (closed) GauchoPose::closeHand(bent);
        model->bend(bent);
    }
    shader.setVec4("poncho", poncho);
    model->draw(shader, matrix, bones, glm::vec3(0.0f), HorseModel::ALL);
}
