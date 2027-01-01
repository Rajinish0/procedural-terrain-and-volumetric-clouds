#include "floats.h"
#include "waves.h"

void Floats::update(float dt){
    sinceWater += dt;
    sinceGround += dt;
    rushing *= std::exp(-4.0f * dt); // touch makes it louder again
}

bool Floats::isNear(const RigidBody& body) const{
    const glm::vec3 pos = body.getPos();
    return water.depth && std::fabs(pos.y - water.height) < 5.0f && water.depth({pos.x, pos.z}) > 0.0f;
}

bool Floats::splashed(Splash& splash){
    if (splashes.empty()) return false;
    splash = splashes.back();
    splashes.pop_back();
    return true;
}

glm::vec3 Floats::touch(const RigidBody& body, glm::vec3 rudders, float dt, glm::vec3& acc, glm::vec3 spin){
    if (!isNear(body)){
        contact = 0.0f;
        return spin;
    }
    const glm::vec3 pos = body.getPos(), linearVel = body.getLinearVel(), nose = body.getDirection();
    const glm::vec2 here(pos.x, pos.z), ahead = glm::normalize(glm::vec2(nose.x, nose.z) + 1e-5f), right(-ahead.y, ahead.x);
    auto wave = [&](glm::vec2 p){ return Waves::height(p, water.time, water.waves); };
    const float front = wave(here + ahead * 2.2f), back = wave(here - ahead * 2.2f), starboard = wave(here + right * 1.2f), port = wave(here - right * 1.2f);

    const float deep = water.height + 0.25f * (front + back + starboard + port) - (pos.y - KEEL);
    contact = glm::clamp(deep / 0.16f, 0.0f, 1.0f);
    skim = glm::clamp((deep + 0.20f) / 0.32f, 0.0f, 1.0f);

    const glm::vec2 velocity(linearVel.x, linearVel.z);
    const float forwards = glm::dot(velocity, ahead), sideways = glm::dot(velocity, right), speed = std::fabs(forwards);
    const float gliding = glm::smoothstep(8.0f, 18.0f, speed);

    // the harder it comes down, the more water is thrown out during the next moments
    const float hit = contact > 0.0f ? glm::clamp(0.12f * (-linearVel.y - 0.3f), 0.0f, 1.0f) : 0.0f;
    if (contact > 0.0f && sinceWater > 0.5f) splashes.push_back({{pos.x, water.height, pos.z}, linearVel, hit, true, {}, 0.0f});
    impact = std::max(impact * std::exp(-2.2f * dt), hit);
    if (const float strength = skim * glm::smoothstep(3.0f, 15.0f, speed) * (0.6f + impact); strength > 0.01f){
        // slow floats push the water away with the bow, fast ones only touch it up to the step in the middle
        const glm::vec2 middle = here + ahead * glm::mix(1.90f, 0.20f, gliding);
        for (float side : {-1.0f, 1.0f})
            for (float edge : {-1.0f, 1.0f}){
                const glm::vec2 p = middle + right * (1.0f * side + 0.28f * edge), out = right * edge;
                splashes.push_back({{p.x, water.height + 0.03f, p.y}, linearVel, strength * (edge == side ? 1.0f : 0.35f), false, {out.x, 0.0f, out.y}, dt});
            }
    }
    // it starts at once and fades out slower, so that it doesn't stutter while the plane jumps over the waves
    const float rush = skim * glm::smoothstep(1.5f, 20.0f, speed + 0.6f * std::fabs(sideways)) * (0.75f + 0.25f * contact) * (1.0f + 0.6f * impact);
    if (rush > rushing) rushing += (std::min(rush, 1.0f) - rushing) * (1.0f - std::exp(-18.0f * dt));
    if (splashes.size() > 64) splashes.erase(splashes.begin(), splashes.end() - 64);
    if (contact <= 0.0f) return spin;
    sinceWater = 0.0f;

    // --- up and down
    acc.y += REngine::GRAVITY * deep / DRAFT * (1.0f + gliding) + 300.0f * std::max(deep - 0.50f, 0.0f);
    acc.y -= linearVel.y * (linearVel.y < 0.0f ? 14.0f : 8.0f) * contact;

    // --- the floats only want to go forwards
    const glm::vec2 drag = ahead * (forwards * glm::mix(0.30f, 0.10f, gliding)) + right * (sideways * 2.5f);
    acc -= glm::vec3(drag.x, 0.0f, drag.y) * contact;

    // --- A and D move the small rudders in the water, the wings can't bank here
    const float steering = glm::clamp(rudders.y + rudders.z, -1.0f, 1.0f);
    const float turn = steering * glm::radians(38.0f) * glm::clamp(0.35f + speed / 8.0f, 0.0f, 1.0f) * glm::mix(1.0f, 0.4f, gliding);
    const float elevator = rudders.x * glm::smoothstep(4.0f, 16.0f, speed);
    const float wantedPitch = std::max((front - back) / 4.4f * (1.0f - gliding) + 0.02f + 0.05f * gliding
                                       + 0.07f * glm::smoothstep(3.0f, 8.0f, speed) * glm::smoothstep(16.0f, 9.0f, speed) + elevator * 0.13f, -0.03f);
    const float wantedBank = (starboard - port) / 2.4f * (1.0f - gliding) - 0.004f * turn * speed;
    const glm::vec3 onWater = glm::normalize(glm::cross(nose, Y_AXIS)) * ((wantedPitch - body.getClimb()) * 4.0f)
                            - nose * ((wantedBank - body.getBank()) * 5.0f) + Y_AXIS * turn;
    return glm::mix(spin, onWater, contact);
}

