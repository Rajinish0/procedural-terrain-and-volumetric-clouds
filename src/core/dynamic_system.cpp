#include "dynamic_system.h"
#include "waves.h"
#include "weather.h"

DynamicSystem::DynamicSystem(Camera& camera, Shader& shader, Shader& normalShader, Shader& airplaneShader,
    Shader& waterShader, Airplane& airplane, float maxHeight, float waterHeight)
        :waterHeight(waterHeight), terrain(camera), villages(waterHeight), trees(waterHeight), rocks(waterHeight), grass(waterHeight), birds(waterHeight), boat(waterHeight),
        horse("models/horse", waterHeight, [this](glm::vec2 p){ return railway.heightAt(p, Village::height(p), horse.getPos().y); }),
        gaucho("models/gaucho", waterHeight, [this](glm::vec2 p){ return std::max(railway.heightAt(p, Village::height(p), gaucho.getPos().y), villages.pierAt(p, Village::height(p))); }),
        buggy(waterHeight, [this](glm::vec2 p){ return railway.heightAt(p, Village::height(p), buggy.getPos().y - 0.5f); }),
        race("models/buggy", waterHeight, {[](glm::vec2 p){ return Village::height(p); }, [this](glm::vec3 p, float around, std::vector<Boat::Obstacle>& obstacles){ findObstacles(p, around, obstacles); },
            [this](glm::vec3 p, float around, std::vector<Boat::Obstacle>& obstacles){ findLiving(p, around, obstacles); }}),
        // the pillars of the bridges are like shallow water for the ships
        traffic(waterHeight, [this, waterHeight](glm::vec2 p){ return railway.isPier(p, 3.0f) ? 0.0f : waterHeight - Village::height(p, 6); }),
        railway(waterHeight),
        people("models/people", waterHeight, worldOfPeople()), riders("models/horse", waterHeight, worldOfRiders()), herds("models/horse", waterHeight, worldOfHerds()),
        targets({[this](glm::ivec2 cell){ return villages.enabled ? villages.find(cell) : nullptr; }, [](glm::vec2 p){ return Village::height(p); }, [this](glm::vec3 p){ return isSunlit(p); }}),
        seaLife(waterHeight, [waterHeight](glm::vec2 p){ return waterHeight - Village::height(p, 5); }),
        camera(camera), airplane(airplane), shader(shader), normalShader(normalShader), airplaneShader(airplaneShader), waterShader(waterShader),
        noiseTexture(funcs::genNoiseTexture()), water(waterShader, waterHeight, noiseTexture)
        {
            airplane.floats.water.height = waterHeight;
            airplane.floats.water.depth = [waterHeight](glm::vec2 p){ return waterHeight - Village::height(p); };

            ground.create();

            for (Shader* s : {&shader, &farTerrainShader, &tunnelTerrainShader, &grassShader, &rockShader, &horseShader, &railwayShader, &homesteadShader, &raceShader, &targetsShader}){
                s->use();
                s->setFloat("maxHeight", maxHeight);
                s->setFloat("waterHeight", waterHeight);
                s->setInt("noiseMap", 3);
            }

            normalShader.use();
            normalShader.setFloat("maxHeight", maxHeight);

            setLighting(Lighting{});
        }

// ------------------------------------------------------------------------- moving

void DynamicSystem::update(float dt){
    waveTime = std::fmod((float)glfwGetTime(), 1000.0f);
    boat.waveStrength = getWaves();
    if (isSailing()) steerBoat();
    if (!waiting && isAirplaneVisible()) moveAirplane(dt);
    boat.update(dt, waveTime);
    if (isSailing()) boat.moveCamera(camera, window, dt);
    moveHorse(dt);
    moveGaucho(dt);
    horse.riderHidden = gaucho.isDrawn();
    horse.reinsAt = gaucho.getReins();
    moveBuggy(dt);
    movePeople(dt);
    moveHerds(dt);
    if (!waiting) targets.update(dt, camera.position, camera.direction);
    updateWake(dt);
    birds.update(dt, getPlayerPos(), storm > 0.4f ? -1.0f : sunHeight); // they don't like rain
    updateCameraVelocity(dt);
    rain.update(dt, waveTime, !isFlying() ? 0.65f * glm::vec3(cameraVelocity.x, 0.0f, cameraVelocity.z) : glm::vec3(0.0f));

    const glm::vec2 player(getPlayerPos().x, getPlayerPos().z);
    villages.findPiers(player, 900.0f, piers);
    if (!waiting && !villages.busy()) traffic.update(dt, waveTime, getWaves(), player, boat.isPlaced() ? &boat : nullptr, piers);
    // the trains brake for both of them
    const glm::vec3 feet = isOnFoot() && !railway.isOnTrack(horse.getPos()) ? gaucho.getPos() : isDriving() ? buggy.getPos() - Y_AXIS * 0.5f : horse.getPos();
    railway.animals.clear();
    herds.forEach([this](Herds::Wild& w){ if (railway.isOnTrack(w.horse->getPos())) railway.animals.push_back(w.horse->getPos()); });
    if (!waiting) railway.update(dt, camera.position, isRiding() || isDriving() ? &feet : nullptr);
    updateSeaLife(dt);
    homestead.herds = (int)herds.getSettled().size();
    homestead.update(dt, camera.position);
    water.update(dt);
}

void DynamicSystem::updatePaused(float dt){
    triggerDown = true; // a click in the menu isn't a shot
    waveTime = std::fmod((float)glfwGetTime(), 1000.0f);
    rain.update(dt, waveTime, glm::vec3(0.0f));
}

void DynamicSystem::steerBoat(){
    const glm::vec2 here(boat.getPos().x, boat.getPos().z);
    villages.findObstacles(here, boat.obstacles);
    traffic.addObstacles(here, boat.obstacles);
    railway.findObstacles(here, 30.0f, boat.obstacles);
    homestead.findObstacles(here, 12.0f, boat.obstacles);
    if (airplane.isFloating()){
        const glm::vec3 p = airplane.getPos(), nose = airplane.getDirection(), right = glm::cross(nose, Y_AXIS);
        auto flat = [&p](glm::vec3 d){ return glm::vec2(p.x + d.x, p.z + d.z); };
        boat.obstacles.push_back({flat(nose * 2.4f), flat(nose * -2.0f), 1.6f});
        boat.obstacles.push_back({flat(nose * 1.0f + right * 4.6f), flat(nose * 1.0f - right * 4.6f), 0.6f});
    }
    if (window) boat.readKeys(window);
}

void DynamicSystem::findObstacles(glm::vec3 position, float around, std::vector<Boat::Obstacle>& obstacles, bool onFoot) const{
    const glm::vec2 here(position.x, position.z);
    villages.findObstacles(here, obstacles, !onFoot);
    villages.findHouses(here, obstacles);
    trees.findTrunks(here, around, obstacles);
    rocks.findBoulders(here, around, obstacles);
    railway.findObstacles(position, around, obstacles);
    railway.findRailings(position, obstacles);
    homestead.findObstacles(here, around, obstacles);
    targets.findObstacles(here, around, obstacles);
    race.findObstacles(here, around, obstacles, false);
    if (buggy.isPlaced() && !isDriving() && glm::distance(position, buggy.getPos()) < around + 2.0f){
        const glm::vec2 at(buggy.getPos().x, buggy.getPos().z), nose = 0.85f * glm::vec2(buggy.getDirection().x, buggy.getDirection().z);
        obstacles.push_back({at - nose, at + nose, 0.85f});
    }
}

// ------------------------------------------------------------------------- the others

People::World DynamicSystem::worldOfPeople(){
    People::World w;
    w.ground = [this](glm::vec2 p){
        const float land = Village::height(p);
        return std::max({land, railway.heightAt(p, land, land), villages.pierAt(p, land)});
    };
    w.village = [this](glm::ivec2 cell){ return villages.enabled ? villages.find(cell) : nullptr; };
    w.obstacles = [this](glm::vec2 p, std::vector<Boat::Obstacle>& obstacles){
        trees.findTrunks(p, 2.5f, obstacles);
        rocks.findBoulders(p, 2.5f, obstacles);
    };
    // it runs in the background, that is why it doesn't ask the railway
    w.isBlocked = [water = waterHeight](glm::vec2 p){
        for (const auto& track : Stretch::around(glm::ivec2(glm::floor(p / Village::CELL)), 0.0f, water))
            if (track->distanceTo(p) < 6.5f) return true;
        return false;
    };
    w.sunlit = [this](glm::vec3 p){ return isSunlit(p); };
    w.stands = [this](glm::vec2 p, std::vector<People::Stand>& stands){
        std::vector<RailwayModels::Platform> platforms;
        railway.findPlatforms(p, 190.0f, platforms);
        if (platforms.size() > 2) platforms.resize(2); // both halves of the nearest station
        for (const RailwayModels::Platform& q : platforms)
            for (float d : {6.5f, 9.0f, 14.5f}){
                const glm::vec2 at = glm::vec2(q.middle.x, q.middle.z) + q.along * d + q.right * (2.7f + 0.04f * d);
                stands.push_back({at, std::atan2(-q.right.x, q.right.y)});
            }
    };
    return w;
}

