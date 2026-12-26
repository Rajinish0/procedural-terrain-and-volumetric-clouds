#include "dynamic_system.h"

DynamicSystem::DynamicSystem(Camera& camera, Shader& shader, Shader& normalShader, Shader& airplaneShader,
    Shader& waterShader, Airplane& airplane, float maxHeight, 
    float waterHeight, glm::vec3 sunDirection)
        :camera(camera), shader(shader), normalShader(normalShader), airplaneShader(airplaneShader),
        waterShader(waterShader), airplane(airplane), terrain(camera), waterHeight(waterHeight), 
        moveFac(0.0f), noiseTexture(funcs::genNoiseTexture()),
        normalMap("textures/normal_map.png", Texture::DIFFUSE, GL_REPEAT, GL_REPEAT),
        sunDirection(sunDirection), birds(waterHeight), villages(waterHeight), trees(waterHeight), boat(waterHeight),
        traffic(waterHeight, [waterHeight](glm::vec2 p){ return waterHeight - Village::height(p, 6); }),
        seaLife(waterHeight, [waterHeight](glm::vec2 p){ return waterHeight - Village::height(p, 5); })
        {
            createShadowTarget();
            createWaterMesh();
            airplane.water.height = waterHeight;
            airplane.water.depth = [waterHeight](glm::vec2 p){ return waterHeight - Village::height(p); };
            glGenVertexArrays(1, &rainVAO);
            // alpha 0 marks "nothing but sky" for the water shader
            reflection.setClearColor(glm::vec4(0.0f));

            shader.use();
            shader.setFloat("maxHeight", maxHeight);
            shader.setFloat("waterHeight", waterHeight);
            shader.setInt("noiseMap", 3);

            airplaneShader.use();

            normalShader.use();
            normalShader.setFloat("maxHeight", maxHeight);

            waterShader.use();
            waterShader.setInt("reflectionMap", 0);
            waterShader.setInt("refractionMap", 1);
            waterShader.setInt("noiseMap", 2);
            waterShader.setInt("normalMap", 3);
            waterShader.setInt("depthMap", 4);
            waterShader.setFloat("near", REngine::NEAR_VIEW);
            waterShader.setFloat("far", REngine::FAR_VIEW);

            waterShader.setFloat("waterHeight", waterHeight);

            for (Shader* s : {&birdShader, &villageShader, &treeShader, &boatShader, &animalShader, &sprayShader}){
                s->use();
                s->setMatrix("proj", terrain.proj);
            }

            setLighting(Lighting{});
        }

