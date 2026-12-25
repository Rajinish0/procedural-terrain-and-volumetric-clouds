#include "dynamic_system.h"

DynamicSystem::DynamicSystem(Camera& camera, Shader& shader, Shader& normalShader, Shader& airplaneShader,
    Shader& waterShader, Airplane& airplane, float maxHeight, 
    float waterHeight, glm::vec3 sunDirection)
        :camera(camera), shader(shader), normalShader(normalShader), airplaneShader(airplaneShader),
        waterShader(waterShader), airplane(airplane), terrain(camera), waterHeight(waterHeight), 
        moveFac(0.0f), noiseTexture(funcs::genNoiseTexture()),
        normalMap("textures/normal_map.png", Texture::DIFFUSE, GL_REPEAT, GL_REPEAT)
        {
            // alpha 0 marks "nothing but sky" for the water shader
            reflection.setClearColor(glm::vec4(0.0f));

            shader.use();
            shader.setFloat("maxHeight", maxHeight);
            shader.setFloat("waterHeight", waterHeight);
            shader.setVec3("sunDirection", sunDirection);
            shader.setInt("noiseMap", 3);

            airplaneShader.use();
            airplaneShader.setVec3("sunDirection", sunDirection);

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
            waterShader.setVec3("sunDirection", sunDirection);
        }

void DynamicSystem::update(float dt){
        airplane.update(dt);
        moveFac += moveVel * dt;
        moveFac -= (int)moveFac;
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
    terrain.draw(shader, 1);
    shader.setBool("haze", false);

    airplaneShader.use();
    airplaneShader.setMatrix("view", camera.getView());
    airplaneShader.setVec4("planeNorm", abovewater);
    airplane.draw(airplaneShader);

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
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, noiseTexture);
    terrain.draw(shader);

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

    fbo.unBind();
}

void DynamicSystem::addConfigParamsToImgui()
{
    ImGui::Checkbox("Draw Water", &drawWater);
    ImGui::Checkbox("Draw Normals", &drawNormals);
    ImGui::Checkbox("Line Mode", &lineMode);
}