void Floats::stayAfloat(RigidBody& body) const{
    if (contact <= 0.0f) return;
    glm::vec3 pos = body.getPos(), linearVel = body.getLinearVel();
    const float lowest = water.height + KEEL - 0.70f;
    if (pos.y < lowest){
        pos.y += std::min(lowest - pos.y, 0.25f);
        linearVel.y = std::max(linearVel.y, 0.0f);
    }

    const glm::vec3 nose = body.getDirection();
    const glm::vec2 ahead = glm::normalize(glm::vec2(nose.x, nose.z) + 1e-5f), right(-ahead.y, ahead.x);
    auto pushBack = [&](glm::vec2 normal, float depth){
        pos.x += normal.x * depth;
        pos.z += normal.y * depth;
        const float into = linearVel.x * normal.x + linearVel.z * normal.y;
        if (into < 0.0f) linearVel -= glm::vec3(normal.x, 0.0f, normal.y) * into;
    };
    const glm::vec2 points[] = {{1.0f, 2.8f}, {-1.0f, 2.8f}, {1.0f, -1.8f}, {-1.0f, -1.8f}, {4.7f, 0.9f}, {-4.7f, 0.9f}, {2.7f, 0.9f}, {-2.7f, 0.9f}, {0.0f, 0.6f}};
    for (int i = 0; i < 9; ++i){
        const glm::vec2 offset = right * points[i].x + ahead * points[i].y;
        if (i < 4){ // the wings can be above the beach
            const glm::vec2 p = glm::vec2(pos.x, pos.z) + offset;
            const float missing = DRAFT + 0.12f - water.depth(p), r = 1.0f;
            if (missing > 0.0f){
                const glm::vec2 deeper = glm::vec2(water.depth(p + glm::vec2(r, 0.0f)) - water.depth(p - glm::vec2(r, 0.0f)),
                                                   water.depth(p + glm::vec2(0.0f, r)) - water.depth(p - glm::vec2(0.0f, r))) / (2.0f * r);
                const float slope = glm::length(deeper);
                if (slope > 1e-4f) pushBack(deeper / slope, std::min(missing / std::max(slope, 0.2f), 0.5f));
            }
        }
        for (const Boat::Obstacle& o : water.obstacles){
            const glm::vec2 p = glm::vec2(pos.x, pos.z) + offset, line = o.b - o.a;
            const float t = glm::clamp(glm::dot(p - o.a, line) / std::max(glm::dot(line, line), 1e-4f), 0.0f, 1.0f);
            const glm::vec2 away = p - (o.a + line * t);
            const float distance = glm::length(away), closest = o.radius + 0.70f;
            if (distance < closest && distance > 1e-4f) pushBack(away / distance, std::min(closest - distance, 0.5f));
        }
    }
    body.setPos(pos);
    body.setLinearVel(linearVel);
}