void DynamicSystem::update(float dt){
        waveTime = std::fmod((float)glfwGetTime(), 1000.0f);
        boat.waveStrength = getWaves();
        if (sailing){
            villages.findObstacles({boat.getPos().x, boat.getPos().z}, boat.obstacles);
            traffic.addObstacles({boat.getPos().x, boat.getPos().z}, boat.obstacles);
            if (airplane.isFloating()){
                const glm::vec3 p = airplane.getPos(), nose = airplane.getDirection(), right = glm::cross(nose, Y_AXIS);
                auto flat = [&p](glm::vec3 d){ return glm::vec2(p.x + d.x, p.z + d.z); };
                boat.obstacles.push_back({flat(nose * 1.2f), flat(nose * -1.0f), 0.8f});
                boat.obstacles.push_back({flat(nose * 0.5f + right * 2.3f), flat(nose * 0.5f - right * 2.3f), 0.3f});
            }
            if (window) boat.readKeys(window);
        }
        if (!waiting && isAirplaneVisible()) moveAirplane(dt);
        boat.update(dt, waveTime);
        if (sailing){
            const glm::vec3 bow = boat.getDirection();
            boat.moveCamera(camera, window, dt);
            wake.update(dt, {boat.getPos().x, boat.getPos().z}, {bow.x, bow.z}, boat.getSpeed(), boat.getEngine(), {});
        }
        else if (airplane.sinceTouch() < 12.0f){
            const glm::vec3 nose = airplane.getDirection(), v = airplane.getLinearVel();
            const float speed = glm::length(glm::vec2(v.x, v.z));
            // the faster it is, the higher it lies in the water
            wake.update(dt, {airplane.getPos().x, airplane.getPos().z}, glm::normalize(glm::vec2(nose.x, nose.z) + 1e-5f), speed, 0.0f,
                        {1.25f, 0.27f, airplane.getSkim() * glm::mix(0.35f, 0.13f, glm::smoothstep(3.0f, 11.0f, speed)), 0.5f, 0.25f});
        }
        else wake.stop();
        birds.update(dt, getPlayerPos(), storm > 0.4f ? -1.0f : sunHeight); // they don't like rain
        if (dt > 0.0f){
            glm::vec3 v = (camera.position - lastCamera) / dt;
            if (glm::length(v) > 90.0f) v = cameraVelocity; // it jumped to the other vehicle
            cameraVelocity += (v - cameraVelocity) * (1.0f - std::exp(-8.0f * dt));
        }
        lastCamera = camera.position;

        // rain with gusts, from the same side as the clouds and the waves
        const float gust = 1.0f + 0.45f * std::sin(waveTime * 0.41f) + 0.30f * std::sin(waveTime * 0.97f + 1.0f);
        rainVelocity = {1.1f * gust, -5.5f, -0.8f * gust}; // slower than real rain, that looks calmer
        // the drops drift along with the boat, otherwise they would come towards you very fast
        if (sailing) rainVelocity += 0.65f * glm::vec3(cameraVelocity.x, 0.0f, cameraVelocity.z);
        rainFallen += rainVelocity * dt;
        rainFallen.x = std::fmod(rainFallen.x, 60.0f); // both boxes in rain_v.glsl fit into that
        rainFallen.z = std::fmod(rainFallen.z, 60.0f);
        frameTime += (dt - frameTime) * 0.2f;
        const glm::vec2 player(getPlayerPos().x, getPlayerPos().z);
        villages.findPiers(player, 900.0f, piers);
        if (!waiting && !villages.busy()) traffic.update(dt, waveTime, getWaves(), player, boat.isPlaced() ? &boat : nullptr, piers);
        ships.clear();
        for (const Traffic::Ship& s : traffic.getShips()) ships.push_back(s.position);
        if (!waiting) seaLife.update(dt, getPlayerPos(), sailing ? boat.getVelocity() : glm::vec2(airplane.getDirection().x, airplane.getDirection().z), sailing, ships);
        Airplane::Splash s;
        while (airplane.splashed(s)){
            if (!s.landing) seaLife.spray({s.position, s.velocity, s.out, s.strength, s.seconds});
            else seaLife.addSound({SeaLife::Sound::SPLASH, s.position, std::min(0.25f + 0.9f * s.strength, 1.0f)});
        }
        moveFac += moveVel * dt;
        moveFac -= (int)moveFac;
}


void DynamicSystem::moveAirplane(float dt){
    const glm::vec2 p(airplane.getPos().x, airplane.getPos().z);
    airplane.water.time = waveTime;
    airplane.water.waves = getWaves();
    airplane.water.obstacles.clear();
    if (airplane.getPos().y < waterHeight + 4.0f){
        villages.findObstacles(p, airplane.water.obstacles);
        traffic.addObstacles(p, airplane.water.obstacles);
        if (boat.isPlaced()){
            const glm::vec2 b(boat.getPos().x, boat.getPos().z), bow(boat.getDirection().x, boat.getDirection().z);
            airplane.water.obstacles.push_back({b + bow * 2.6f, b - bow * 2.4f, 1.3f});
        }
    }
    airplane.crewed = !sailing;
    airplane.update(dt);
}