Riders::World DynamicSystem::worldOfRiders(){
    Riders::World w;
    w.ground = [this](glm::vec2 p){ const float land = Village::height(p); return railway.heightAt(p, land, land); };
    w.isRideable = [this](glm::vec2 p){
        const float h = Village::height(p, 5), r = 3.0f;
        if (h < waterHeight + 0.5f || !Homestead::isFree(p, 3.0f)) return false;
        const glm::vec2 slope = glm::vec2(Village::height(p + glm::vec2(r, 0), 5) - Village::height(p - glm::vec2(r, 0), 5),
                                          Village::height(p + glm::vec2(0, r), 5) - Village::height(p - glm::vec2(0, r), 5)) / (2.0f * r);
        if (glm::length(slope) > 0.55f || railway.trackIn(p) != glm::vec4(0.0f)) return false;
        const Village* v = villages.find(glm::ivec2(glm::floor(p / Village::CELL)));
        return !v || v->toHouse(p) > 1.5f;
    };
    w.obstacles = [this](glm::vec3 p, float around, std::vector<Boat::Obstacle>& obstacles){
        findObstacles(p, around, obstacles);
        race.findObstacles({p.x, p.z}, around, obstacles, true);
        herds.findObstacles({p.x, p.z}, around, obstacles);
    };
    w.sunlit = [this](glm::vec3 p){ return isSunlit(p); };
    return w;
}

Herds::World DynamicSystem::worldOfHerds(){
    Herds::World w;
    w.ground = [this](glm::vec2 p, float feet){ return railway.heightAt(p, Village::height(p), feet); };
    w.isKnown = [this](glm::vec2 p){ return villages.find(glm::ivec2(glm::floor(p / Village::CELL))) != nullptr; };
    auto steep = [](glm::vec2 p, float r){
        return glm::length(glm::vec2(Village::height(p + glm::vec2(r, 0), 5) - Village::height(p - glm::vec2(r, 0), 5),
                                     Village::height(p + glm::vec2(0, r), 5) - Village::height(p - glm::vec2(0, r), 5))) / (2.0f * r);
    };
    w.isMeadow = [this, steep](glm::vec2 p){
        const float h = Village::height(p, 5) - waterHeight;
        if (h < 0.8f || h > 45.0f || !Homestead::isFree(p, 6.0f) || steep(p, 2.5f) > 0.30f || Forest::density(p, h) > 0.35f) return false;
        const Village* v = villages.find(glm::ivec2(glm::floor(p / Village::CELL)));
        return (!v || v->toHouse(p) > 14.0f) && railway.trackIn(p) == glm::vec4(0.0f) && !race.isNear(p, 3.0f);
    };
    w.isPassable = [this, steep](glm::vec2 p){
        if (Village::height(p, 5) < waterHeight - 0.45f || steep(p, 2.0f) > 0.62f) return false;
        if (Homestead::toFence(p) < 0.8f || glm::distance(p, Homestead::WRECK) < 9.0f || glm::distance(p, Homestead::CABIN) < 4.5f) return false;
        const Village* v = villages.find(glm::ivec2(glm::floor(p / Village::CELL)));
        return !v || v->toHouse(p) > 1.5f;
    };
    w.obstacles = [this](glm::vec3 p, float around, std::vector<Boat::Obstacle>& obstacles){ findObstacles(p, around, obstacles); };
    w.sunlit = [this](glm::vec3 p){ return isSunlit(p); };
    w.pasture = {&Homestead::isInside, Homestead::MEADOW, 30.0f, Homestead::OUTSIDE, Homestead::INSIDE};
    return w;
}

void DynamicSystem::moveHerds(float dt){
    if (waiting) return;
    Herds::Player player;
    player.kind = isOnFoot() ? Herds::Player::ON_FOOT : isRiding() || isDriving() ? Herds::Player::RIDING : isSailing() ? Herds::Player::SAILING : Herds::Player::FLYING;
    player.position = getPlayerPos();
    const glm::vec3 nose = getPlayerDirection();
    player.ahead = glm::normalize(glm::vec2(nose.x, nose.z) + 1e-5f);
    player.velocity = isFlying() ? airplane.getLinearVel() : nose * (isOnFoot() ? gaucho.getSpeed() : isRiding() ? horse.getSpeed() : isDriving() ? buggy.getSpeed() : boat.getSpeed());
    player.visits = isOnFoot() ? stroked : nullptr;
    player.strokes = player.visits && gaucho.isPetting() != 0.0f;
    player.horse = horse.isPlaced() ? &horse : nullptr;
    herds.forEach([&](Herds::Wild& w){
        w.horse->waveStrength = getWaves();
        w.horse->waveTime = waveTime - std::min(dt, 0.1f);
    });
    herds.update(dt, camera.position, camera.direction, player);
    Herds::Step step;
    while (herds.stepped(step)) stepOn(step.position, step.velocity, step.strength, step.ago, false, step.normal);
    herds.forEach([&](Herds::Wild& w){
        HorsePose& pose = w.horse->getPose();
        if (glm::distance(w.horse->getPos(), camera.position) > 40.0f) return;
        if (pose.gulped()) seaLife.sip(w.horse->getLips());
        if (pose.getDripping() > 0.0f) seaLife.drip(w.horse->getLips(), pose.getDripping(), dt);
    });
}

void DynamicSystem::greet(){
    if (!isRiding() || greeting < 2.5f) return;
    greeting = 0.0f;
    if (gaucho.isOnFoot()) gaucho.getPose().wave();
    else if (!gaucho.isArmed()) horse.getPose().wave();
    else greeting = 2.5f; // not with the revolver in his hand
}

void DynamicSystem::movePeople(float dt){
    if (waiting || dt <= 0.0f) return;
    greeting += dt;
    People::Player player;
    player.position = getPlayerPos();
    const glm::vec3 nose = getPlayerDirection(), way = (player.position - lastPlayer) / dt;
    lastPlayer = player.position;
    player.ahead = glm::normalize(glm::vec2(nose.x, nose.z) + 1e-5f);
    if (glm::length(way) < 60.0f) player.velocity = {way.x, way.z};
    player.half = isDriving() ? 1.6f : isRiding() && !isOnFoot() ? 1.1f : 0.0f;
    player.greets = greeting > 0.5f && greeting < 1.6f; // when they have seen it
    // at night only a few are still outside, and rain isn't nice either
    const float day = glm::smoothstep(-0.22f, 0.02f, sunHeight);
    people.update(dt, camera.position, player, glm::mix(0.10f, 1.0f, day) * (1.0f - 0.65f * glm::smoothstep(0.25f, 0.6f, storm)));
    riders.update(dt, player, glm::normalize(glm::vec2(camera.direction.x, camera.direction.z) + 1e-5f), isFlying() || villages.busy() ? 0 : day > 0.5f ? Riders::MOST : 1);
    People::Step step;
    while (people.stepped(step)) stepOn(step.position, glm::vec2(0.0f), step.strength, 0.0f, true, Y_AXIS);
}

