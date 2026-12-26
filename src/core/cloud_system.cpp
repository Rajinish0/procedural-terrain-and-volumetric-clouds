#include "cloud_system.h"

CloudSystem::CloudSystem(Camera& camera,
    ComputeShader& computeShader,
    glm::vec3 boundingRectDims,
    float nearPlane,
    float farPlane,
    float cloudHeight,
    glm::mat4 proj,
    glm::vec3 sunDirection,
    FrameBuffer& bgFBO,
    float densityThreshold ,
    float scale            ,
    float weatherScale     ,
    float higherScale      ,
    float sigma            ,
    float hg               
    )
    :camera(camera), computeShader(computeShader), cloudHeight(cloudHeight),
    densityThreshold(densityThreshold), scale(scale), weatherScale(weatherScale),
    higherScale(higherScale), sigma(sigma), hg(hg), fbo(bgFBO), boundingRectDims(boundingRectDims)
    {
    generateNoise();

    // the clouds are marched at half resolution and upscaled in the composite pass
    compT      = createTarget(REngine::WIDTH, REngine::HEIGHT, GL_RGBA8);
    cloudT     = createTarget(REngine::WIDTH/2, REngine::HEIGHT/2, GL_RGBA16F);
    cloudDistT = createTarget(REngine::WIDTH/2, REngine::HEIGHT/2, GL_R32F);
    fogT       = createTarget(REngine::WIDTH/2, REngine::HEIGHT/2, GL_RGBA16F);

    for (ComputeShader* s : {&computeShader, &compositeShader}){
        s->use();
        s->setFloat("near", nearPlane);
        s->setFloat("far", farPlane);
        s->setMatrix("invProjMat", glm::inverse(proj));
        s->setInt("sceneTexture", 1);
        s->setInt("depthTexture", 2);
        s->setInt("texture_clouds", 3);
        s->setInt("weather_data", 4);
        s->setInt("detailTexture", 5);
        s->setInt("cloudTexture", 6);
        s->setInt("cloudDistTexture", 7);
    }
    setLighting(Lighting{});
    compositeShader.setInt("planeShadow", 8);
    compositeShader.setInt("fogTexture", 9);
    }

void CloudSystem::setSharedUniforms(ComputeShader& shader){
    shader.use();
    shader.setMatrix("invViewMat", glm::inverse(camera.getView()));
    shader.setVec3("camPos", camera.position);
    shader.setFloat("cloudBottom", cloudHeight - boundingRectDims.y / 2.0f);
    shader.setFloat("cloudTop", cloudHeight + boundingRectDims.y / 2.0f);
    shader.setFloat("noisePeriod", boundingRectDims.x);
    shader.setVec3("wind", glm::vec3(0.0f, 0.0f, (float)glfwGetTime()*REngine::WIND_SPEED));
    shader.setFloat("densityThreshold", densityThreshold - 0.42f * storm); // no gaps when it rains
    shader.setFloat("scale", scale);
    shader.setFloat("weatherScale", weatherScale);
    shader.setFloat("higherScale", higherScale);
    shader.setFloat("SIGMA", sigma);
    shader.setFloat("HG", hg);
}

void CloudSystem::setBolt(const std::vector<Weather::Segment>& bolt){
    compositeShader.use();
    const int count = std::min((int)bolt.size(), Weather::MAX_SEGMENTS);
    compositeShader.setInt("boltParts", count);
    for (int i = 0; i < count; ++i){
        const std::string index = "[" + std::to_string(i) + "]";
        compositeShader.setVec4("boltA" + index, bolt[i].a);
        compositeShader.setVec4("boltB" + index, bolt[i].b);
    }
}

void CloudSystem::setLighting(const Lighting& lighting){
    storm = lighting.storm;
    for (ComputeShader* s : {&computeShader, &compositeShader}){
        s->use();
        lighting.apply(*s);
    }
}

void CloudSystem::setAirplaneShadow(GLuint texture, const glm::mat4& matrix, float size, float start, bool onWater){
    planeShadowSize = size;
    planeShadowStart = start;
    planeShadowOnWater = onWater;
    planeShadowT = texture;
    planeShadowMat = matrix;
}