float DynamicSystem::getWaves() const{
    return std::max(waveStrength, std::min(waveStrength * (1.0f + 0.9f * storm), 3.0f));
}

bool DynamicSystem::setSailing(bool sail){
    if (sail && !sailing){
        const glm::vec2 plane(airplane.getPos().x, airplane.getPos().z);
        if (!boat.isPlaced() || glm::distance(plane, glm::vec2(boat.getPos().x, boat.getPos().z)) > 450.0f){
            glm::vec2 p;
            float heading;
            if (!villages.findDock(plane, p, heading)) return false;
            boat.place(p, heading);
        }
        boat.resetCamera();
        boat.moveCamera(camera, nullptr, 0.0f);
    }
    else if (!sail && sailing) airplane.placeCamera();
    wake.stop();
    sailing = sail;
    return true;
}

void DynamicSystem::setLighting(const Lighting& lighting){
    for (Shader* s : {&shader, &airplaneShader, &waterShader, &birdShader, &villageShader, &villageShadowShader, &treeShader, &treeShadowShader, &boatShader, &rainShader, &splashShader, &animalShader, &sprayShader}){
        s->use();
        lighting.apply(*s);
    }
    sunDirection = lighting.direction;
    waveTime = lighting.time;
    storm = lighting.storm;
    rain = lighting.rain;
    sunHeight = lighting.sunPosition.y;

    // the 12th channel of the light map is something else
    float weights[SunPath::HORIZONS];
    lighting.horizonWeights(weights);
    for (Shader* s : {&shader, &villageShader, &treeShader}){
        s->use();
        for (int i = 0; i < 3; ++i)
            s->setVec4("horizonWeights[" + std::to_string(i) + "]",
                       glm::vec4(weights[4*i], weights[4*i + 1], weights[4*i + 2], i < 2 ? weights[4*i + 3] : 0.0f));
    }
}

void DynamicSystem::createShadowTarget(){
    const int size = REngine::PLANE_SHADOW_RESOLUTION;
    glGenTextures(1, &shadowTexture);
    glBindTexture(GL_TEXTURE_2D, shadowTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    // no shadow outside
    const float nothing[] = {0.0f, 0.0f, 0.0f, 0.0f};
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, nothing);

    glGenFramebuffers(1, &shadowFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, shadowTexture, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        std::cerr << "ERROR::FRAMEBUFFER:: Shadow framebuffer is not complete!" << std::endl;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
}

// Fine triangles around the camera for the waves, and coarse ones up to the horizon
void DynamicSystem::createWaterMesh(){
    const int RINGS = 180, SIDES = 224;
    const float FIRST = 0.4f, LAST = REngine::FAR_VIEW * 1.5f;
    std::vector<glm::vec2> points{glm::vec2(0.0f)};
    std::vector<unsigned int> indices;
    for (int ring = 0; ring < RINGS; ++ring){
        const float r = FIRST * std::pow(LAST / FIRST, (float)ring / (RINGS - 1));
        for (int side = 0; side < SIDES; ++side){
            const float a = glm::two_pi<float>() * side / SIDES;
            points.push_back(r * glm::vec2(std::cos(a), std::sin(a)));
            const unsigned int next = (side + 1) % SIDES, now = 1 + ring * SIDES, before = now - SIDES;
            if (ring == 0) indices.insert(indices.end(), {0u, now + side, now + next});
            else indices.insert(indices.end(), {before + side, now + side, now + next, before + side, now + next, before + next});
        }
    }
    waterIndices = (int)indices.size();
    glGenVertexArrays(1, &waterVAO);
    glGenBuffers(2, waterBuffers);
    glBindVertexArray(waterVAO);
    glBindBuffer(GL_ARRAY_BUFFER, waterBuffers[0]);
    glBufferData(GL_ARRAY_BUFFER, points.size() * sizeof(glm::vec2), points.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, waterBuffers[1]);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(glm::vec2), nullptr);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

/*
The sun is so far away that its light is parallel: whatever is behind the silhouette of the
airplane, as seen from the sun, is in its shadow. composite.glsl looks that up for every pixel.
*/
void DynamicSystem::drawAirplaneShadow(){
    const float size = getShadowSize();
    const glm::vec3 center = sailing ? boat.getPos() + Y_AXIS * 1.2f : airplane.getPos();
    const glm::mat4 view = glm::lookAt(center + sunDirection * size, center, Y_AXIS);
    const glm::mat4 proj = glm::ortho(-size, size, -size, size, 0.0f, 2.0f * size);
    shadowMatrix = proj * view;

    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    glViewport(0, 0, REngine::PLANE_SHADOW_RESOLUTION, REngine::PLANE_SHADOW_RESOLUTION);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFBO);
    glDisable(GL_CLIP_DISTANCE0);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    if (sailing){
        boatShader.use();
        villages.bind(boatShader, true);
        trees.bind(boatShader, true);
        boatShader.setMatrix("view", view);
        boatShader.setMatrix("proj", proj);
        boat.draw(boatShader);
        boatShader.setMatrix("proj", terrain.proj);
    }
    else {
        shadowShader.use();
        shadowShader.setMatrix("view", view);
        shadowShader.setMatrix("proj", proj);
        airplane.drawModel(shadowShader);
    }

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, shadowTexture);
    glGenerateMipmap(GL_TEXTURE_2D); // for soft edges

    glEnable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
}

