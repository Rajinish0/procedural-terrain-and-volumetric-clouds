#include "water_surface.h"
#include "engine_consts.h"

WaterSurface::WaterSurface(Shader& shader, float height, GLuint noise)
    :shader(shader), height(height), noiseTexture(noise),
     normalMap("textures/normal_map.png", Texture::DIFFUSE, GL_REPEAT, GL_REPEAT)
    {
        createMesh();
        // alpha 0 marks "nothing but sky" for the water shader
        reflection.setClearColor(glm::vec4(0.0f));

        shader.use();
        shader.setInt("reflectionMap", 0);
        shader.setInt("refractionMap", 1);
        shader.setInt("noiseMap", 2);
        shader.setInt("normalMap", 3);
        shader.setInt("depthMap", 4);
        shader.setFloat("near", REngine::NEAR_VIEW);
        shader.setFloat("far", REngine::FAR_VIEW);
        shader.setFloat("waterHeight", height);
    }

WaterSurface::~WaterSurface(){
    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(2, buffers);
}

// Fine triangles around the camera for the waves, and coarse ones up to the horizon
void WaterSurface::createMesh(){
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
    indexCount = (int)indices.size();
    glGenVertexArrays(1, &vao);
    glGenBuffers(2, buffers);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, buffers[0]);
    glBufferData(GL_ARRAY_BUFFER, points.size() * sizeof(glm::vec2), points.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers[1]);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(glm::vec2), nullptr);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void WaterSurface::update(float dt){
    moveFac += 0.015f * dt;
    moveFac -= (int)moveFac;
}

void WaterSurface::drawReflection(Camera& camera, const FrameBuffer& scene, const std::function<void()>& drawScene){
    if (!visible || camera.position.y <= height) return;
    reflection.resize(scene.getWidth(), scene.getHeight());
    const glm::vec3 position = camera.position;
    const float pitch = camera.pitch;
    camera.position.y = 2.0f * height - position.y;
    camera.pitch = -pitch;
    camera.updateDirection();

    glEnable(GL_CLIP_DISTANCE0);
    reflection.Bind();
    drawScene();
    reflection.unBind();
    glDisable(GL_CLIP_DISTANCE0);

    camera.position = position;
    camera.pitch = pitch;
    camera.updateDirection();
}

void WaterSurface::draw(Camera& camera, const FrameBuffer& scene, float time){
    if (!visible) return;
    // what is below the surface has just been drawn, no need for a separate pass
    refraction.resize(scene.getWidth(), scene.getHeight());
    scene.copyTo(refraction);

    shader.use();
    shader.setMatrix("view", camera.getView());
    shader.setMatrix("proj", camera.getProj());
    shader.setVec3("camPos", camera.position);
    shader.setFloat("time", time);
    shader.setFloat("moveFac", moveFac);
    wake.bind(shader, 5);

    const GLuint textures[] = {reflection.textureId, refraction.textureId, noiseTexture,
                               normalMap.id, refraction.depthTextureId};
    for (int i = 0; i < 5; ++i){
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, textures[i]);
    }

    // the shader blends with the refraction itself
    glDisable(GL_BLEND);
    glBindVertexArray(vao);
    glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
    glEnable(GL_BLEND);
}
