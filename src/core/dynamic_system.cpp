#include "dynamic_system.h"
#include "imgui.h"
#include "waves.h"
#include "weather.h"

DynamicSystem::DynamicSystem(Camera& camera, Shader& shader, Shader& normalShader, Shader& airplaneShader,
    Shader& waterShader, Airplane& airplane, float maxHeight, float waterHeight)
        :waterHeight(waterHeight), terrain(camera), villages(waterHeight), trees(waterHeight), rocks(waterHeight), grass(waterHeight), birds(waterHeight), boat(waterHeight),
        horse("models/horse", waterHeight, [this](glm::vec2 p){ return railway.heightAt(p, Village::height(p), horse.getPos().y); }),
        // the pillars of the bridges are like shallow water for the ships
        traffic(waterHeight, [this, waterHeight](glm::vec2 p){ return railway.isPier(p, 3.0f) ? 0.0f : waterHeight - Village::height(p, 6); }),
        railway(waterHeight),
        seaLife(waterHeight, [waterHeight](glm::vec2 p){ return waterHeight - Village::height(p, 5); }),
        camera(camera), airplane(airplane), shader(shader), normalShader(normalShader), airplaneShader(airplaneShader), waterShader(waterShader),
        noiseTexture(funcs::genNoiseTexture()), water(waterShader, waterHeight, noiseTexture)
        {
            airplane.floats.water.height = waterHeight;
            airplane.floats.water.depth = [waterHeight](glm::vec2 p){ return waterHeight - Village::height(p); };

            ground.create();

            for (Shader* s : {&shader, &farTerrainShader, &tunnelTerrainShader, &grassShader, &rockShader, &horseShader, &railwayShader}){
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
    updateWake(dt);
    birds.update(dt, getPlayerPos(), storm > 0.4f ? -1.0f : sunHeight); // they don't like rain
    updateCameraVelocity(dt);
    rain.update(dt, waveTime, !isFlying() ? 0.65f * glm::vec3(cameraVelocity.x, 0.0f, cameraVelocity.z) : glm::vec3(0.0f));

    const glm::vec2 player(getPlayerPos().x, getPlayerPos().z);
    villages.findPiers(player, 900.0f, piers);
    if (!waiting && !villages.busy()) traffic.update(dt, waveTime, getWaves(), player, boat.isPlaced() ? &boat : nullptr, piers);
    const glm::vec3 feet = horse.getPos();
    if (!waiting) railway.update(dt, camera.position, isRiding() ? &feet : nullptr);
    updateSeaLife(dt);
    water.update(dt);
}

void DynamicSystem::steerBoat(){
    const glm::vec2 here(boat.getPos().x, boat.getPos().z);
    villages.findObstacles(here, boat.obstacles);
    traffic.addObstacles(here, boat.obstacles);
    railway.findObstacles(here, 30.0f, boat.obstacles);
    if (airplane.isFloating()){
        const glm::vec3 p = airplane.getPos(), nose = airplane.getDirection(), right = glm::cross(nose, Y_AXIS);
        auto flat = [&p](glm::vec3 d){ return glm::vec2(p.x + d.x, p.z + d.z); };
        boat.obstacles.push_back({flat(nose * 2.4f), flat(nose * -2.0f), 1.6f});
        boat.obstacles.push_back({flat(nose * 1.0f + right * 4.6f), flat(nose * 1.0f - right * 4.6f), 0.6f});
    }
    if (window) boat.readKeys(window);
}

void DynamicSystem::moveHorse(float dt){
    if (!horse.isPlaced() || glm::distance(horse.getPos(), camera.position) > 500.0f) return;
    const glm::vec2 here(horse.getPos().x, horse.getPos().z);
    horse.obstacles.clear();
    if (isRiding()){
        const float around = 6.0f + 1.3f * std::fabs(horse.getSpeed());
        villages.findObstacles(here, horse.obstacles);
        villages.findHouses(here, horse.obstacles);
        trees.findTrunks(here, around, horse.obstacles);
        rocks.findBoulders(here, around, horse.obstacles);
        railway.findObstacles(horse.getPos(), around, horse.obstacles);
        railway.findRailings(horse.getPos(), horse.obstacles);
        if (window) horse.readKeys(window);
    }
    horse.ridden = isRiding();
    horse.waveStrength = getWaves();
    horse.waveTime = waveTime - std::min(dt, 0.25f);
    horse.update(dt);
    horse.covered = railway.inTunnel(horse.getPos() + Y_AXIS) > 0.0f;
    if (isRiding()){
        horse.moveCamera(camera, window, dt);
        railway.confine(horse.getPos() + Y_AXIS * 1.95f, camera.position);
    }

    HorsePose& pose = horse.getPose();
    if (pose.gulped()) seaLife.sip(pose.getLips(horse.getBody()));
    if (pose.getDripping() > 0.0f) seaLife.drip(pose.getLips(horse.getBody()), pose.getDripping(), dt);
    HorsePose::Step step;
    while (pose.stepped(step)){
        const glm::vec2 p(step.position.x, step.position.z);
        const Village* village = villages.find(glm::ivec2(glm::floor(p / Village::CELL)));
        const float above = step.position.y - waterHeight, slope = std::acos(glm::clamp(horse.getGroundNormal().y, -1.0f, 1.0f));
        const bool track = railway.isOnTrack(step.position), path = track || (village && village->isPath(p));
        const bool snow = !track && slope < 0.75f && Weather::snowCover(above, winter) > 0.6f;
        HoofSound::Ground ground = above < 0.02f ? HoofSound::WATER : !snow && (path || slope > 0.55f) ? HoofSound::HARD : HoofSound::SOFT;
        hoofSounds.push_back({ground, step.strength, step.position, step.ago});
        const glm::vec3 nose = horse.getDirection();
        const glm::vec2 velocity = glm::vec2(nose.x, nose.z) * horse.getSpeed();
        if (ground == HoofSound::WATER) seaLife.step({p.x, waterHeight + 0.02f, p.y}, velocity, step.strength, true);
        else if (step.strength > 0.4f && storm < 0.3f && (snow || path || above < 2.2f)) seaLife.step(step.position + Y_AXIS * 0.05f, velocity, step.strength, false);
    }
    if (hoofSounds.size() > 32) hoofSounds.erase(hoofSounds.begin(), hoofSounds.end() - 32);
}

bool DynamicSystem::hear(HoofSound& sound){
    if (hoofSounds.empty()) return false;
    sound = hoofSounds.back();
    hoofSounds.pop_back();
    return true;
}

// The nearest meadow or beach where nothing is in the way
bool DynamicSystem::findPasture(glm::vec2 from, glm::vec2& place, float& heading) const{
    std::vector<Boat::Obstacle> around;
    for (float r = 3.0f; r < 420.0f; r += 2.0f + r * 0.03f){
        const int count = std::max((int)(r * 1.2f), 8);
        for (int i = 0; i < count; ++i){
            const float a = glm::two_pi<float>() * i / count;
            const glm::vec2 p = from + r * glm::vec2(std::cos(a), std::sin(a));
            if (!horse.canStand(p)) continue;
            const Village* village = villages.find(glm::ivec2(glm::floor(p / Village::CELL)));
            if (village && village->toHouse(p) < 4.0f) continue;
            if (railway.trackIn(p) != glm::vec4(0.0f)) continue;
            around.clear();
            trees.findTrunks(p, 3.0f, around);
            rocks.findBoulders(p, 3.0f, around);
            railway.findObstacles(p, 6.0f, around);
            if (!around.empty()) continue;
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
            if (!findPasture(here, p, heading)){ trees.open = false; return false; }
            horse.place(p, heading);
        }
        horse.resetCamera();
        horse.moveCamera(camera, nullptr, 0.0f);
    }
    else airplane.placeCamera();
    water.wake.stop();
    vehicle = next;
    trees.open = isRiding();
    return true;
}

// ------------------------------------------------------------------------- drawing

void DynamicSystem::setLighting(const Lighting& lighting){
    for (Shader* s : {&shader, &farTerrainShader, &tunnelTerrainShader, &airplaneShader, &waterShader, &birdShader, &villageShader, &villageShadowShader, &treeShader, &treeShadowShader, &rockShader, &grassShader, &boatShader, &horseShader, &animalShader, &sprayShader, &railwayShader, &smokeShader}){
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
        // the lamps of a tunnel are above it
        const float under = glm::smoothstep(0.0f, 9.0f, railway.inTunnel(horse.getPos() + Y_AXIS));
        const glm::vec3 light = glm::normalize(glm::mix(sunDirection, glm::vec3(0.10f, 1.0f, 0.15f), under));
        shadow.draw(horse.getPos() + Y_AXIS * 1.25f, 2.3f, light, [this](const glm::mat4& view, const glm::mat4& proj){
            setViewAndShadows(horseShader, true);
            horseShader.setMatrix("view", view);
            horseShader.setMatrix("proj", proj);
            horse.draw(horseShader);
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

void DynamicSystem::drawTerrain(bool reflected){
    for (Shader* s : {&shader, &farTerrainShader, &tunnelTerrainShader}){
        setViewAndShadows(*s, reflected);
        ground.bind(*s);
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
    grass.draw(grassShader, terrain, camera, camera.getProj() * camera.getView(), [this](glm::vec2 p){ return railway.trackIn(p); });
}

void DynamicSystem::drawBoat(bool reflected){
    if (!boat.isPlaced() || glm::distance(boat.getPos(), camera.position) > (reflected ? 250.0f : 700.0f)) return;
    setViewAndShadows(boatShader, reflected);
    boatShader.setFloat("sunlit", isSunlit(boat.getPos()));
    boat.draw(boatShader);
}

void DynamicSystem::drawHorse(bool reflected){
    if (!horse.isPlaced() || glm::distance(horse.getPos(), camera.position) > (reflected ? 90.0f : 400.0f)) return;
    setViewAndShadows(horseShader, reflected);
    horseShader.setFloat("sunlit", isSunlit(horse.getPos() + Y_AXIS * 1.5f));
    railway.light(horseShader, horse.getPos() + Y_AXIS);
    horse.draw(horseShader);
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

void DynamicSystem::drawAnimals(bool reflected){
    if (seaLife.getAnimals().empty()) return;
    setViewAndShadows(animalShader, reflected);
    seaLife.draw(animalShader, [this](glm::vec3 p){ return isSunlit(p); });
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

    // --- shadows
    drawShadow();
    villages.update(camera.position);
    villageShadowShader.use();
    villages.drawShadows(villageShadowShader, sunDirection);
    trees.update(camera.position, villages);
    bool changed = rocks.update(camera.position, villages);
    changed |= railway.changed(camera.position);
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
    });

    auto drawWorld = [this](bool reflected){
        drawTerrain(reflected);
        drawVillages(reflected);
        drawTrees(reflected);
        drawRocks(reflected);
        if (!reflected) drawGrass();
        drawBoat(reflected);
        drawHorse(reflected);
        drawCrates(reflected);
        drawTraffic(reflected);
        drawRailway(reflected);
        drawAnimals(reflected);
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
    if (camera.position.y >= waterHeight && railway.inTunnel(camera.position) < 2.0f) rain.draw(camera, cameraVelocity, depthTexture, fade);
}

void DynamicSystem::addConfigParamsToImgui()
{
    ImGui::Checkbox("Draw Water", &water.visible);
    ImGui::SliderFloat("Waves", &waveStrength, 0.0f, 3.0f);
    ImGui::Checkbox("Birds", &birds.enabled);
    ImGui::Checkbox("Other Boats", &traffic.enabled);
    ImGui::Checkbox("Trains", &railway.enabled);
    ImGui::Checkbox("Whales and Dolphins", &seaLife.enabled);
    ImGui::Checkbox("Villages", &villages.enabled);
    ImGui::Checkbox("Trees", &trees.enabled);
    ImGui::Checkbox("Rocks", &rocks.enabled);
    ImGui::Checkbox("Grass and Flowers", &grass.enabled);
    ImGui::Checkbox("Draw Normals", &drawNormals);
    ImGui::Checkbox("Line Mode", &lineMode);
}
