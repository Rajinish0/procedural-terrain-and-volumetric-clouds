#ifndef ENDLESS_TERRAIN_H
#define ENDLESS_TERRAIN_H

#include <vector>
#include "g_types.h"
#include "mesh.h"
#include "funcs.h"
#include "perlin.h"
#include "lighting.h"
#include "camera.h"
#include <functional>
#include "engine_consts.h"
#include "lrucache.h"
#include <memory>
#include <future>
#include <atomic>



const int SIZE = 241;
const int chunkSize = SIZE - 1;
const int LOD_STEPS[] = {1, 2, 4, 8}; // all divide chunkSize, otherwise a mesh ends before its chunk does
const float LOD_DISTANCES[] = {66.0f, 170.0f, 420.0f}; // a coarser mesh begins there. The grass needs the finest one
const int LIGHT_SIZE = 61;            // resolution of the horizon map of a chunk
const float VIEW_RADIUS = 9.7f;       // in chunks, a bit more than FAR_VIEW
const float DETAIL_DISTANCE = 3.0f;   // in chunks, see terrain.glsl
const int CACHED_CHUNKS = 330;        // a circle with VIEW_RADIUS has 295, so none is needed twice
const int UPLOADS_PER_DRAW = 6;       // limits the hitch when many chunks finish at once
const float SCALE = 100.0f;

struct _chunkData{
    VEC4_VEC heights_and_normals;
    // 3 layers of LIGHT_SIZE * LIGHT_SIZE, together SunPath::HORIZONS angles and the openness
    std::vector<glm::u8vec4> horizons;

    _chunkData(VEC4_VEC heights_and_normals)
        :heights_and_normals(heights_and_normals){}

};

_chunkData generateChunkData(int size, glm::vec2 center);

// The same as the graphics card stores it, every number in 16 bits. 128 units of height are
// precise to 0.004 this way
struct PackedChunk{
    std::vector<glm::int16>  heights; // 1 is MAX_TERRAIN_HEIGHT
    std::vector<glm::u16vec2> normals; // x and z * 0.5 + 0.5. They always point up, so y follows from that
    std::vector<glm::u8vec4> horizons;

    explicit PackedChunk(_chunkData&& data);
    PackedChunk() = default;
};

// true unless the box is completely outside of one of the frustum planes
bool boxInFrustum(const glm::mat4& viewProj, glm::vec3 lo, glm::vec3 hi);

struct pair_hash {
    template <typename T1, typename T2>
    std::size_t operator()(const std::pair<T1, T2>& p) const {
        return std::hash<T1>{}(p.first) ^ (std::hash<T2>{}(p.second) << 1);
    }
};

class HeightMapWrapper{

public:
    GLuint heightTexture, normalTexture, lightTexture;
    glm::vec2 center;

    HeightMapWrapper(int size, glm::vec2 center);
    void makeReady();
    void update();

    bool ready();

    // heights on texture unit 1, horizon map on unit 2, normals on unit 9
    void bind();

    ~HeightMapWrapper();


private:
    bool isReady = false;
    // shared with the worker, so a chunk can be evicted while it is still being generated
    struct Pending{
        PackedChunk data;
        std::atomic<bool> done{false};
    };
    std::shared_ptr<Pending> pending;
    int size;
    float scale;
};

namespace E_T_TYPES{
    using PAIR_HEIGHT_LRU_CACHE = LRUCache<IIPAIR, std::shared_ptr<HeightMapWrapper>, pair_hash>;
    using MESH_VEC              = std::vector<Mesh>;
}

class EndlessTerrain{

public:
    EndlessTerrain(Camera& player, int size = SIZE, float scale = SCALE);

    const E_T_TYPES::PAIR_HEIGHT_LRU_CACHE &getHistory();

    // whether everything that was needed for the last picture was there
    bool isComplete() const { return complete; }

    // Beyond DETAIL_DISTANCE another shader can take over. lodBias > 0 draws coarser meshes (used for
    // the water reflection)
    // special: for the chunk with that center, a third shader that is in use already, or nullptr
    void draw(Shader& shader, Shader& farShader, int lodBias = 0, const std::function<Shader*(glm::vec2)>& special = nullptr);
    void draw(Shader& shader, int lodBias = 0) { draw(shader, shader, lodBias); }

    // The textures of the chunk with that center / SCALE. The shader has to be in use, false when
    // it isn't ready
    bool bindChunk(Shader& shader, glm::ivec2 chunk);

private:
    E_T_TYPES::MESH_VEC LODMeshes;
    Camera& player;
    bool complete = false;
    int size, chunkSize; 
    E_T_TYPES::PAIR_HEIGHT_LRU_CACHE history;
    float scale;
    std::vector<glm::ivec2> offsets; // chunks around the player, nearest first
};

#endif
