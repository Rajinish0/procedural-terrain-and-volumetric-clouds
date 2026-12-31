#include "cloud_system.h"
#include "villages.h"

CloudSystem::CloudSystem(Camera& camera,
    ComputeShader& computeShader,
    glm::vec3 boundingRectDims,
    float cloudHeight,
    float densityThreshold ,
    float scale            ,
    float weatherScale     ,
    float higherScale      ,
    float sigma            ,
    float hg               
    )
    :camera(camera), computeShader(computeShader), cloudHeight(cloudHeight),
    densityThreshold(densityThreshold), scale(scale), weatherScale(weatherScale),
    higherScale(higherScale), sigma(sigma), hg(hg), boundingRectDims(boundingRectDims),
    mountainShade([](glm::vec2 p){ return Village::height(p, 4); })
    {
    generateNoise();

    for (ComputeShader* s : {&computeShader, &compositeShader}){
        s->use();
        s->setFloat("near", REngine::NEAR_VIEW);
        s->setFloat("far", REngine::FAR_VIEW);
        s->setInt("sceneTexture", 1);
        s->setInt("depthTexture", 2);
        s->setInt("texture_clouds", 3);
        s->setInt("weather_data", 4);
        s->setInt("detailTexture", 5);
        s->setInt("cloudTexture", 6);
        s->setInt("cloudDistTexture", 7);
        s->setInt("mountainShade", 13);
    }
    setLighting(Lighting{});
    compositeShader.setInt("planeShadow", 8);
    compositeShader.setInt("fogTexture", 9);
    compositeShader.setInt("planeShadowDepth", 10);
    compositeShader.setInt("crowdShadow", 11);
    compositeShader.setInt("crowdShadowDepth", 12);
    }

// the clouds are marched at half resolution and upscaled in the composite pass
void CloudSystem::resize(glm::ivec2 size){
    if (size == this->size) return;
    this->size = size;
    halfSize = (size + 1) / 2;
    for (GLuint* id : {&compT, &cloudT, &cloudDistT, &fogT}) glDeleteTextures(1, id);
    compT      = createTarget(size, GL_RGBA8);
    cloudT     = createTarget(halfSize, GL_RGBA16F);
    cloudDistT = createTarget(halfSize, GL_R32F);
    fogT       = createTarget(halfSize, GL_RGBA16F);
}

void CloudSystem::setSharedUniforms(ComputeShader& shader){
    shader.use();
    shader.setMatrix("invProjMat", glm::inverse(camera.getProj()));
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
    shader.setVec2("shadeOrigin", mountainShade.getOrigin());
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

void CloudSystem::addMountainShade(Lighting& lighting){
    const glm::vec3 eye = camera.position;
    mountainShade.update({eye.x, eye.z}, lighting.shadeDirection());
    lighting.shadeAmount = glm::smoothstep(0.0f, 0.06f, std::abs(lighting.sunPosition.y - Lighting::SHADE_CHANGE));
    lighting.sunAtCamera = glm::mix(1.0f, mountainShade.lightAt(eye), lighting.shadeAmount);
}

void CloudSystem::setVehicleShadow(const VehicleShadow& shadow){
    planeShadowSize = shadow.getSize();
    planeShadowDepthT = shadow.getDepth();
    planeShadowT = shadow.getTexture();
    planeShadowMat = shadow.getMatrix();
}

void CloudSystem::update(const FrameBuffer& scene){
    resize({scene.getWidth(), scene.getHeight()});
    glDisable(GL_BLEND);

    auto bind = [](int unit, GLenum target, GLuint id){
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(target, id);
    };
    bind(1, GL_TEXTURE_2D, scene.textureId);
    bind(2, GL_TEXTURE_2D, scene.depthTextureId);
    bind(3, GL_TEXTURE_3D, shapeTextureId);
    bind(4, GL_TEXTURE_2D, weatherTextureId);
    bind(5, GL_TEXTURE_3D, detailTextureId);
    bind(6, GL_TEXTURE_2D, cloudT);
    bind(7, GL_TEXTURE_2D, cloudDistT);
    bind(8, GL_TEXTURE_2D, planeShadowT);
    bind(9, GL_TEXTURE_2D, fogT);
    bind(10, GL_TEXTURE_2D, planeShadowDepthT);
    bind(11, GL_TEXTURE_2D, crowdShadow ? crowdShadow->getTexture() : 0);
    bind(12, GL_TEXTURE_2D, crowdShadow ? crowdShadow->getDepth() : 0);
    glActiveTexture(GL_TEXTURE13);
    bind(13, GL_TEXTURE_2D, mountainShade.getTexture());

    auto dispatch = [](glm::ivec2 size){
        glDispatchCompute((size.x + 15) / 16, (size.y + 15) / 16, 1);
        glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT);
    };

    setSharedUniforms(computeShader);
    glBindImageTexture(0, cloudT, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
    glBindImageTexture(1, cloudDistT, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_R32F);
    glBindImageTexture(2, fogT, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
    dispatch(halfSize);

    setSharedUniforms(compositeShader);
    compositeShader.setMatrix("planeShadowMat", planeShadowMat);
    compositeShader.setFloat("planeShadowSize", planeShadowSize);
    compositeShader.setFloat("crowdShadowSize", crowdShadow ? crowdShadow->getSize() : 0.0f);
    if (crowdShadow) compositeShader.setMatrix("crowdShadowMat", crowdShadow->getMatrix());
    glBindImageTexture(0, compT, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA8);
    dispatch(size);
}


void CloudSystem::draw(Shader& shader){
    shader.use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, compT);
    glBindVertexArray(plane.VAO);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}


void CloudSystem::addSettings(Menu& menu){
    Menu::Page& page = menu.page("Clouds");
    page.slider("Threshold", &densityThreshold, 0.0f, 1.0f);
    page.slider("Scale", &scale, 0.0f, 2.0f);
    page.slider("Forward light", &hg, 0.0f, 1.0f);
    page.slider("Absorption", &sigma, 0.0f, 2.0f);
    page.slider("Detail scale", &higherScale, 0.0f, 20.0f, 1);
    page.slider("Weather scale", &weatherScale, 0.0f, 1.0f);
    page.slider("Height", &cloudHeight, 20.0f, 300.0f, 0);
}

void CloudSystem::generateNoise(){
    ComputeShader generator{"shaders/cloud_noise.glsl"};
    generator.use();

    auto createTexture = [](GLenum target, int size){
        GLuint id;
        glGenTextures(1, &id);
        glBindTexture(target, id);
        glTexParameteri(target, GL_TEXTURE_MIN_FILTER, target == GL_TEXTURE_3D ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
        glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(target, GL_TEXTURE_WRAP_R, GL_REPEAT);
        if (target == GL_TEXTURE_3D) glTexStorage3D(target, 6, GL_RGBA8, size, size, size);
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
    glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT | GL_TEXTURE_UPDATE_BARRIER_BIT | GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);

    // smaller versions for the clouds that are far away
    for (GLuint id : {shapeTextureId, detailTextureId}){
        glBindTexture(GL_TEXTURE_3D, id);
        glGenerateMipmap(GL_TEXTURE_3D);
    }
}

GLuint CloudSystem::createTarget(glm::ivec2 size, GLenum format){
    GLuint id;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexStorage2D(GL_TEXTURE_2D, 1, format, size.x, size.y);
    glBindTexture(GL_TEXTURE_2D, 0);
    return id;
}
