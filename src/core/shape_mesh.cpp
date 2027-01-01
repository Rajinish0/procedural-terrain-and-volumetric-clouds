#include "shape_mesh.h"
#include "engine_consts.h"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>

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

bool ShapeMesh::read(const std::string& path, const char* magic, const std::vector<ShapeMesh*>& meshes){
    std::ifstream file(path, std::ios::binary);
    char word[4] = {};
    std::uint32_t count = 0;
    file.read(word, 4);
    file.read((char*)&count, 4);
    if (!file || std::memcmp(word, magic, 4) != 0 || count == 0 || count > 256) return false;
    std::vector<glm::vec4> materials(count);
    file.read((char*)materials.data(), count * sizeof(glm::vec4));
    for (ShapeMesh* mesh : meshes){
        file.read((char*)&count, 4);
        if (!file || count > 1000000) return false;
        struct Corner{ std::int16_t p[3]; std::int8_t n[3]; std::uint8_t material; };
        static_assert(sizeof(Corner) == 10);
        std::vector<Corner> corners(count);
        file.read((char*)corners.data(), count * sizeof(Corner));
        if (!file) return false;
        for (const Corner& c : corners){
            if (c.material >= materials.size()) return false;
            const glm::vec4& m = materials[c.material];
            mesh->add({V(c.p[0], c.p[1], c.p[2]) / 8192.0f, glm::normalize(V(c.n[0], c.n[1], c.n[2]) + V(0.0f, 1e-4f, 0.0f)), V(m), m.w});
        }
    }
    return true;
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
