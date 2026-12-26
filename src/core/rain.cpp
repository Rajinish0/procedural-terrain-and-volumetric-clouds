#include "rain.h"
#include <cmath>

Rain::Rain(){
    glGenVertexArrays(1, &vao);
}

Rain::~Rain(){
    glDeleteVertexArrays(1, &vao);
}

void Rain::update(float dt, float time, glm::vec3 drift){
    // gusts, from the same side as the clouds and the waves
    const float gust = 1.0f + 0.45f * std::sin(time * 0.41f) + 0.30f * std::sin(time * 0.97f + 1.0f);
    velocity = {1.1f * gust, -5.5f, -0.8f * gust}; // slower than real rain, that looks calmer
    velocity += drift;
    fallen += velocity * dt;
    fallen.x = std::fmod(fallen.x, 60.0f); // both boxes in rain_v.glsl fit into that
    fallen.z = std::fmod(fallen.z, 60.0f);
    frameTime += (dt - frameTime) * 0.2f;
}

void Rain::setLighting(const Lighting& lighting){
    amount = lighting.rain;
    for (Shader* s : {&dropShader, &splashShader}){
        s->use();
        lighting.apply(*s);
    }
}

void Rain::draw(Camera& camera, glm::vec3 cameraVelocity, GLuint depthTexture, float fade){
    if (amount <= 0.0f) return;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, depthTexture);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(vao);

    for (Shader* s : {&dropShader, &splashShader}){
        s->use();
        s->setMatrix("view", camera.getView());
        s->setMatrix("proj", camera.getProj());
        s->setVec3("camPos", camera.position);
        s->setFloat("pixelSize", camera.getPixelSize());
        s->setFloat("fade", fade);
        s->setInt("depthTexture", 0);
        s->setFloat("amount", s == &dropShader ? 0.90f : 0.34f);
        s->setBool("splashes", s == &splashShader);
    }

    dropShader.use();
    dropShader.setVec3("camVel", cameraVelocity);
    dropShader.setVec3("fall", velocity);
    dropShader.setVec3("fallen", fallen);
    dropShader.setFloat("shutter", glm::clamp(frameTime, 0.016f, 0.045f));
    glDrawArrays(GL_TRIANGLES, 0, 6 * (int)(24000 * amount));

    splashShader.use();
    splashShader.setMatrix("invViewProj", glm::inverse(camera.getProj() * camera.getView()));
    splashShader.setInt("count", 7000);
    glDrawArrays(GL_TRIANGLES, 0, 6 * (int)(5000 * amount));

    glBindVertexArray(0);
    glEnable(GL_DEPTH_TEST);
}