void DynamicSystem::moveHorse(float dt){
    if (!horse.isPlaced() || (!called && glm::distance(horse.getPos(), camera.position) > 500.0f)) return;
    const bool ridden = isRiding() && !gaucho.isOnFoot();
    horse.obstacles.clear();
    if (ridden || called) findObstacles(horse.getPos(), 6.0f + 1.3f * std::fabs(horse.getSpeed()), horse.obstacles);
    if (ridden || called){
        const glm::vec2 here(horse.getPos().x, horse.getPos().z);
        people.findObstacles(here, 4.0f + 0.8f * std::fabs(horse.getSpeed()), horse.obstacles);
        riders.findObstacles(here, 6.0f, horse.obstacles);
        herds.findObstacles(here, 6.0f, horse.obstacles);
        race.findObstacles(here, 6.0f, horse.obstacles, true);
    }
    if (ridden){
        if (window) horse.readKeys(window);
        if (wantsOff){
            const float speed = horse.getSpeed();
            horse.steer(speed > 0.0f ? -1.0f : 0.0f, 0.0f);
            if (std::fabs(speed) < 0.6f){
                gaucho.obstacles = horse.obstacles;
                gaucho.climb(horse); // not where the water is too deep for him
                wantsOff = called = false;
            }
        }
    }
    else if (called) bringHorse(dt);
    horse.ridden = isRiding() && !gaucho.isOnFoot();
    horse.alert = called || (gaucho.isOnFoot() && gaucho.getState() != Gaucho::WALKING);
    horse.petted = stroked ? 0.0f : gaucho.isPetting();
    horse.waveStrength = getWaves();
    horse.waveTime = waveTime - std::min(dt, 0.25f);
    horse.update(dt);
    horse.covered = railway.inTunnel(horse.getPos() + Y_AXIS) > 0.0f;
    if (horse.ridden){
        if (window) readMouse();
        horse.moveCamera(camera, window, dt, gaucho.getAim());
        railway.confine(horse.getPos() + Y_AXIS * 1.95f, camera.position);
        rideWithGun(dt);
    }

    HorsePose& pose = horse.getPose();
    if (pose.gulped()) seaLife.sip(horse.getLips());
    if (pose.getDripping() > 0.0f) seaLife.drip(horse.getLips(), pose.getDripping(), dt);
    HorsePose::Step step;
    const glm::vec3 nose = horse.getDirection();
    while (pose.stepped(step))
        stepOn(step.position, glm::vec2(nose.x, nose.z) * horse.getSpeed(), step.strength, step.ago, false, horse.getGroundNormal(), horse.ridden);
}

// The sound, the splash or the dust of a hoof or a boot
void DynamicSystem::stepOn(glm::vec3 position, glm::vec2 velocity, float strength, float ago, bool boot, glm::vec3 normal, bool saddle){
    const glm::vec2 p(position.x, position.z);
    const Village* village = villages.find(glm::ivec2(glm::floor(p / Village::CELL)));
    const float above = position.y - waterHeight, slope = std::acos(glm::clamp(normal.y, -1.0f, 1.0f));
    const bool track = railway.isOnTrack(position), path = track || (village && village->isPath(p));
    const bool snow = !track && slope < 0.75f && Weather::snowCover(above, winter) > 0.6f;
    HoofSound::Ground ground = above < 0.02f ? HoofSound::WATER : !snow && (path || slope > 0.55f) ? HoofSound::HARD : snow && boot ? HoofSound::SNOW : HoofSound::SOFT;
    hoofSounds.push_back({ground, strength, position, ago, boot, saddle});
    if (hoofSounds.size() > 32) hoofSounds.erase(hoofSounds.begin(), hoofSounds.end() - 32);
    if (boot) strength *= 0.45f; // he isn't as heavy
    if (ground == HoofSound::WATER) seaLife.step({p.x, waterHeight + 0.02f, p.y}, velocity, strength, true);
    else if (strength > (boot ? 0.3f : 0.4f) && storm < 0.3f && (snow || path || above < 2.2f)) seaLife.step(position + Y_AXIS * 0.05f, velocity, strength, false);
}

void DynamicSystem::climb(){
    if (!isRiding()) return;
    if (!gaucho.isOnFoot()) wantsOff = true;
    else if (gaucho.climb(horse)) called = false;
}

void DynamicSystem::pet(){
    if (!isRiding()) return;
    if (!gaucho.isOnFoot()){ if (!gaucho.isArmed()) horse.getPose().pat(); }
    else {
        const glm::vec3 p = gaucho.getPos();
        const Horse* other = gaucho.getState() == Gaucho::PETTING ? stroked : herds.friendly({p.x, p.z}, Gaucho::CLOSE + 1.0f);
        // the wild one first, his own is always there
        if (other && gaucho.pet(*other)) stroked = other;
        else if (gaucho.pet(horse)){ stroked = nullptr; called = false; }
    }
}

bool DynamicSystem::whistle(){
    if (!isOnFoot() || !gaucho.whistle()) return false;
    called = true;
    callTime = stuckTime = 0.0f;
    nearest = 1e6f;
    return true;
}

// It hears him and comes. When it is far away or can't find a way, it comes from another place
void DynamicSystem::bringHorse(float dt){
    callTime += dt;
    if (callTime < 0.9f) return;
    const glm::vec3 player = gaucho.getPos();
    const glm::vec2 to(player.x, player.z);
    const float distance = glm::distance(glm::vec2(horse.getPos().x, horse.getPos().z), to);
    if (distance < nearest - 0.5f){
        nearest = distance;
        stuckTime = 0.0f;
    }
    else if (distance > 9.0f || horse.getSpeed() < 0.6f) stuckTime += dt; // otherwise it follows him while he walks
    if (distance > 95.0f || (stuckTime > 5.0f && distance > 9.0f) || (callTime > 18.0f && distance > 25.0f)){
        callTime = 1.0f;
        placeHorseNear(to);
        stuckTime = 0.0f;
        nearest = 1e6f;
        return;
    }
    horse.obstacles.push_back({to, to, 0.3f});
    if (horse.comeTo(to, 2.3f) || (stuckTime > 2.0f && distance <= 6.0f)) called = false;
}

// Best behind the camera, so nobody sees where it comes from, and where it can walk to him
void DynamicSystem::placeHorseNear(glm::vec2 to){
    const float behind = std::atan2(-camera.direction.z, -camera.direction.x);
    auto isDry = [&](glm::vec2 from){
        const float distance = glm::distance(from, to);
        for (float t = 0.0f; t < distance; t += 1.5f)
            if (Village::height(glm::mix(from, to, t / distance)) < waterHeight - 0.8f * Horse::DEEPEST) return false;
        return true;
    };
    for (float turn : {0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 1.6f, -1.6f, 2.3f, -2.3f, 3.1f})
        for (float away : {40.0f, 31.0f, 23.0f, 16.0f}){
            const glm::vec2 from = to + away * glm::vec2(std::cos(behind + turn), std::sin(behind + turn));
            glm::vec2 p;
            float heading;
            // not on the other side of the fence
            if (Homestead::isInside(from) != Homestead::isInside(to)) continue;
            if (!horse.canStand(from) || !findPasture(from, p, heading) || glm::distance(p, from) > 9.0f || !isDry(p) || Homestead::isInside(p) != Homestead::isInside(to)) continue;
            horse.place(p, glm::degrees(std::atan2(to.x - p.x, p.y - to.y)));
            return;
        }
}

void DynamicSystem::moveGaucho(float dt){
    if (!isOnFoot()) return;
    const glm::vec3 position = gaucho.getPos();
    gaucho.obstacles.clear();
    findObstacles(position, 6.0f, gaucho.obstacles, true);
    people.findObstacles({position.x, position.z}, 4.0f, gaucho.obstacles);
    riders.findObstacles({position.x, position.z}, 5.0f, gaucho.obstacles);
    race.findObstacles({position.x, position.z}, 5.0f, gaucho.obstacles, true);
    if (gaucho.getState() != Gaucho::GOING_TO_NECK && gaucho.getState() != Gaucho::PETTING) stroked = nullptr;
    // the one that he is with is added by himself
    if (stroked){
        const glm::vec3 p = horse.getPos(), nose = horse.getDirection() * 1.0f;
        gaucho.obstacles.push_back({{p.x + nose.x, p.z + nose.z}, {p.x - nose.x, p.z - nose.z}, 0.38f});
    }
    else herds.findObstacles({position.x, position.z}, 5.0f, gaucho.obstacles);
    if (window) gaucho.readKeys(window, camera);
    if (window) readMouse();
    aim(dt);
    gaucho.update(dt, stroked ? *stroked : horse);
    gaucho.covered = railway.inTunnel(gaucho.getPos() + Y_AXIS) > 0.0f;
    if (!gaucho.isOnFoot()){ // he sits in the saddle again
        horse.ridden = true;
        horse.resetCamera();
        return;
    }
    houses.clear();
    villages.findHouses({position.x, position.z}, houses);
    homestead.findWalls({position.x, position.z}, houses);
    gaucho.moveCamera(camera, window, dt, houses);
    railway.confine(gaucho.getPos() + Y_AXIS * 1.5f, camera.position);
    camera.setZoom(1.0f + 0.5f * glm::smoothstep(0.0f, 1.0f, gaucho.getAim()));
    shoot();

    GauchoPose::Step step;
    const glm::vec3 nose = gaucho.getDirection();
    while (gaucho.getPose().stepped(step))
        stepOn(step.position, glm::vec2(nose.x, nose.z) * gaucho.getSpeed(), step.strength, 0.0f, true, gaucho.getGroundNormal());
}

