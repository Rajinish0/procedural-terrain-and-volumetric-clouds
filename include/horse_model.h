#ifndef HORSE_MODEL_H
#define HORSE_MODEL_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "shader.h"

/*
The horse with its saddle and its rider, a mesh that bends with the bones of HorsePose. The gaucho on
foot is drawn with it too, see GauchoPose.
See models/horse/Read-Me.txt for where it comes from.
*/
class HorseModel{
public:
    static constexpr int MAX_BONES = 56; // see horse_v.glsl

    struct Bone{
        std::string name;
        int parent;         // -1 for the first ones
        glm::vec3 position; // of the joint while it stands still. It looks towards -z, the ground is at 0
    };
    struct Vertex{
        glm::vec3 position, normal;
        glm::vec2 uv;
        glm::u8vec4 bones, weights;
        float layer; // coat, hair, saddle and clothes, eyes, metal, and four of the people. See horse_f.glsl
    };
    struct Data{
        std::vector<Bone> bones;
        std::vector<Vertex> vertices;
        std::vector<uint16_t> indices;
        int horse = 0; // that many indices belong to the first part: the horse, the others to the rider
        int reins = 0; // the rider begins with them, they end with this index
    };

    // no OpenGL needed. Empty when there is no such file
    static Data load(const std::string& path);

    // Several horses share what they have read. No OpenGL needed
    static std::shared_ptr<const Data> share(const std::string& path);

    // The triangles of a horse without its saddle and its bridle. detail: 0 all of them, 1 and 2 are simpler,
    // for further away. Empty for the people. No OpenGL needed
    static std::vector<uint16_t> bare(const Data& data, int detail);
    static constexpr int DETAILS = 3;

    // one picture for every layer, a mesh with only one of them uses it for all layers
    HorseModel(const std::string& directory, const Data& data,
               const std::vector<std::string>& pictures = {"coat.jpg", "hair.jpg", "rider.jpg"},
               const std::vector<std::string>& bumps = {"coat_normal.jpg"});
    ~HorseModel();
    // other places for the same corners
    void bend(const Data& data);
    HorseModel(const HorseModel&) = delete;
    HorseModel& operator=(const HorseModel&) = delete;

    // the shader has to be in use, with its matrices set. bones: see HorsePose::getMatrices,
    // hair: how far the tips of the mane and the tail are away from where they hang, in the model
    // FIRST: without the rider. The people have a simpler model for further away as their SECOND part
    // REINS: the horse and its reins, somebody else holds them. BARE and the next ones: see bare()
    enum Part {ALL, FIRST, SECOND, REINS, BARE, BARE_FAR, BARE_FURTHEST};
    void draw(Shader& shader, const glm::mat4& model, const std::vector<glm::mat4>& bones, glm::vec3 hair, Part part) const;

private:
    static void findReins(Data& data);

    GLuint VAO = 0, buffers[2] = {}, colors = 0, normals = 0;
    int horse = 0, reins = 0, all = 0;
    int bareFirst[DETAILS + 1] = {}; // where these triangles begin
};

#endif
