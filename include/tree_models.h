#ifndef TREE_MODELS_H
#define TREE_MODELS_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <vector>
#include "shader.h"

/*
What a tree looks like. Close to the camera it is made of branches or bunches of leaves, flat pieces
with a picture of the foliage on them. Further away it is a single picture of that same tree. These
pictures are taken once at the beginning, from all sides.
*/
class TreeModels{
public:
    // the first ones are like Forest::Kind
    enum Kind {SPRUCE, BIRCH, BARE_BIRCH, KINDS};
    static constexpr int FOLIAGE = 256;     // pixels
    static constexpr int TURNS = 8, HEIGHTS = 4, PICTURE = 160; // pictures around the tree and from above, pixels of each
    static constexpr float STEP = 25.0f;    // degrees between two heights
    static constexpr float REACH = 1.25f;   // a picture shows that many widths of the crown to each side
    static constexpr float WIDTH[KINDS] = {0.25f, 0.33f, 0.33f}; // of the crown / height, the models are made for that
    enum Material {TRUNK, LEAVES, INSIDE};

    // the crown is about one unit wide in each direction, the tree one unit high
    struct Vertex{
        glm::vec3 position, normal;
        float light;     // how much of it gets there
        glm::vec3 look;  // place in the picture of the foliage, material
    };

    TreeModels() = default;
    ~TreeModels();
    TreeModels(const TreeModels&) = delete;
    TreeModels& operator=(const TreeModels&) = delete;

    void create();
    bool isReady() const { return buffer; }

    // the attributes 0, 1 and 7 of the bound VAO
    void bindAttributes() const;
    // textures and uniforms, the shader has to be in use
    void bind(Shader& shader) const;

    // where they are in the buffer. The place of the pictures comes from the vertex shader
    int getFirst(int kind) const { return first[kind]; }
    int getCount(int kind) const { return count[kind]; }
    int getPictureFirst() const { return pictureFirst; }

    // no OpenGL needed
    static std::vector<Vertex> build(int kind);
    // r: brightness, g: color, a: where there are leaves
    static std::vector<glm::u8vec4> paintFoliage(int kind);

private:
    void createFoliage();
    void takePictures();

    GLuint buffer = 0, VAO = 0, foliage = 0, pictures[2] = {}; // normal; light, brightness, color, trunk
    int first[KINDS] = {}, count[KINDS] = {}, pictureFirst = 0;
};

#endif