// ------------------------------------------------------------------------- the revolver

// At a gallop everything moves a lot between two pictures. So he aims after the horse and the camera have moved
void DynamicSystem::rideWithGun(float dt){
    aim(dt);
    gaucho.updateInSaddle(dt, horse);
    camera.setZoom(1.0f + 0.5f * glm::smoothstep(0.0f, 1.0f, gaucho.getAim()));
    shoot();
}

void DynamicSystem::switchGun(){
    if (!isRiding() || !gaucho.takeGun(!gaucho.isArmed())) return;
    if (gaucho.isArmed()) gunSounds.push_back({GunSound::TAKE, getPlayerPos() + Y_AXIS});
    wantsShot = 0.0f;
}

void DynamicSystem::aimGun(bool aiming, bool trigger){
    wantsAim = aiming;
    if (trigger && isRiding()){
        // the first click only takes it out
        if (gaucho.isArmed()) wantsShot = 0.6f;
        else switchGun();
    }
}

void DynamicSystem::readMouse(){
    // the click that brings the window to the front isn't a shot
    if (!glfwGetWindowAttrib(window, GLFW_FOCUSED)){ triggerDown = true; return aimGun(false, false); }
    const bool left = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
    aimGun(glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS, left && !triggerDown);
    triggerDown = left;
}

// where the dot in the middle of the picture is
void DynamicSystem::aim(float dt){
    wantsShot = std::max(wantsShot - dt, 0.0f);
    inTheWay = false;
    if (!gaucho.isArmed() || (!wantsAim && wantsShot <= 0.0f)) return;
    // nothing between the camera and him
    const glm::vec3 shoulder = isOnFoot() ? gaucho.getShoulder() : horse.getPos() + Y_AXIS * 2.19f;
    const glm::vec3 from = camera.position + camera.direction * std::max(glm::dot(shoulder - camera.position, camera.direction) + 0.45f, 0.0f);
    const Shot shot = trace(from, camera.direction);
    inTheWay = shot.what == Shot::LIVING;
    aimAt = from + camera.direction * std::max(shot.distance, 2.0f);
    // not through his own horse, and not behind his back
    if (!isOnFoot()){
        const float heading = horse.getBody().heading;
        const glm::vec3 hand = Gaucho::handAt(heading, shoulder, glm::normalize(aimAt - shoulder)), way = glm::normalize(aimAt - hand);
        inTheWay = inTheWay || horse.isInTheWay(hand, way) || !Gaucho::canReach(heading, way);
    }
    gaucho.aim(aimAt, !inTheWay);
}

DynamicSystem::Shot DynamicSystem::trace(glm::vec3 from, glm::vec3 way) const{
    Shot shot;
    auto hit = [&](Shot::What what, float distance){ if (distance < shot.distance){ shot.what = what; shot.distance = distance; } };

    // --- the ground and the water
    if (way.y < -1e-4f && from.y > waterHeight) hit(Shot::WATER, (waterHeight - from.y) / way.y);
    float before = 0.0f;
    for (float t = 0.0f; t < shot.distance;){
        const glm::vec3 p = from + way * t;
        const float above = p.y - Village::height({p.x, p.z});
        if (above < 0.0f){
            for (int i = 0; i < 8; ++i){
                const float middle = 0.5f * (before + t);
                const glm::vec3 q = from + way * middle;
                (q.y < Village::height({q.x, q.z}) ? t : before) = middle;
            }
            const glm::vec3 q = from + way * t;
            const float r = 0.5f, slope = glm::length(glm::vec2(Village::height({q.x + r, q.z}) - Village::height({q.x - r, q.z}), Village::height({q.x, q.z + r}) - Village::height({q.x, q.z - r})));
            hit(slope > 0.85f ? Shot::STONE : Shot::EARTH, t);
            break;
        }
        before = t;
        t += glm::clamp(above * 0.6f, 0.12f, 4.0f);
    }

    // --- bottles, cans and their fence
    const Targets::Hit target = targets.trace(from, way, shot.distance);
    if (target.what != Targets::Hit::NOTHING){
        hit(target.what == Targets::Hit::BOARD ? Shot::WOOD : Shot::THING, target.distance);
        shot.target = target;
    }

    // --- what stands around. It is only known from above, so it is as high as the usual ones
    const float level = std::max(glm::length(glm::vec2(way.x, way.z)), 1e-3f);
    const glm::vec2 start(from.x, from.z), ahead = glm::vec2(way.x, way.z) / level;
    std::vector<Boat::Obstacle> found;
    auto check = [&](Shot::What what, float height, float more){
        for (Boat::Obstacle& o : found){
            o.radius += more;
            const float t = Revolver::reach(start, ahead, o);
            if (t < 0.0f || t / level >= shot.distance) continue;
            const float y = from.y + way.y * t / level, ground = std::max(Village::height(0.5f * (o.a + o.b)), waterHeight);
            if (y < ground + height) hit(what, t / level);
        }
        found.clear();
    };
    const float around = 18.0f;
    for (float t = 12.0f; t - around < shot.distance * level && t < Revolver::REACH; t += 30.0f){
        const glm::vec2 q = start + ahead * t;
        const glm::vec3 p(q.x, from.y + way.y * t / level, q.y);
        villages.findHouses(q, found);
        check(Shot::WOOD, 6.0f, 0.0f);
        trees.findTrunks(q, around, found);
        check(Shot::WOOD, 7.0f, 0.0f);
        rocks.findBoulders(q, around, found);
        for (const Boat::Obstacle& o : std::vector<Boat::Obstacle>(found)){ found = {o}; check(Shot::STONE, 1.3f * o.radius, 0.0f); }
        railway.findObstacles(p, around, found);
        homestead.findObstacles(q, around, found);
        race.findObstacles(q, around, found, false);
        check(Shot::WOOD, 1.8f, 0.0f);
    }

    // --- everybody else, with some room around them
    findLiving(from, Revolver::REACH, found);
    race.findObstacles(start, Revolver::REACH, found, true);
    const glm::vec2 self(gaucho.getPos().x, gaucho.getPos().z);
    found.erase(std::remove_if(found.begin(), found.end(), [&](const Boat::Obstacle& o){ return isOnFoot() && o.a == self && o.b == self; }), found.end());
    check(Shot::LIVING, 3.2f, 0.25f);

    shot.at = from + way * shot.distance;
    return shot;
}

void DynamicSystem::shoot(){
    Revolver& revolver = gaucho.revolver;
    if (!gaucho.isArmed()) return;
    if (wantsShot > 0.0f && revolver.getRounds() <= 0 && revolver.load()) gunSounds.push_back({GunSound::LOAD, gaucho.getShoulder()});
    if (wantsShot <= 0.0f || inTheWay || !gaucho.isReady()) return;
    const glm::mat4 gun = gaucho.getGun();
    const glm::vec3 muzzle(gun * glm::vec4(Revolver::MUZZLE, 1.0f)), way = glm::normalize(aimAt - muzzle);
    const Shot shot = trace(muzzle, way);
    if (shot.what == Shot::LIVING || (!isOnFoot() && horse.isInTheWay(muzzle, way)) || !revolver.pull(true)) return;
    wantsShot = 0.0f;
    gunSounds.push_back({GunSound::SHOT, muzzle});
    for (int i = 0; i < 3; ++i) seaLife.smoke(muzzle + way * (0.08f + 0.10f * i), way * (2.6f - 0.5f * i), 0.5f);
    herds.scare({muzzle.x, muzzle.z}, 230.0f);
    birds.scare(muzzle);

    const glm::vec3 back = -way * 0.8f;
    if (shot.what == Shot::THING) targets.shoot(shot.target, shot.at, way);
    else if (shot.what == Shot::WATER){
        for (int i = 0; i < 3; ++i) seaLife.step({shot.at.x, waterHeight + 0.02f, shot.at.z}, {way.x, way.z}, 1.0f, true);
        gunSounds.push_back({GunSound::WATER, shot.at});
    }
    else if (shot.what == Shot::EARTH){
        for (int i = 0; i < 3; ++i) seaLife.dust(shot.at + Y_AXIS * 0.05f, {back.x, back.z}, 0.5f);
        gunSounds.push_back({GunSound::EARTH, shot.at});
    }
    else if (shot.what != Shot::NOTHING){
        for (int i = 0; i < 4; ++i) seaLife.smoke(shot.at - way * 0.05f, back, 0.8f);
        gunSounds.push_back({shot.what == Shot::STONE ? GunSound::STONE : GunSound::WOOD, shot.at});
    }
    if (isOnFoot()) gaucho.kickCamera();
    else horse.kickCamera();
}