void DynamicSystem::drawBirds(bool reflected){
    birdShader.use();
    birdShader.setMatrix("view", camera.getView());
    birdShader.setVec3("camPos", camera.position);
    if (reflected)
        birdShader.setVec4("planeNorm", glm::vec4(0.0f, 1.0f, 0.0f, -waterHeight));
    birds.draw();
}

void DynamicSystem::drawVillages(bool reflected){
    villageShader.use();
    villageShader.setMatrix("view", camera.getView());
    villageShader.setVec3("camPos", camera.position);
    villageShader.setBool("haze", reflected);
    if (reflected)
        villageShader.setVec4("planeNorm", glm::vec4(0.0f, 1.0f, 0.0f, -waterHeight));
    villages.bind(villageShader, reflected);
    trees.bind(villageShader, reflected);
    villages.draw(villageShader, terrain.proj * camera.getView(), reflected);
}

void DynamicSystem::drawTrees(bool reflected){
    treeShader.use();
    treeShader.setMatrix("view", camera.getView());
    treeShader.setVec3("camPos", camera.position);
    treeShader.setBool("haze", reflected);
    treeShader.setInt("noiseMap", 3);
    if (reflected)
        treeShader.setVec4("planeNorm", glm::vec4(0.0f, 1.0f, 0.0f, -waterHeight));
    villages.bind(treeShader, reflected);
    trees.bind(treeShader, reflected);
    trees.draw(treeShader, terrain.proj * camera.getView(), reflected);
}