void Floats::slideOnLand(RigidBody& body, glm::vec3 rudders, float dt){
    if (!water.depth) return;
    glm::vec3 pos = body.getPos();
    auto ground = [&](glm::vec2 p){ return water.height - water.depth(p); };
    // nothing is that steep
    if (pos.y > ground({pos.x, pos.z}) + 40.0f) return;

    // the floats, the nose, the wings and the tail: right, up, ahead
    const glm::vec3 points[] = {{1.0f, -KEEL, 2.6f}, {-1.0f, -KEEL, 2.6f}, {1.0f, -KEEL, -1.8f}, {-1.0f, -KEEL, -1.8f},
                                {0.0f, -0.3f, 3.2f}, {4.7f, 0.2f, 0.9f}, {-4.7f, 0.2f, 0.9f}, {0.0f, -0.2f, -4.0f}};
    const glm::quat orient = body.getOrient();
    glm::vec3 velocity = body.getLinearVel(), normal(0.0f, 1.0f, 0.0f);
    const float before = glm::length(velocity);
    bool touches = false;
    for (int again = 0; again < 4; ++again){
        float deepest = 0.0f;
        glm::vec2 where(0.0f);
        for (const glm::vec3& q : points){
            const glm::vec3 p = pos + orient * glm::vec3(q.x, q.y, -q.z);
            const float land = ground({p.x, p.z});
            if (land < water.height - DRAFT) continue; // there it floats
            if (land - p.y > deepest){ deepest = land - p.y; where = {p.x, p.z}; }
        }
        if (deepest <= 0.0f) break;
        touches = true;
        const float r = 0.8f;
        normal = glm::normalize(glm::vec3(ground(where - glm::vec2(r, 0.0f)) - ground(where + glm::vec2(r, 0.0f)), 2.0f * r,
                                          ground(where - glm::vec2(0.0f, r)) - ground(where + glm::vec2(0.0f, r))));
        pos += normal * (deepest * normal.y + 0.002f);
        const float into = -glm::dot(velocity, normal);
        if (into > 0.0f){
            velocity += normal * into;
            bump = std::max(bump, into);
        }
    }
    // whatever happens
    pos.y = std::max(pos.y, ground({pos.x, pos.z}) + 0.9f);
    if (!touches){
        if (pos != body.getPos()) body.setPos(pos);
        return;
    }
    sinceGround = 0.0f;

    // --- the grass slows it down, but it doesn't hold it on a slope
    const float speed = glm::length(velocity);
    if (speed > 1e-4f) velocity *= std::max(1.0f - 0.20f * REngine::GRAVITY * normal.y * dt / speed, 0.0f);

    // --- it lies on the ground like this
    const glm::vec3 nose = body.getDirection();
    const glm::vec2 ahead = glm::normalize(glm::vec2(nose.x, nose.z) + 1e-5f), right(-ahead.y, ahead.x), level(velocity.x, velocity.z);
    const float fast = glm::smoothstep(10.0f, 20.0f, speed);
    float pitch = glm::clamp(std::atan2(-glm::dot(glm::vec2(normal.x, normal.z), ahead), normal.y), -0.75f, 0.75f);
    pitch += rudders.x * 0.13f * glm::smoothstep(4.0f, 16.0f, speed);
    if (body.getClimb() > pitch) pitch = glm::mix(pitch, body.getClimb(), fast); // it takes off
    const float bank = glm::clamp(std::atan2(-glm::dot(glm::vec2(normal.x, normal.z), right), normal.y), -0.7f, 0.7f);
    // and it turns to where it goes, or down the slope when it stands on a steep one
    float turn = glm::clamp(rudders.y + rudders.z, -1.0f, 1.0f) * glm::radians(40.0f) * glm::clamp(0.35f + speed / 8.0f, 0.0f, 1.0f);
    const float steep = glm::length(glm::vec2(normal.x, normal.z));
    const bool slow = speed < 5.0f;
    const glm::vec2 way = slow ? glm::vec2(normal.x, normal.z) : level;
    const float amount = slow ? glm::smoothstep(0.20f, 0.40f, steep) : 1.0f;
    if (glm::length(way) > 1e-3f) turn -= 1.6f * amount * std::atan2(glm::dot(way, right), glm::dot(way, ahead));
    const glm::vec3 spin = glm::normalize(glm::cross(nose, Y_AXIS)) * ((pitch - body.getClimb()) * 5.0f) - nose * ((bank - body.getBank()) * 5.0f) + Y_AXIS * turn;
    body.setPos(pos);
    body.setLinearVel(velocity);
    body.turnTowards(spin, (1.0f - std::exp(-22.0f * dt)) / std::max(dt, 1e-5f));
}