// for a moment there is fire in front of it
void DynamicSystem::burnPowder(){
    if (!isRiding() || !gaucho.isArmed() || gaucho.revolver.sinceShot() > 0.045f) return;
    const glm::mat4 gun = gaucho.getGun();
    seaLife.flame(glm::vec3(gun * glm::vec4(Revolver::MUZZLE, 1.0f)), -glm::normalize(glm::vec3(gun[2])), 0.075f);
}

bool DynamicSystem::hear(GunSound& sound){
    if (gunSounds.empty()) return false;
    sound = gunSounds.back();
    gunSounds.pop_back();
    return true;
}

void DynamicSystem::findLiving(glm::vec3 p, float around, std::vector<Boat::Obstacle>& obstacles) const{
    const glm::vec2 here(p.x, p.z);
    people.findObstacles(here, around, obstacles);
    riders.findObstacles(here, around, obstacles);
    herds.findObstacles(here, around, obstacles);
    if (horse.isPlaced() && (!isRiding() || isOnFoot()) && glm::distance(horse.getPos(), p) < around + 2.0f){
        const glm::vec3 q = horse.getPos(), nose = horse.getDirection();
        obstacles.push_back({{q.x + nose.x, q.z + nose.z}, {q.x - nose.x, q.z - nose.z}, 0.40f});
    }
    if (isOnFoot() && glm::distance(gaucho.getPos(), p) < around + 1.0f){
        const glm::vec2 q(gaucho.getPos().x, gaucho.getPos().z);
        obstacles.push_back({q, q, 0.35f});
    }
}

void DynamicSystem::moveBuggy(float dt){
    const float slippery = (1.0f - 0.42f * glm::smoothstep(0.4f, 0.8f, Weather::snowCover(getPlayerPos().y - waterHeight, winter))) * (1.0f - 0.14f * storm);
    if (isDriving()){
        const glm::vec3 p = buggy.getPos();
        const glm::vec2 here(p.x, p.z);
        const float around = 5.0f + 0.35f * std::fabs(buggy.getSpeed());
        buggy.obstacles.clear();
        findObstacles(p - Y_AXIS * 0.5f, around, buggy.obstacles);
        findLiving(p, around, buggy.obstacles);
        buggy.grip = slippery * (railway.isOnTrack(p) ? 1.0f : race.gripAt(here));
        if (window) buggy.readKeys(window);
    }
    // the others only race against somebody who is there
    if (!waiting) race.update(dt, camera.position, isDriving() ? &buggy : nullptr, slippery);
    if (buggy.isPlaced() && glm::distance(buggy.getPos(), camera.position) < 300.0f) buggy.update(dt);
    if (isDriving()){
        buggy.covered = railway.inTunnel(buggy.getPos()) > 0.0f;
        buggy.moveCamera(camera, window, dt);
        railway.confine(buggy.getPos() + Y_AXIS * 1.0f, camera.position);
    }

    // --- what the wheels throw up, a few times per second
    if ((dirtTime += dt) < 1.0f / 30.0f) return;
    const float passed = std::min(dirtTime, 0.1f);
    dirtTime = 0.0f;
    if (buggy.isPlaced() && isDriving()) throwDirt(buggy, passed);
    for (const Race::Driver& d : race.getDrivers()) if (d.car.isPlaced() && glm::distance(d.car.getPos(), camera.position) < 90.0f) throwDirt(d.car, passed);
}

void DynamicSystem::throwDirt(const Buggy& car, float dt){
    const glm::vec3 v = car.getVelocity(), nose = car.getDirection(), right = glm::cross(nose, Y_AXIS);
    const float speed = glm::length(glm::vec2(v.x, v.z));
    if (car.getWading() > 0.12f){
        if (speed < 2.0f) return;
        for (float s : {-1.0f, 1.0f}){
            const glm::vec3 p = car.getPos() + nose * 1.1f + right * (0.8f * s);
            seaLife.spray({{p.x, waterHeight + 0.05f, p.z}, v, right * s, glm::clamp(speed / 14.0f, 0.15f, 1.0f) * glm::smoothstep(0.1f, 0.5f, car.getWading()), dt});
        }
        return;
    }
    if (storm > 0.35f) return;
    for (int i = 0; i < 4; ++i){
        const Buggy::Wheel& w = car.getWheel(i);
        if (!w.touches) continue;
        const float digs = glm::clamp(0.045f * speed * (i < 2 ? 0.4f : 1.0f) + 0.16f * w.slide, 0.0f, 1.3f);
        const glm::vec2 p(w.contact.x, w.contact.z);
        const bool loose = race.isOnTrack(p) || Weather::snowCover(w.contact.y - waterHeight, winter) > 0.5f || w.contact.y < waterHeight + 2.2f;
        const float strength = digs * (loose ? 1.0f : 0.2f) * (i < 2 ? 0.6f : 1.0f);
        if (strength > 0.10f && speed + w.slide > 1.5f && (float)std::rand() / RAND_MAX < 22.0f * dt) seaLife.dust(w.contact, glm::vec2(v.x, v.z), strength);
    }
}

bool DynamicSystem::hear(HoofSound& sound){
    if (hoofSounds.empty()) return false;
    sound = hoofSounds.back();
    hoofSounds.pop_back();
    return true;
}

// where he can ride to other places, and not only around on a small island or between cliffs
bool DynamicSystem::findMeadow(glm::vec2 from, glm::vec2& place, float& heading) const{
    return findPasture(from, place, heading, true) || findPasture(from, place, heading);
}

// The nearest meadow or beach where nothing is in the way
bool DynamicSystem::findPasture(glm::vec2 from, glm::vec2& place, float& heading, bool roomy) const{
    std::vector<Boat::Obstacle> around;
    Horse::Cells closed;
    for (float r = 3.0f; r < (roomy ? 700.0f : 420.0f); r += 2.0f + r * 0.03f){
        const int count = std::max((int)(r * 1.2f), 8);
        for (int i = 0; i < count; ++i){
            const float a = glm::two_pi<float>() * i / count;
            const glm::vec2 p = from + r * glm::vec2(std::cos(a), std::sin(a));
            if (!horse.canStand(p)) continue;
            const Village* village = villages.find(glm::ivec2(glm::floor(p / Village::CELL)));
            if (village && village->toHouse(p) < 4.0f) continue;
            if (railway.trackIn(p) != glm::vec4(0.0f) || race.isNear(p, 2.5f)) continue;
            around.clear();
            trees.findTrunks(p, 3.0f, around);
            rocks.findBoulders(p, 3.0f, around);
            railway.findObstacles(p, 6.0f, around);
            homestead.findObstacles(p, 2.0f, around);
            race.findObstacles(p, 3.0f, around, true);
            if (!around.empty()) continue;
            if (roomy && (Homestead::isInside(p) != Homestead::isInside(from) || !horse.canRoam(p, closed))) continue;
            // it looks away from the water, over the land
            const float d = 14.0f;
            const glm::vec2 up(Village::height(p + glm::vec2(d, 0.0f), 5) - Village::height(p - glm::vec2(d, 0.0f), 5),
                               Village::height(p + glm::vec2(0.0f, d), 5) - Village::height(p - glm::vec2(0.0f, d), 5));
            place = p;
            heading = glm::degrees(std::atan2(up.x, -up.y)) + 40.0f;
            return true;
        }
    }
    return false;
}

void DynamicSystem::moveAirplane(float dt){
    Floats::Water& sea = airplane.floats.water;
    const glm::vec2 p(airplane.getPos().x, airplane.getPos().z);
    sea.time = waveTime;
    sea.waves = getWaves();
    sea.obstacles.clear();
    if (airplane.getPos().y < waterHeight + 6.0f){
        villages.findObstacles(p, sea.obstacles);
        traffic.addObstacles(p, sea.obstacles);
        railway.findObstacles(p, 30.0f, sea.obstacles);
        homestead.findObstacles(p, 12.0f, sea.obstacles);
        if (boat.isPlaced()){
            const glm::vec2 b(boat.getPos().x, boat.getPos().z), bow(boat.getDirection().x, boat.getDirection().z);
            sea.obstacles.push_back({b + bow * 2.6f, b - bow * 2.4f, 1.3f});
        }
    }
    airplane.crewed = isFlying();
    airplane.update(dt);
}