void DynamicSystem::drawBoat(bool reflected){
    if (!boat.isPlaced() || glm::distance(boat.getPos(), camera.position) > (reflected ? 250.0f : 700.0f)) return;
    boatShader.use();
    boatShader.setMatrix("view", camera.getView());
    boatShader.setVec3("camPos", camera.position);
    boatShader.setBool("haze", reflected);
    if (reflected)
        boatShader.setVec4("planeNorm", glm::vec4(0.0f, 1.0f, 0.0f, -waterHeight));

    boatShader.setFloat("sunlit", isSunlit(boat.getPos()));

    villages.bind(boatShader, reflected);
    trees.bind(boatShader, reflected);
    boat.draw(boatShader);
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

void DynamicSystem::drawTraffic(bool reflected){
    if (traffic.getShips().empty()) return;
    boatShader.use();
    boatShader.setMatrix("view", camera.getView());
    boatShader.setVec3("camPos", camera.position);
    boatShader.setBool("haze", reflected);
    if (reflected)
        boatShader.setVec4("planeNorm", glm::vec4(0.0f, 1.0f, 0.0f, -waterHeight));
    villages.bind(boatShader, reflected);
    trees.bind(boatShader, reflected);
    traffic.draw(boatShader, boat, camera.position, reflected ? 300.0f : 800.0f, [this](glm::vec3 p){ return isSunlit(p); });
}

void DynamicSystem::drawAnimals(bool reflected){
    if (seaLife.getAnimals().empty()) return;
    animalShader.use();
    animalShader.setMatrix("view", camera.getView());
    animalShader.setVec3("camPos", camera.position);
    animalShader.setBool("haze", reflected);
    if (reflected)
        animalShader.setVec4("planeNorm", glm::vec4(0.0f, 1.0f, 0.0f, -waterHeight));
    villages.bind(animalShader, reflected);
    trees.bind(animalShader, reflected);
    seaLife.draw(animalShader, [this](glm::vec3 p){ return isSunlit(p); });
}

void DynamicSystem::drawCrates(bool reflected){
    if (crates.empty()) return;
    airplaneShader.use();
    airplaneShader.setMatrix("view", camera.getView());
    if (reflected)
        airplaneShader.setVec4("planeNorm", glm::vec4(0.0f, 1.0f, 0.0f, -waterHeight));
    for (const glm::mat4& m : crates) airplane.drawCrate(airplaneShader, m);
}

// the scene seen from below the water surface, everything under water is clipped
void DynamicSystem::drawReflection(){
    const glm::vec3 position = camera.position;
    const float pitch = camera.pitch;
    camera.position.y = 2.0f * waterHeight - position.y;
    camera.pitch = -pitch;
    camera.updateDirection();

    const glm::vec4 abovewater(0.0f, 1.0f, 0.0f, -waterHeight);
    glEnable(GL_CLIP_DISTANCE0);
    reflection.Bind();

    shader.use();
    shader.setMatrix("view", camera.getView());
    shader.setVec4("planeNorm", abovewater);
    shader.setVec3("camPos", camera.position);
    shader.setBool("haze", true);
    villages.bind(shader, true);
    trees.bind(shader, true);
    terrain.draw(shader, 1);
    shader.setBool("haze", false);
    drawVillages(true);
    drawTrees(true);
    drawBoat(true);
    drawCrates(true);
    drawTraffic(true);
    drawAnimals(true);

    airplaneShader.use();
    airplaneShader.setMatrix("view", camera.getView());
    airplaneShader.setVec4("planeNorm", abovewater);
    if (isAirplaneVisible()) airplane.draw(airplaneShader);
    drawBirds(true);

    reflection.unBind();
    glDisable(GL_CLIP_DISTANCE0);

    camera.position = position;
    camera.pitch = pitch;
    camera.updateDirection();
}

void DynamicSystem::drawWaterPlane(){
    waterShader.use();
    waterShader.setMatrix("view", camera.getView());
    waterShader.setFloat("time", waveTime);
    Waves::apply(waterShader, getWaves());
    wake.bind(waterShader, 5);
    traffic.apply(waterShader);
    seaLife.apply(waterShader);
    waterShader.setFloat("moveFac", moveFac);
    waterShader.setVec3("camPos", camera.position);

    const GLuint textures[] = {reflection.textureId, refraction.textureId, noiseTexture,
                               normalMap.id, refraction.depthTextureId};
    for (int i = 0; i < 5; ++i){
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, textures[i]);
    }

    // the shader blends with the refraction itself
    glDisable(GL_BLEND);
    glBindVertexArray(waterVAO);
    glDrawElements(GL_TRIANGLES, waterIndices, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
    glEnable(GL_BLEND);
}

void DynamicSystem::draw(FrameBuffer& fbo){

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, noiseTexture);

    drawAirplaneShadow();

    villages.update(camera.position);
    villageShadowShader.use();
    villages.drawShadows(villageShadowShader, sunDirection);

    trees.update(camera.position, villages);
    treeShadowShader.use();
    trees.drawShadows(treeShadowShader, camera.direction, sunDirection);

    if (drawWater && camera.position.y > waterHeight)
        drawReflection();

    fbo.Bind();
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CLIP_DISTANCE0);

    if (lineMode)
        glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);

    shader.use();
    shader.setMatrix("view", camera.getView());
    shader.setVec3("camPos", camera.position);
    villages.bind(shader);
    trees.bind(shader);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, noiseTexture);
    terrain.draw(shader);

    drawVillages(false);
    drawTrees(false);
    drawBoat(false);
    drawCrates(false);
    drawTraffic(false);
    drawAnimals(false);
    // on the water you also see the floats below the surface
    const bool floating = airplane.isFloating();
    airplaneShader.use();
    airplaneShader.setMatrix("view", camera.getView());
    if (floating) airplane.draw(airplaneShader);

    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

    if (drawNormals)
    {
        normalShader.use();
        normalShader.setMatrix("view", camera.getView());
        terrain.draw(normalShader);
    }

    if (drawWater)
    {
        // what is below the surface has just been drawn, no need for a separate pass
        fbo.copyTo(refraction);
        drawWaterPlane();
    }

    airplaneShader.use();
    airplaneShader.setMatrix("view", camera.getView());
    if (!sailing && !floating) airplane.draw(airplaneShader);
    drawBirds(false);

    sprayShader.use();
    sprayShader.setMatrix("view", camera.getView());
    sprayShader.setVec3("cameraVelocity", cameraVelocity);
    sprayShader.setFloat("waterHeight", waterHeight);
    seaLife.drawSpray();

    fbo.unBind();
}

