#include "dynamic_system.h"

DynamicSystem::DynamicSystem(Camera& camera, Shader& shader, Shader& normalShader, Shader& airplaneShader,
    Shader& waterShader, Airplane& airplane, float maxHeight, 
    float waterHeight, glm::vec3 sunDirection)
        :camera(camera), shader(shader), normalShader(normalShader), airplaneShader(airplaneShader),
        waterShader(waterShader), airplane(airplane), terrain(camera), waterHeight(waterHeight), 
        moveFac(0.0f), noiseTexture(funcs::genNoiseTexture()),
        normalMap("textures/normal_map.png", Texture::DIFFUSE, GL_REPEAT, GL_REPEAT),
        sunDirection(sunDirection), birds(waterHeight), villages(waterHeight), trees(waterHeight)
        {
            createShadowTarget();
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

            for (Shader* s : {&birdShader, &villageShader, &treeShader}){
                s->use();
                s->setMatrix("proj", terrain.proj);
            }

            setLighting(Lighting{});
        }

void DynamicSystem::update(float dt){
        airplane.update(dt);
        birds.update(dt, airplane.getPos(), sunHeight);
        moveFac += moveVel * dt;
        moveFac -= (int)moveFac;
}


void DynamicSystem::setLighting(const Lighting& lighting){
    for (Shader* s : {&shader, &airplaneShader, &waterShader, &birdShader, &villageShader, &villageShadowShader, &treeShader, &treeShadowShader}){
        s->use();
        lighting.apply(*s);
    }
    sunDirection = lighting.direction;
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

/*
The sun is so far away that its light is parallel: whatever is behind the silhouette of the
airplane, as seen from the sun, is in its shadow. composite.glsl looks that up for every pixel.
*/
void DynamicSystem::drawAirplaneShadow(){
    const float size = REngine::PLANE_SHADOW_SIZE;
    const glm::vec3 center = airplane.getPos();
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

    shadowShader.use();
    shadowShader.setMatrix("view", view);
    shadowShader.setMatrix("proj", proj);
    airplane.drawModel(shadowShader);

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

    airplaneShader.use();
    airplaneShader.setMatrix("view", camera.getView());
    airplaneShader.setVec4("planeNorm", abovewater);
    airplane.draw(airplaneShader);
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
    glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(camera.position.x, waterHeight, camera.position.z));
    m = glm::rotate(m, glm::radians(-90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    m = glm::scale(m, glm::vec3(REngine::FAR_VIEW * 1.5f));
    waterShader.setMatrix("model", m);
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
    glBindVertexArray(plane.VAO);
    glDrawArrays(GL_TRIANGLES, 0, 6);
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
    airplane.draw(airplaneShader);
    drawBirds(false);

    fbo.unBind();
}

void DynamicSystem::addConfigParamsToImgui()
{
    ImGui::Checkbox("Draw Water", &drawWater);
    ImGui::Checkbox("Birds", &birds.enabled);
    ImGui::Checkbox("Villages", &villages.enabled);
    ImGui::Checkbox("Trees", &trees.enabled);
    ImGui::Checkbox("Draw Normals", &drawNormals);
    ImGui::Checkbox("Line Mode", &lineMode);
}