void DynamicSystem::updateWake(float dt){
    if (isSailing()){
        const glm::vec3 bow = boat.getDirection();
        water.wake.update(dt, {boat.getPos().x, boat.getPos().z}, {bow.x, bow.z}, boat.getSpeed(), boat.getEngine(), {});
    }
    else if (isFlying() && airplane.floats.sinceTouch() < 12.0f){
        const glm::vec3 nose = airplane.getDirection(), v = airplane.getLinearVel();
        const float speed = glm::length(glm::vec2(v.x, v.z));
        // the faster it is, the higher it lies in the water
        water.wake.update(dt, {airplane.getPos().x, airplane.getPos().z}, glm::normalize(glm::vec2(nose.x, nose.z) + 1e-5f), speed, 0.0f,
                          {2.50f, 0.42f, airplane.floats.getSkim() * glm::mix(0.35f, 0.13f, glm::smoothstep(3.0f, 11.0f, speed)), 1.0f, 0.3f});
    }
    else water.wake.stop();
}

void DynamicSystem::updateCameraVelocity(float dt){
    if (dt > 0.0f){
        glm::vec3 v = (camera.position - lastCamera) / dt;
        if (glm::length(v) > 90.0f) v = cameraVelocity; // it jumped to the other vehicle
        cameraVelocity += (v - cameraVelocity) * (1.0f - std::exp(-8.0f * dt));
    }
    lastCamera = camera.position;
}

void DynamicSystem::updateSeaLife(float dt){
    ships.clear();
    for (const Traffic::Ship& s : traffic.getShips()) ships.push_back(s.position);
    if (!waiting) seaLife.update(dt, getPlayerPos(), isSailing() ? boat.getVelocity() : glm::vec2(getPlayerDirection().x, getPlayerDirection().z), isSailing(), ships);

    // the water that the floats of the airplane throw up
    Floats::Splash s;
    while (airplane.floats.splashed(s)){
        if (!s.landing) seaLife.spray({s.position, s.velocity, s.out, s.strength, s.seconds});
        else seaLife.addSound({SeaLife::Sound::SPLASH, s.position, std::min(0.25f + 0.9f * s.strength, 1.0f)});
    }

    // on land it throws up the earth
    if (isFlying() && airplane.floats.sinceLand() < 0.1f){
        const glm::vec3 v = airplane.getLinearVel(), p = airplane.getPos() - Y_AXIS * (Floats::KEEL - 0.15f) - airplane.getDirection() * 1.5f;
        const float speed = glm::length(v);
        if (speed > 4.0f && std::rand() < RAND_MAX * std::min(dt * 24.0f, 1.0f)) seaLife.dust(p, 0.25f * glm::vec2(v.x, v.z), std::min(speed / 22.0f, 1.0f));
    }
    burnPowder();
    if (isDriving()) burnExhaust(buggy, dt);
    if (race.enabled) for (const Race::Driver& d : race.getDrivers()) if (d.car.isPlaced() && glm::distance(d.car.getPos(), camera.position) < 90.0f) burnExhaust(d.car, dt);
}

// Always a little smoke, more when the engine has to work, and flames when it bangs
void DynamicSystem::burnExhaust(const Buggy& car, float dt){
    if (dt <= 0.0f || car.getWading() > 0.6f) return;
    const float gas = std::max(car.getGas(), 0.0f), slow = 1.0f - glm::smoothstep(3.0f, 16.0f, std::fabs(car.getSpeed()));
    const glm::vec3 p = car.getExhaust(), way = car.getExhaustWay();
    if ((float)std::rand() / RAND_MAX < (7.0f + 22.0f * gas + 40.0f * car.getFire()) * dt)
        seaLife.smoke(p, car.getVelocity() * 0.75f + way * (1.0f + 2.2f * gas), 0.30f + 0.45f * gas * (0.4f + 0.6f * slow) + 0.4f * car.getFire());
    if (car.getFire() > 0.08f) seaLife.flame(p, way, car.getFire());
}

bool DynamicSystem::isAtRock(glm::vec3 p) const{
    std::vector<Boat::Obstacle> found;
    rocks.findBoulders({p.x, p.z}, 3.0f, found);
    return !found.empty();
}

float DynamicSystem::getWaves() const{
    return std::max(waveStrength, std::min(waveStrength * (1.0f + 0.9f * storm), 3.0f));
}

bool DynamicSystem::setVehicle(Vehicle next){
    if (next == vehicle) return true;
    const glm::vec2 here(getPlayerPos().x, getPlayerPos().z);
    auto away = [&here](glm::vec3 p){ return glm::distance(here, glm::vec2(p.x, p.z)); };
    glm::vec2 p;
    float heading;
    if (next == BOAT){
        if (!boat.isPlaced() || away(boat.getPos()) > 450.0f){
            if (!villages.findDock(here, p, heading)) return false;
            boat.place(p, heading);
        }
        boat.resetCamera();
        boat.moveCamera(camera, nullptr, 0.0f);
    }
    else if (next == HORSE){
        if (!horse.isPlaced() || away(horse.getPos()) > 120.0f){
            trees.open = true; // the forests are too thick for a horse
            if (!findMeadow(here, p, heading)){ trees.open = false; return false; }
            horse.place(p, heading);
        }
        horse.resetCamera();
        horse.moveCamera(camera, nullptr, 0.0f);
    }
    else if (next == BUGGY){
        if (!buggy.isPlaced() || away(buggy.getPos()) > 120.0f){
            trees.open = true;
            if (race.findStart(here, TO_RACE, p, heading)) heading = glm::degrees(heading);
            else if (!findMeadow(here, p, heading)){ trees.open = isRiding(); return false; }
            buggy.place(p, heading);
        }
        // the horse doesn't wait in the middle of the track
        const glm::vec2 left(horse.getPos().x, horse.getPos().z);
        if (horse.isPlaced() && race.isNear(left, 1.5f) && findPasture(left, p, heading)) horse.place(p, heading);
        buggy.resetCamera();
        buggy.moveCamera(camera, nullptr, 0.0f);
    }
    else airplane.placeCamera();
    gaucho.ride();
    wantsOff = called = false;
    stroked = nullptr;
    wantsShot = 0.0f;
    camera.setZoom(1.0f);
    water.wake.stop();
    vehicle = next;
    trees.open = isRiding() || isDriving();
    return true;
}

// ------------------------------------------------------------------------- drawing

void DynamicSystem::setLighting(const Lighting& lighting){
    for (Shader* s : {&shader, &farTerrainShader, &tunnelTerrainShader, &airplaneShader, &waterShader, &birdShader, &villageShader, &villageShadowShader, &treeShader, &treeShadowShader, &rockShader, &grassShader, &boatShader, &horseShader, &animalShader, &sprayShader, &railwayShader, &smokeShader, &homesteadShader, &raceShader, &targetsShader}){
        s->use();
        lighting.apply(*s);
    }
    rain.setLighting(lighting);
    sunDirection = lighting.direction;
    waveTime = lighting.time;
    storm = lighting.storm;
    winter = trees.winter = lighting.winter;
    sunHeight = lighting.sunPosition.y;

    // the 12th channel of the light map is something else
    float weights[SunPath::HORIZONS];
    lighting.horizonWeights(weights);
    for (Shader* s : {&shader, &farTerrainShader, &tunnelTerrainShader, &villageShader, &treeShader, &rockShader, &grassShader}){
        s->use();
        for (int i = 0; i < 3; ++i)
            s->setVec4("horizonWeights[" + std::to_string(i) + "]",
                       glm::vec4(weights[4*i], weights[4*i + 1], weights[4*i + 2], i < 2 ? weights[4*i + 3] : 0.0f));
    }
}

// are the mountains in the way of the light?
float DynamicSystem::isSunlit(glm::vec3 p) const{
    const glm::vec2 toLight = glm::normalize(glm::vec2(sunDirection.x, sunDirection.z) + 1e-5f);
    float slope = 0.0f;
    for (float t = 6.0f; t < 500.0f; t *= 1.25f)
        slope = std::max(slope, (Village::height(glm::vec2(p.x, p.z) + toLight * t, 4) - p.y - 1.0f) / t);
    const float above = std::asin(glm::clamp(sunDirection.y, -1.0f, 1.0f)) - std::atan(slope);
    return glm::smoothstep(-0.05f, 0.05f, above);
}

void DynamicSystem::setView(Shader& s, bool reflected){
    s.use();
    s.setMatrix("view", camera.getView());
    s.setMatrix("proj", camera.getProj());
    s.setVec3("camPos", camera.position);
    s.setBool("haze", reflected); // the main picture gets it in composite.glsl
    if (reflected) s.setVec4("planeNorm", glm::vec4(0.0f, 1.0f, 0.0f, -waterHeight));
}

void DynamicSystem::setViewAndShadows(Shader& s, bool reflected){
    setView(s, reflected);
    villages.bind(s, reflected);
    trees.bind(s, reflected);
}