void DynamicSystem::drawRain(GLuint depthTexture, float fade){
    if (rain <= 0.0f || camera.position.y < waterHeight) return;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, depthTexture);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(rainVAO);

    const int drops = (int)(24000 * rain), splashes = (int)(5000 * rain);
    for (Shader* s : {&rainShader, &splashShader}){
        s->use();
        s->setMatrix("view", camera.getView());
        s->setMatrix("proj", terrain.proj);
        s->setVec3("camPos", camera.position);
        s->setFloat("fade", fade);
        s->setInt("depthTexture", 0);
        s->setFloat("amount", s == &rainShader ? 0.90f : 0.34f);
        s->setBool("splashes", s == &splashShader);
        if (s == &rainShader){
            s->setVec3("camVel", cameraVelocity);
            s->setVec3("fall", rainVelocity);
            s->setVec3("fallen", rainFallen);
            s->setFloat("shutter", glm::clamp(frameTime, 0.016f, 0.045f));
            glDrawArrays(GL_TRIANGLES, 0, 6 * drops);
        }
        else {
            s->setMatrix("invViewProj", glm::inverse(terrain.proj * camera.getView()));
            s->setInt("count", 7000);
            glDrawArrays(GL_TRIANGLES, 0, 6 * splashes);
        }
    }
    glBindVertexArray(0);
    glEnable(GL_DEPTH_TEST);
}

void DynamicSystem::addConfigParamsToImgui()
{
    ImGui::Checkbox("Draw Water", &drawWater);
    ImGui::SliderFloat("Waves", &waveStrength, 0.0f, 3.0f);
    ImGui::Checkbox("Birds", &birds.enabled);
    ImGui::Checkbox("Other Boats", &traffic.enabled);
    ImGui::Checkbox("Whales and Dolphins", &seaLife.enabled);
    ImGui::Checkbox("Villages", &villages.enabled);
    ImGui::Checkbox("Trees", &trees.enabled);
    ImGui::Checkbox("Draw Normals", &drawNormals);
    ImGui::Checkbox("Line Mode", &lineMode);
}