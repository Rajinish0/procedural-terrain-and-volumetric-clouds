#include "grass.h"
#include "villages.h"
#include <algorithm>
#include <cmath>

Grass::~Grass(){
    if (VAO) glDeleteVertexArrays(1, &VAO);
}

float Grass::left(float distance){
    return glm::mix(1.0f, 0.22f, glm::smoothstep(8.0f, 48.0f, distance));
}

void Grass::draw(Shader& shader, EndlessTerrain& terrain, const Camera& camera, const glm::mat4& viewProj,
                 const std::function<glm::vec4(glm::vec2)>& railway){
    static_assert((int)SCALE % (2 * (int)PATCH) == 0, "a patch has to lie in a single chunk");
    if (!enabled || camera.position.y > waterHeight + 48.0f + RADIUS) return;
    if (!VAO) glGenVertexArrays(1, &VAO);
    glBindVertexArray(VAO);
    shader.setFloat("pixelSize", camera.getPixelSize());
    shader.setFloat("waterHeight", waterHeight);

    const glm::vec2 here(camera.position.x, camera.position.z);
    const glm::ivec2 first(glm::floor((here - RADIUS) / SCALE + 0.5f)), last(glm::floor((here + RADIUS) / SCALE + 0.5f));
    for (int y = first.y; y <= last.y; ++y){
        for (int x = first.x; x <= last.x; ++x){
            bool bound = false;
            const glm::vec2 corner((glm::vec2(x, y) - 0.5f) * SCALE);
            const glm::ivec2 lo(glm::max(glm::floor((here - RADIUS - corner) / PATCH), 0.0f));
            const glm::ivec2 hi(glm::min(glm::floor((here + RADIUS - corner) / PATCH), SCALE / PATCH - 1.0f));
            for (int i = lo.y; i <= hi.y; ++i){
                for (int j = lo.x; j <= hi.x; ++j){
                    const glm::vec2 a = corner + glm::vec2(j, i) * PATCH;
                    const float ground = Village::height(a + 0.5f * PATCH, 5), rise = 9.0f;
                    if (ground + rise < waterHeight + 0.8f || ground - rise > waterHeight + 62.0f) continue;
                    const glm::vec3 low(a.x, ground - rise, a.y), high(a.x + PATCH, ground + rise, a.y + PATCH);
                    const float distance = glm::distance(camera.position, glm::clamp(camera.position, low, high));
                    if (distance > RADIUS || !boxInFrustum(viewProj, low, high)) continue;
                    if (!bound && !terrain.bindChunk(shader, {x, y})) goto next; // it comes in one of the next frames
                    bound = true;

                    const bool bent = distance < BLADES_UNTIL;
                    const int blades = 6, vertices = bent ? 9 : 3;
                    shader.setVec2("corner", a);
                    shader.setVec4("track", railway(a + 0.5f * PATCH));
                    shader.setInt("vertices", vertices);
                    shader.setBool("flowers", false);
                    shader.setFloat("total", (float)TUFTS);
                    glDrawArraysInstanced(GL_TRIANGLES, 0, blades * vertices, (int)std::ceil(TUFTS * left(distance)));
                    shader.setBool("flowers", true);
                    shader.setFloat("total", (float)FLOWERS);
                    glDrawArraysInstanced(GL_TRIANGLES, 0, 9, FLOWERS);
                }
            }
            next:;
        }
    }
    glBindVertexArray(0);
}
