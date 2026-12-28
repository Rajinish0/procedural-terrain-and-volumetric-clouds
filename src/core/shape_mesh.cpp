#include "shape_mesh.h"
#include "engine_consts.h"
#include <cstddef>

ShapeMesh::~ShapeMesh(){
    if (!VAO) return;
    glDeleteVertexArrays(1, &VAO);
    glDeleteBuffers(1, &VBO);
}

void ShapeMesh::triangle(V a, V b, V c, V color, float material){
    const V across = glm::cross(b - a, c - a);
    if (glm::length(across) < 1e-12f) return; // nothing to see
    const V n = glm::normalize(across);
    for (V p : {a, b, c}) vertices.push_back({p, n, color, material});
}

void ShapeMesh::quad(V a, V b, V c, V d, V color, float material){
    triangle(a, b, c, color, material);
    triangle(a, c, d, color, material);
}

void ShapeMesh::box(V lo, V hi, V color, float material){
    auto p = [&](int x, int y, int z){ return V(x ? hi.x : lo.x, y ? hi.y : lo.y, z ? hi.z : lo.z); };
    quad(p(0,0,1), p(1,0,1), p(1,1,1), p(0,1,1), color, material);
    quad(p(1,0,0), p(0,0,0), p(0,1,0), p(1,1,0), color, material);
    quad(p(0,0,0), p(0,0,1), p(0,1,1), p(0,1,0), color, material);
    quad(p(1,0,1), p(1,0,0), p(1,1,0), p(1,1,1), color, material);
    quad(p(0,1,1), p(1,1,1), p(1,1,0), p(0,1,0), color, material);
    quad(p(0,0,0), p(1,0,0), p(1,0,1), p(0,0,1), color, material);
}

void ShapeMesh::tube(V a, V b, float r0, float r1, V color, float material, int sides){
    const V axis = glm::normalize(b - a), x = glm::normalize(glm::cross(axis, std::fabs(axis.y) > 0.9f ? X_AXIS : Y_AXIS)), y = glm::cross(axis, x);
    surface(sides, 1, [&](float u, float v){
        const float t = u * glm::two_pi<float>();
        return glm::mix(a, b, v) + (x * std::cos(t) + y * std::sin(t)) * glm::mix(r0, r1, v);
    }, [&](float, float){ return color; }, material);
}

void ShapeMesh::ball(V c, float r, V color, float material){
    surface(10, 7, [&](float u, float v){
        const float t = u * glm::two_pi<float>(), h = (v * 0.98f + 0.01f) * glm::pi<float>();
        return c + r * V(std::sin(h) * std::cos(t), std::cos(h), std::sin(h) * std::sin(t));
    }, [&](float, float){ return color; }, material);
}

void ShapeMesh::ring(V c, V x, V y, float r, float thick, V color, V stripes, float material){
    const V axis = glm::cross(x, y);
    surface(20, 8, [&](float u, float v){
        const float t = u * glm::two_pi<float>(), s = v * glm::two_pi<float>();
        const V out = x * std::cos(t) + y * std::sin(t);
        return c + out * (r + thick * std::cos(s)) + axis * (thick * std::sin(s));
    }, [&](float u, float){ return std::fmod(u * 4.0f, 1.0f) < 0.3f ? stripes : color; }, material);
}

void ShapeMesh::upload(){
    count = (int)vertices.size();
    glGenVertexArrays(1, &VAO);
    glGenBuffers(1, &VBO);
    glBindVertexArray(VAO);
    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STATIC_DRAW);
    const int sizes[] = {3, 3, 3, 1};
    const size_t offsets[] = {offsetof(Vertex, position), offsetof(Vertex, normal), offsetof(Vertex, color), offsetof(Vertex, material)};
    for (int i = 0; i < 4; ++i){
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, sizes[i], GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsets[i]);
    }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    vertices.clear();
    vertices.shrink_to_fit();
}

void ShapeMesh::draw() const{
    glBindVertexArray(VAO);
    glDrawArrays(GL_TRIANGLES, 0, count);
    glBindVertexArray(0);
}
