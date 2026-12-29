#include "mountain_shade.h"
#include <algorithm>
#include <cmath>

// only the cells that were not there before are new
void MountainShade::moveTo(glm::ivec2 first){
    if (first == this->first) return;
    std::vector<float> moved(SIZE * SIZE);
    const glm::ivec2 way = first - this->first;
    for (int i = 0; i < SIZE; ++i)
        for (int j = 0; j < SIZE; ++j){
            const glm::ivec2 old = glm::ivec2(j, i) + way;
            const bool known = !heights.empty() && old.x >= 0 && old.y >= 0 && old.x < SIZE && old.y < SIZE;
            moved[i * SIZE + j] = known ? heights[old.y * SIZE + old.x] : ground(glm::vec2(first + glm::ivec2(j, i)) * CELL);
        }
    heights = std::move(moved);
    this->first = first;
}

/*
From one row of cells to the next, away from the light: the shadow there starts at the ground or
at the shadow of the row before, whatever is higher, and sinks as steeply as the light falls.
*/
void MountainShade::update(glm::vec2 middle, glm::vec3 toLight){
    moveTo(glm::ivec2(glm::floor(middle / CELL)) - SIZE / 2);
    shade.assign(SIZE * SIZE, NOWHERE);

    glm::vec2 way(toLight.x, toLight.z);
    if (glm::length(way) < 1e-4f) return; // straight above
    const float slope = std::max(toLight.y, 0.05f) / glm::length(way);

    // one step is one row (or one column), and in between two cells of it
    const int main = std::abs(way.x) > std::abs(way.y) ? 0 : 1;
    const float aside = way[1 - main] / std::abs(way[main]);
    const int towards = way[main] > 0.0f ? 1 : -1;
    const float fall = slope * CELL * std::sqrt(1.0f + aside * aside);

    auto index = [&](int row, int cell){ return main == 0 ? cell * SIZE + row : row * SIZE + cell; };
    for (int n = 1; n < SIZE; ++n){
        const int row = towards > 0 ? SIZE - 1 - n : n, before = row + towards;
        for (int cell = 0; cell < SIZE; ++cell){
            const float at = (float)cell + aside;
            const int a = (int)std::floor(at);
            auto top = [&](int c){
                c = std::clamp(c, 0, SIZE - 1);
                return std::max(heights[index(before, c)], shade[index(before, c)]);
            };
            shade[index(row, cell)] = std::max(glm::mix(top(a), top(a + 1), at - (float)a) - fall, NOWHERE);
        }
    }
}

float MountainShade::heightAt(glm::vec2 p) const{
    if (shade.empty()) return NOWHERE;
    const glm::vec2 q = glm::clamp(p / CELL - glm::vec2(first), glm::vec2(0.0f), glm::vec2(SIZE - 1.001f));
    const int j = (int)q.x, i = (int)q.y;
    const float* s = &shade[i * SIZE + j];
    return glm::mix(glm::mix(s[0], s[1], q.x - j), glm::mix(s[SIZE], s[SIZE + 1], q.x - j), q.y - i);
}

float MountainShade::lightAt(glm::vec3 p) const{
    return glm::smoothstep(-12.0f, 22.0f, p.y - heightAt({p.x, p.z}));
}

GLuint MountainShade::getTexture(){
    if (!texture){
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_R16F, SIZE, SIZE);
    }
    glBindTexture(GL_TEXTURE_2D, texture);
    if (!shade.empty()) glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, SIZE, SIZE, GL_RED, GL_FLOAT, shade.data());
    return texture;
}