void DynamicSystem::drawShadow(){
    if (isRiding()){
        // The horse is in it too when it stands close to the gaucho
        const glm::vec3 player = getPlayerPos();
        const float apart = glm::distance(player, horse.getPos());
        const bool both = !isOnFoot() || apart < 15.0f;
        const glm::vec3 center = both ? glm::mix(horse.getPos(), player, apart > 0.0f ? glm::clamp(0.5f + 0.4f / apart, 0.5f, 1.0f) * glm::smoothstep(0.0f, 1.0f, apart) : 0.0f) : player;
        // the lamps of a tunnel are above it
        const float under = glm::smoothstep(0.0f, 9.0f, railway.inTunnel(player + Y_AXIS));
        const glm::vec3 light = glm::normalize(glm::mix(sunDirection, glm::vec3(0.10f, 1.0f, 0.15f), under));
        shadow.draw(center + Y_AXIS * (both ? 1.25f : 0.9f), both ? 2.3f + 0.55f * apart : 1.5f, light, [this, both](const glm::mat4& view, const glm::mat4& proj){
            setViewAndShadows(horseShader, true);
            horseShader.setMatrix("view", view);
            horseShader.setMatrix("proj", proj);
            if (both) horse.draw(horseShader);
            gaucho.draw(horseShader);
            if (!gaucho.isArmed()) return;
            setViewAndShadows(targetsShader, true);
            targetsShader.setMatrix("view", view);
            targetsShader.setMatrix("proj", proj);
            gaucho.drawGun(targetsShader);
        });
        return;
    }
    if (isDriving()){
        const glm::vec3 light = glm::normalize(glm::mix(sunDirection, glm::vec3(0.10f, 1.0f, 0.15f), glm::smoothstep(0.0f, 9.0f, railway.inTunnel(getPlayerPos()))));
        shadow.draw(buggy.getPos() + Y_AXIS * 0.3f, 2.7f, light, [this](const glm::mat4& view, const glm::mat4& proj){
            for (Shader* s : {&raceShader, &horseShader}){
                setViewAndShadows(*s, true);
                s->setMatrix("view", view);
                s->setMatrix("proj", proj);
                if (s == &raceShader) race.drawCar(*s, buggy, Race::playerPaint());
                else race.drawDriver(*s, gaucho, buggy, glm::vec4(0.0f));
            }
        });
        return;
    }
    const bool sailing = isSailing();
    const glm::vec3 center = sailing ? boat.getPos() + Y_AXIS * 1.2f : airplane.getPos();
    shadow.draw(center, sailing ? 5.0f : REngine::PLANE_SHADOW_SIZE, sunDirection, [this, sailing](const glm::mat4& view, const glm::mat4& proj){
        Shader& s = sailing ? boatShader : shadowShader;
        if (sailing) setViewAndShadows(s, true);
        s.use();
        s.setMatrix("view", view);
        s.setMatrix("proj", proj);
        if (sailing) boat.draw(s);
        else airplane.drawModel(s);
    });
}

// A second one for the others around him. Nobody sees it from far away
void DynamicSystem::drawCrowdShadow(){
    const float radius = 24.0f;
    const glm::vec3 center = isFlying() || isSailing() ? camera.position + camera.direction * 12.0f : glm::mix(getPlayerPos(), camera.position + camera.direction * 14.0f, 0.6f);
    crowded = people.isAnybody(center, radius) || riders.isAnybody(center, radius) || herds.isAnybody(center, radius) || race.isAnybody(center, radius);
    if (!crowded) return;
    crowdShadow.draw(center, radius, sunDirection, [&](const glm::mat4& view, const glm::mat4& proj){
        setViewAndShadows(horseShader, true);
        horseShader.setMatrix("view", view);
        horseShader.setMatrix("proj", proj);
        people.drawShadows(horseShader, center, radius);
        riders.drawShadows(horseShader, horse, center, radius);
        herds.drawShadows(horseShader, horse, center, radius);
        if (!race.isAnybody(center, radius)) return;
        race.drawPeople(horseShader, gaucho, center, radius, nullptr);
        setViewAndShadows(raceShader, true);
        raceShader.setMatrix("view", view);
        raceShader.setMatrix("proj", proj);
        race.drawCars(raceShader, proj * view, center, radius);
    });
}

void DynamicSystem::drawTerrain(bool reflected){
    for (Shader* s : {&shader, &farTerrainShader, &tunnelTerrainShader}){
        setViewAndShadows(*s, reflected);
        ground.bind(*s);
        race.bind(*s, reflected);
    }
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, noiseTexture);
    terrain.draw(reflected ? farTerrainShader : shader, farTerrainShader, reflected ? 1 : 0, [this, reflected](glm::vec2 center) -> Shader*{
        if (reflected) return nullptr;
        const auto cuts = railway.cut(center - 0.5f * SCALE, center + 0.5f * SCALE);
        if (cuts.empty()) return nullptr;
        tunnelTerrainShader.use();
        tunnelTerrainShader.setInt("cutCount", (int)cuts.size());
        for (size_t i = 0; i < cuts.size(); ++i){
            tunnelTerrainShader.setVec4("cuts[" + std::to_string(2 * i) + "]", glm::vec4(cuts[i].a, 0.0f));
            tunnelTerrainShader.setVec4("cuts[" + std::to_string(2 * i + 1) + "]", glm::vec4(cuts[i].b, 0.0f));
        }
        return &tunnelTerrainShader;
    });
}

void DynamicSystem::drawVillages(bool reflected){
    setViewAndShadows(villageShader, reflected);
    villages.draw(villageShader, camera.getProj() * camera.getView(), reflected);
}

void DynamicSystem::drawTrees(bool reflected){
    setViewAndShadows(treeShader, reflected);
    treeShader.setInt("noiseMap", 3);
    trees.draw(treeShader, camera.getProj() * camera.getView(), reflected);
}

void DynamicSystem::drawRocks(bool reflected){
    setViewAndShadows(rockShader, reflected);
    ground.bind(rockShader);
    rocks.draw(camera.getProj() * camera.getView(), reflected);
}

void DynamicSystem::drawGrass(){
    setViewAndShadows(grassShader, false);
    race.bind(grassShader, false);
    grass.draw(grassShader, terrain, camera, camera.getProj() * camera.getView(), [this](glm::vec2 p){ return railway.trackIn(p); });
}

void DynamicSystem::drawBoat(bool reflected){
    if (!boat.isPlaced() || glm::distance(boat.getPos(), camera.position) > (reflected ? 250.0f : 700.0f)) return;
    setViewAndShadows(boatShader, reflected);
    boatShader.setFloat("sunlit", isSunlit(boat.getPos()));
    boat.draw(boatShader);
}

void DynamicSystem::drawHorse(bool reflected){
    const bool seen = horse.isPlaced() && glm::distance(horse.getPos(), camera.position) < (reflected ? 90.0f : 400.0f);
    if (!seen && !isOnFoot()) return;
    setViewAndShadows(horseShader, reflected);
    auto light = [this](glm::vec3 p){
        horseShader.setFloat("sunlit", isSunlit(p + Y_AXIS * 1.5f));
        railway.light(horseShader, p + Y_AXIS);
    };
    if (seen){
        light(horse.getPos());
        horse.draw(horseShader);
    }
    if (isRiding() && gaucho.isDrawn()){
        light(getPlayerPos());
        gaucho.draw(horseShader);
    }
}

void DynamicSystem::drawPeople(bool reflected){
    setViewAndShadows(horseShader, reflected);
    people.draw(horseShader, camera.getProj() * camera.getView(), camera.position, reflected, [this](const People::Person& p){
        horseShader.setFloat("sunlit", p.sunlit);
        railway.light(horseShader, p.body.position + Y_AXIS);
    });
    riders.draw(horseShader, horse, camera.position, reflected, [this](const Riders::Rider& r){
        horseShader.setFloat("sunlit", r.sunlit);
        railway.light(horseShader, r.horse->getPos() + Y_AXIS);
    });
    herds.draw(horseShader, horse, camera.getProj() * camera.getView(), camera.position, reflected, [this](const Herds::Wild& w){
        horseShader.setFloat("sunlit", w.sunlit);
        railway.light(horseShader, w.horse->getPos() + Y_AXIS);
    });
}

