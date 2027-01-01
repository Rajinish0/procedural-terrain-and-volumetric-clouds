#ifndef SHAPE_MESH_H
#define SHAPE_MESH_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

/*
Builds the models of the boats, the trains and the animals in the sea from simple shapes.
Boats: right is +x, up +y, the bow looks to -z and the waterline is at y = 0. What the "color"
means depends on the material, see boat_f.glsl. Animals: see SeaLife::createMeshes.
*/
class ShapeMesh{
public:
    enum Material {PAINT, GLASS, LAMP, WOOD, FLAG, HULL, DECK, RUBBER, TRIM, SAIL}; // TRIM gets the color of the boat
    struct Vertex{ glm::vec3 position, normal, color; float material; };
    using V = glm::vec3;

    ShapeMesh() = default;
    ~ShapeMesh();
    ShapeMesh(const ShapeMesh&) = delete;
    ShapeMesh& operator=(const ShapeMesh&) = delete;

    void add(const Vertex& v) { vertices.push_back(v); }
    void triangle(V a, V b, V c, V color, float material);
    void quad(V a, V b, V c, V d, V color, float material);
    void box(V lo, V hi, V color, float material);
    void tube(V a, V b, float r0, float r1, V color, float material, int sides = 8);
    void ball(V center, float r, V color, float material);
    void ring(V center, V x, V y, float r, float thick, V color, V stripes, float material);

    // a smooth surface over a grid. at(u, v) with both from 0 to 1
    template <typename At, typename ColorAt>
    void surface(int nu, int nv, At at, ColorAt colorAt, float material){
        auto vertex = [&](int i, int j){
            const float u = (float)i / nu, v = (float)j / nv, e = 1e-3f;
            const V a = at(std::min(u + e, 1.0f), v) - at(std::max(u - e, 0.0f), v), b = at(u, std::min(v + e, 1.0f)) - at(u, std::max(v - e, 0.0f));
            V n = glm::cross(a, b);
            n = glm::length(n) > 1e-12f ? glm::normalize(n) : V(0.0f, 1.0f, 0.0f);
            return Vertex{at(u, v), n, colorAt(u, v), material};
        };
        for (int i = 0; i < nu; ++i)
            for (int j = 0; j < nv; ++j)
                for (auto [x, y] : {std::pair(0, 0), {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}})
                    vertices.push_back(vertex(i + x, j + y));
    }

    // Reads several of them from one file: the magic word, the number of materials and for each a color and the
    // material. Then every mesh: the number of corners, and for each its position (three shorts, 1/8192 m), normal
    // (three signed bytes) and material (one byte), three make a triangle. False when that isn't possible
    static bool read(const std::string& path, const char* magic, const std::vector<ShapeMesh*>& meshes);

    void upload(); // when everything has been added
    bool isReady() const { return VAO != 0; }
    const std::vector<Vertex>& getVertices() const { return vertices; } // empty after upload
    std::vector<Vertex>& getVertices() { return vertices; }
    void draw() const;

private:
    std::vector<Vertex> vertices;
    GLuint VAO = 0, VBO = 0;
    int count = 0;
};

#endif
