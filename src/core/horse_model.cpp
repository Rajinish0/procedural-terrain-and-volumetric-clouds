#include "horse_model.h"
#include "stb_image.h"
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <iostream>
#include <array>
#include <cmath>
#include <map>

HorseModel::Data HorseModel::load(const std::string& path){
    Data data;
    std::ifstream file(path, std::ios::binary);
    char magic[4] = {};
    uint32_t head[7] = {}; // bones, vertices, indices, then first and count of the horse and of the rider
    file.read(magic, 4);
    file.read(reinterpret_cast<char*>(head), sizeof(head));
    if (!file || std::memcmp(magic, "HRS1", 4) != 0 || head[0] > (uint32_t)MAX_BONES || head[1] > 65536 || head[2] > 1000000){
        std::cerr << "Couldn't load the horse: " << path << std::endl;
        return data;
    }
    for (uint32_t i = 0; i < head[0]; ++i){
        char name[17] = {};
        Bone bone;
        file.read(name, 16);
        file.read(reinterpret_cast<char*>(&bone.parent), 4);
        file.read(reinterpret_cast<char*>(&bone.position), 12);
        bone.name = name;
        data.bones.push_back(bone);
    }
    static_assert(sizeof(Vertex) == 44, "it is stored like that in the file");
    data.vertices.resize(head[1]);
    data.indices.resize(head[2]);
    file.read(reinterpret_cast<char*>(data.vertices.data()), data.vertices.size() * sizeof(Vertex));
    file.read(reinterpret_cast<char*>(data.indices.data()), data.indices.size() * sizeof(uint16_t));
    data.horse = (int)head[4];
    if (!file){
        std::cerr << "The file of the horse is too short: " << path << std::endl;
        return Data{};
    }
    findReins(data);
    return data;
}

std::shared_ptr<const HorseModel::Data> HorseModel::share(const std::string& path){
    static std::map<std::string, std::weak_ptr<const Data>> known;
    std::shared_ptr<const Data> data = known[path].lock();
    if (!data) known[path] = data = std::make_shared<const Data>(load(path));
    return data;
}

// What belongs to the rider but also moves with the head of the horse. It gets to the front of his triangles
void HorseModel::findReins(Data& data){
    data.reins = data.horse;
    int head = -1;
    for (size_t i = 0; i < data.bones.size(); ++i) if (data.bones[i].name == "Head") head = (int)i;
    if (head < 0 || data.horse <= 0) return; // not a horse
    std::vector<char> found(data.vertices.size(), 0);
    for (size_t i = data.horse; i < data.indices.size(); ++i){
        const Vertex& v = data.vertices[data.indices[i]];
        for (int k = 0; k < 4; ++k) if (v.bones[k] == head && v.weights[k] > 0) found[data.indices[i]] = 1;
    }
    // and everything that is connected with them. The corners exist several times, once for every picture and normal
    std::map<std::array<int, 3>, std::vector<uint16_t>> same;
    for (size_t i = data.horse; i < data.indices.size(); ++i){
        const glm::ivec3 c(glm::round(data.vertices[data.indices[i]].position * 1e4f));
        same[{c.x, c.y, c.z}].push_back(data.indices[i]);
    }
    for (bool more = true; more;){
        more = false;
        for (const auto& [place, corners] : same)
            if (std::any_of(corners.begin(), corners.end(), [&](uint16_t c){ return found[c]; }))
                for (uint16_t c : corners) if (!found[c]) found[c] = 1, more = true;
        for (size_t i = data.horse; i + 2 < data.indices.size(); i += 3){
            const uint16_t* t = &data.indices[i];
            if ((found[t[0]] || found[t[1]] || found[t[2]]) && !(found[t[0]] && found[t[1]] && found[t[2]])) found[t[0]] = found[t[1]] = found[t[2]] = 1, more = true;
        }
    }
    std::vector<uint16_t> front, others;
    for (size_t i = data.horse; i + 2 < data.indices.size(); i += 3)
        for (int k = 0; k < 3; ++k) (found[data.indices[i]] ? front : others).push_back(data.indices[i + k]);
    std::copy(others.begin(), others.end(), std::copy(front.begin(), front.end(), data.indices.begin() + data.horse));
    data.reins = data.horse + (int)front.size();
}

std::vector<uint16_t> HorseModel::bare(const Data& data, int detail){
    enum {COAT, HAIR, CLOTHES, EYE};
    std::vector<uint16_t> triangles;
    // all corners in the same small cube become one, then many triangles are nothing any more
    const float cube = detail == 1 ? 0.05f : 0.12f;
    std::map<std::array<int, 6>, uint16_t> corners;
    auto corner = [&](uint16_t i){
        if (detail <= 0) return i;
        const Vertex& v = data.vertices[i];
        const glm::ivec3 c(glm::floor(v.position / cube));
        const glm::ivec2 u(glm::floor(v.uv * (detail == 1 ? 4.0f : 2.0f))); // but not from different parts of the picture
        return corners.emplace(std::array<int, 6>{c.x, c.y, c.z, (int)v.layer, u.x, u.y}, i).first->second;
    };
    for (int i = 0; i + 2 < data.horse; i += 3){
        const int layer = (int)(data.vertices[data.indices[i]].layer + 0.5f);
        if ((layer != COAT && layer != HAIR && layer != EYE) || (layer == EYE && detail > 1)) continue;
        const uint16_t a = corner(data.indices[i]), b = corner(data.indices[i + 1]), c = corner(data.indices[i + 2]);
        if (a != b && b != c && c != a) triangles.insert(triangles.end(), {a, b, c});
    }
    return triangles;
}