void DynamicSystem::drawRace(bool reflected){
    const bool seen = buggy.isPlaced() && glm::distance(buggy.getPos(), camera.position) < (reflected ? 60.0f : Race::CAR_DISTANCE);
    if (reflected && !seen) return;
    const float lit = seen ? isSunlit(buggy.getPos() + Y_AXIS) : 1.0f;
    setViewAndShadows(raceShader, reflected);
    raceShader.setFloat("underground", 0.0f);
    race.draw(raceShader, camera.getProj() * camera.getView(), camera.position, reflected, [this](glm::vec3 p){ return isSunlit(p); });
    if (seen){
        raceShader.setFloat("sunlit", lit);
        railway.light(raceShader, buggy.getPos());
        race.drawCar(raceShader, buggy, Race::playerPaint());
    }
    setViewAndShadows(horseShader, reflected);
    if (!reflected) race.drawPeople(horseShader, gaucho, camera.position, 150.0f, [this](const Race::Driver& d){
        horseShader.setFloat("sunlit", d.sunlit);
        horseShader.setFloat("underground", 0.0f);
    });
    if (seen && isDriving()){
        horseShader.setFloat("sunlit", lit);
        railway.light(horseShader, buggy.getPos());
        race.drawDriver(horseShader, gaucho, buggy, glm::vec4(0.0f));
    }
}

void DynamicSystem::drawTraffic(bool reflected){
    if (traffic.getShips().empty()) return;
    setViewAndShadows(boatShader, reflected);
    traffic.draw(boatShader, boat, camera.position, reflected ? 300.0f : 800.0f, [this](glm::vec3 p){ return isSunlit(p); });
}

void DynamicSystem::drawRailway(bool reflected){
    setViewAndShadows(railwayShader, reflected);
    ground.bind(railwayShader);
    railway.draw(railwayShader, camera.getProj() * camera.getView(), reflected, [this](glm::vec3 p){ return isSunlit(p); });
}

void DynamicSystem::drawHomestead(bool reflected){
    setViewAndShadows(homesteadShader, reflected);
    ground.bind(homesteadShader);
    homestead.draw(homesteadShader, camera.getProj() * camera.getView(), camera.position, reflected, [this](glm::vec3 p){ return isSunlit(p); });
}

void DynamicSystem::drawAnimals(bool reflected){
    if (seaLife.getAnimals().empty()) return;
    setViewAndShadows(animalShader, reflected);
    seaLife.draw(animalShader, [this](glm::vec3 p){ return isSunlit(p); });
}

// The glass is transparent, so everything on land has to be there already
void DynamicSystem::drawTargets(bool reflected){
    const bool gun = isRiding() && gaucho.isArmed();
    if (!gun && targets.getStands().empty() && targets.getShards().empty()) return;
    setViewAndShadows(targetsShader, reflected);
    ground.bind(targetsShader);
    if (gun){
        targetsShader.setFloat("sunlit", isSunlit(getPlayerPos() + Y_AXIS * 1.5f));
        railway.light(targetsShader, getPlayerPos() + Y_AXIS);
        gaucho.drawGun(targetsShader);
    }
    targetsShader.setFloat("underground", 0.0f);
    targets.draw(targetsShader, camera.getProj() * camera.getView(), camera.position, reflected);
}

void DynamicSystem::drawCrates(bool reflected){
    if (crates.empty()) return;
    setView(airplaneShader, reflected);
    for (const glm::mat4& m : crates) airplane.drawCrate(airplaneShader, m);
}

void DynamicSystem::drawAirplane(bool reflected){
    setView(airplaneShader, reflected);
    airplane.draw(airplaneShader);
}

void DynamicSystem::drawBirds(bool reflected){
    setView(birdShader, reflected);
    birds.draw();
}

void DynamicSystem::drawSpray(){
    setView(sprayShader, false);
    sprayShader.setVec3("cameraVelocity", cameraVelocity);
    sprayShader.setFloat("waterHeight", waterHeight);
    sprayShader.setFloat("dustSunlit", isSunlit(getPlayerPos() + Y_AXIS));
    seaLife.drawSpray();
}

void DynamicSystem::drawWater(const FrameBuffer& scene){
    waterShader.use();
    Waves::apply(waterShader, getWaves());
    traffic.apply(waterShader);
    seaLife.apply(waterShader);
    water.draw(camera, scene, waveTime);
}

void DynamicSystem::draw(FrameBuffer& fbo){
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    horse.loadModel(); // at the start, while the picture is still dark. The wild ones and the riders need it too

    // --- shadows
    drawShadow();
    drawCrowdShadow();
    villages.update(camera.position);
    villageShadowShader.use();
    villages.drawShadows(villageShadowShader, sunDirection);
    trees.update(camera.position, villages);
    bool changed = rocks.update(camera.position, villages);
    changed |= railway.changed(camera.position);
    changed |= race.changed();
    changed |= targets.changed();
    treeShadowShader.use();
    trees.drawShadows(treeShadowShader, camera.direction, sunDirection, changed, [this](const glm::mat4& viewProj){
        rockShadowShader.use();
        rockShadowShader.setMatrix("view", glm::mat4(1.0f));
        rockShadowShader.setMatrix("proj", viewProj);
        rocks.drawShadows(viewProj);
        railwayShadowShader.use();
        railwayShadowShader.setMatrix("view", glm::mat4(1.0f));
        railwayShadowShader.setMatrix("proj", viewProj);
        railway.drawShadows(railwayShadowShader, viewProj);
        homesteadShadowShader.use();
        homesteadShadowShader.setMatrix("view", glm::mat4(1.0f));
        homesteadShadowShader.setMatrix("proj", viewProj);
        homestead.drawShadows(homesteadShadowShader, viewProj);
        raceShadowShader.use();
        raceShadowShader.setMatrix("view", glm::mat4(1.0f));
        raceShadowShader.setMatrix("proj", viewProj);
        race.drawShadows(raceShadowShader, viewProj);
        targetsShadowShader.use();
        targetsShadowShader.setMatrix("view", glm::mat4(1.0f));
        targetsShadowShader.setMatrix("proj", viewProj);
        targets.drawShadows(targetsShadowShader, viewProj);
    });

    auto drawWorld = [this](bool reflected){
        drawTerrain(reflected);
        drawVillages(reflected);
        drawTrees(reflected);
        drawRocks(reflected);
        drawHomestead(reflected);
        if (!reflected) drawGrass();
        drawBoat(reflected);
        drawHorse(reflected);
        drawPeople(reflected);
        drawRace(reflected);
        drawCrates(reflected);
        drawTraffic(reflected);
        drawRailway(reflected);
        drawAnimals(reflected);
        drawTargets(reflected);
    };

    water.drawReflection(camera, fbo, [&]{
        drawWorld(true);
        if (isAirplaneVisible()) drawAirplane(true);
        drawBirds(true);
    });

    // --- the scene
    fbo.Bind();
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CLIP_DISTANCE0);
    if (lineMode) glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);

    drawWorld(false);
    // on the water you also see the floats below the surface
    if (airplane.isFloating()) drawAirplane(false);

    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

    if (drawNormals){
        setView(normalShader, false);
        terrain.draw(normalShader);
    }

    drawWater(fbo);
    if (isFlying() && !airplane.isFloating()) drawAirplane(false);
    drawBirds(false);
    drawSpray();

    fbo.unBind();
}

void DynamicSystem::drawRain(GLuint depthTexture, float fade){
    smokeShader.use();
    railway.drawSmoke(smokeShader, camera, depthTexture, fade);
    homestead.drawSmoke(smokeShader, camera, depthTexture, fade);
    if (camera.position.y >= waterHeight && railway.inTunnel(camera.position) < 2.0f) rain.draw(camera, cameraVelocity, depthTexture, fade);
}

void DynamicSystem::addSettings(Menu& menu)
{
    Menu::Page& page = menu.page("World");
    page.toggle("Villages", &villages.enabled);
    page.toggle("People", &people.enabled);
    page.toggle("Other riders", &riders.enabled);
    page.toggle("Wild horses", &herds.enabled);
    page.toggle("Races", &race.enabled);
    page.toggle("Bottles and cans", &targets.enabled);
    page.toggle("Trains", &railway.enabled);
    page.toggle("Other boats", &traffic.enabled);
    page.toggle("Whales and dolphins", &seaLife.enabled);
    page.toggle("Birds", &birds.enabled);
    page.toggle("Wreck and home", &homestead.enabled);
    page.toggle("Trees", &trees.enabled);
    page.toggle("Rocks", &rocks.enabled);
    page.toggle("Grass and flowers", &grass.enabled);
    page.toggle("Water", &water.visible);
    page.slider("Waves", &waveStrength, 0.0f, 3.0f, 1);
    Menu::Page& picture = menu.page("Picture");
    picture.toggle("Show normals", &drawNormals);
    picture.toggle("Only lines", &lineMode);
}