void CloudSystem::update(FrameBuffer& fbo){
    glDisable(GL_BLEND);

    auto bind = [](int unit, GLenum target, GLuint id){
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(target, id);
    };
    bind(1, GL_TEXTURE_2D, fbo.textureId);
    bind(2, GL_TEXTURE_2D, fbo.depthTextureId);
    bind(3, GL_TEXTURE_3D, shapeTextureId);
    bind(4, GL_TEXTURE_2D, weatherTextureId);
    bind(5, GL_TEXTURE_3D, detailTextureId);
    bind(6, GL_TEXTURE_2D, cloudT);
    bind(7, GL_TEXTURE_2D, cloudDistT);
    bind(8, GL_TEXTURE_2D, planeShadowT);
    bind(9, GL_TEXTURE_2D, fogT);

    auto dispatch = [](unsigned int width, unsigned int height){
        glDispatchCompute((width + 15) / 16, (height + 15) / 16, 1);
        glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT);
    };

    setSharedUniforms(computeShader);
    glBindImageTexture(0, cloudT, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
    glBindImageTexture(1, cloudDistT, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_R32F);
    glBindImageTexture(2, fogT, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
    dispatch(REngine::WIDTH/2, REngine::HEIGHT/2);

    setSharedUniforms(compositeShader);
    compositeShader.setMatrix("planeShadowMat", planeShadowMat);
    compositeShader.setFloat("planeShadowSize", planeShadowSize);
    compositeShader.setFloat("planeShadowStart", planeShadowStart);
    compositeShader.setBool("planeShadowOnWater", planeShadowOnWater);
    glBindImageTexture(0, compT, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA8);
    dispatch(REngine::WIDTH, REngine::HEIGHT);
}


void CloudSystem::draw(Shader& shader){
    shader.use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, compT);
    glBindVertexArray(plane.VAO);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}


void CloudSystem::addConfigParamsToImgui(){
    ImGui::SliderFloat("Density Threshold", &densityThreshold, 0.0f, 1.0f);
    ImGui::SliderFloat("Scale", &scale, 0.0f, 2.0f);
    ImGui::SliderFloat("HG", &hg, 0.0f, 1.0f);
    ImGui::SliderFloat("SIGMA", &sigma, 0.0f, 2.0f);
    ImGui::SliderFloat("Higher Scale", &higherScale, 0.0f, 20.0f);
    ImGui::SliderFloat("Weather Scale", &weatherScale, 0.0f, 1.0f);
    ImGui::SliderFloat("Cloud Height", &cloudHeight, 20.0f, 300.0f);
}

void CloudSystem::generateNoise(){
    ComputeShader generator{"shaders/cloud_noise.glsl"};
    generator.use();

    auto createTexture = [](GLenum target, int size){
        GLuint id;
        glGenTextures(1, &id);
        glBindTexture(target, id);
        glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(target, GL_TEXTURE_WRAP_R, GL_REPEAT);
        if (target == GL_TEXTURE_3D) glTexStorage3D(target, 1, GL_RGBA8, size, size, size);
        else                         glTexStorage2D(target, 1, GL_RGBA8, size, size);
        return id;
    };
    auto fillVolume = [&](GLuint id, int size, int kind){
        glBindImageTexture(0, id, 0, GL_TRUE, 0, GL_WRITE_ONLY, GL_RGBA8);
        generator.setInt("kind", kind);
        // one slice at a time, a single long dispatch could trigger the driver's timeout
        for (int slice = 0; slice < size; ++slice){
            generator.setInt("slice", slice);
            glDispatchCompute(size / 8, size / 8, 1);
        }
    };

    glActiveTexture(GL_TEXTURE0);
    shapeTextureId   = createTexture(GL_TEXTURE_3D, 128);
    detailTextureId  = createTexture(GL_TEXTURE_3D, 64);
    weatherTextureId = createTexture(GL_TEXTURE_2D, 512);

    fillVolume(shapeTextureId, 128, 0);
    fillVolume(detailTextureId, 64, 1);
    glBindImageTexture(1, weatherTextureId, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA8);
    generator.setInt("kind", 2);
    glDispatchCompute(512 / 8, 512 / 8, 1);
    glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT);
}

GLuint CloudSystem::createTarget(int width, int height, GLenum format){
    GLuint id;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexStorage2D(GL_TEXTURE_2D, 1, format, width, height);
    glBindTexture(GL_TEXTURE_2D, 0);
    return id;
}