// all of them have the same size
static GLuint loadLayers(const std::string& directory, const std::vector<std::string>& files, GLenum format){
    GLuint texture;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
    int width = 0, height = 0;
    for (size_t i = 0; i < files.size(); ++i){
        int w, h, channels;
        unsigned char* pixels = stbi_load((directory + "/" + files[i]).c_str(), &w, &h, &channels, 3);
        if (!pixels || (i > 0 && (w != width || h != height))){
            std::cerr << "Couldn't load texture: " << directory << "/" << files[i] << std::endl;
            stbi_image_free(pixels);
            continue;
        }
        if (width == 0){
            width = w;
            height = h;
            // the driver compresses them, that is a sixth of the memory
            glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, format, w, h, (GLsizei)files.size(), 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
        }
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, (GLint)i, w, h, 1, GL_RGB, GL_UNSIGNED_BYTE, pixels);
        stbi_image_free(pixels);
    }
    if (width) glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    return texture;
}

HorseModel::HorseModel(const std::string& directory, const Data& data, const std::vector<std::string>& pictures, const std::vector<std::string>& bumps)
    :horse(data.horse), reins(data.reins), all((int)data.indices.size()){
    glGenVertexArrays(1, &VAO);
    glGenBuffers(2, buffers);
    glBindVertexArray(VAO);
    glBindBuffer(GL_ARRAY_BUFFER, buffers[0]);
    glBufferData(GL_ARRAY_BUFFER, data.vertices.size() * sizeof(Vertex), data.vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers[1]);
    auto attribute = [](int i, int n, size_t offset){
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, n, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offset);
    };
    attribute(0, 3, offsetof(Vertex, position));
    attribute(1, 3, offsetof(Vertex, normal));
    attribute(2, 2, offsetof(Vertex, uv));
    attribute(3, 1, offsetof(Vertex, layer));
    glEnableVertexAttribArray(4);
    glVertexAttribIPointer(4, 4, GL_UNSIGNED_BYTE, sizeof(Vertex), (void*)offsetof(Vertex, bones));
    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), (void*)offsetof(Vertex, weights));
    // only the horse has eyes of its own
    std::vector<uint16_t> indices = data.indices;
    if (std::any_of(data.vertices.begin(), data.vertices.end(), [](const Vertex& v){ return v.layer == 3.0f; }))
        for (int i = 0; i < DETAILS; ++i){
            const std::vector<uint16_t> more = bare(data, i);
            bareFirst[i] = (int)indices.size();
            indices.insert(indices.end(), more.begin(), more.end());
            bareFirst[i + 1] = (int)indices.size();
        }
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(uint16_t), indices.data(), GL_STATIC_DRAW);
    glBindVertexArray(0);

    colors  = loadLayers(directory, pictures, GL_COMPRESSED_SRGB);
    normals = loadLayers(directory, bumps, GL_COMPRESSED_RGB);
}

void HorseModel::bend(const Data& data){
    glBindBuffer(GL_ARRAY_BUFFER, buffers[0]);
    glBufferSubData(GL_ARRAY_BUFFER, 0, data.vertices.size() * sizeof(Vertex), data.vertices.data());
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

HorseModel::~HorseModel(){
    glDeleteVertexArrays(1, &VAO);
    glDeleteBuffers(2, buffers);
    glDeleteTextures(1, &colors);
    glDeleteTextures(1, &normals);
}

void HorseModel::draw(Shader& shader, const glm::mat4& model, const std::vector<glm::mat4>& bones, glm::vec3 hair, Part part) const{
    if (!all || bones.empty()) return;
    shader.setMatrix("model", model);
    glUniformMatrix4fv(shader.getLoc("bones"), (GLsizei)std::min(bones.size(), (size_t)MAX_BONES), GL_FALSE, &bones[0][0][0]);
    shader.setVec3("hairPush", hair);
    shader.setInt("horseColors", 0);
    shader.setInt("horseNormals", 1);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D_ARRAY, normals);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, colors);
    glBindVertexArray(VAO);
    const int from = part >= BARE ? bareFirst[part - BARE] : part == SECOND ? horse : 0,
              to = part >= BARE ? bareFirst[part - BARE + 1] : part == FIRST ? horse : part == REINS ? reins : all;
    glDrawElements(GL_TRIANGLES, to - from, GL_UNSIGNED_SHORT, (void*)(from * sizeof(uint16_t)));
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
}
