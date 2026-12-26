#ifndef ENDLESS_TERRAIN_H
#define ENDLESS_TERRAIN_H

#include <vector>
#include "g_types.h"
#include "mesh.h"
#include "funcs.h"
#include "debug.h"
#include "perlin.h"
#include "lighting.h"
#include "camera.h"
#include <thread>
#include <map>
#include <functional>
#include "debug.h"
#include "engine_consts.h"
#include "lrucache.h"
#include <memory>
#include <future>
#include <atomic>



const int SIZE = 241;
const int chunkSize = SIZE - 1;
const int LOD_STEPS[] = {1, 2, 4, 8}; // all divide chunkSize, otherwise a mesh ends before its chunk does
const int LIGHT_SIZE = 61;            // resolution of the horizon map of a chunk
const float VIEW_RADIUS = 9.7f;       // in chunks, a bit more than FAR_VIEW
const int UPLOADS_PER_DRAW = 6;       // limits the hitch when many chunks finish at once
const float SCALE = 100.0f;

// struct ChunkData{
//     FLOAT_VEC heighData;
//     FLOAT_VEC normals;
// };

struct _chunkData{
    VEC4_VEC heights_and_normals;
    // 3 layers of LIGHT_SIZE * LIGHT_SIZE, together SunPath::HORIZONS angles and the openness
    std::vector<glm::u8vec4> horizons;

    _chunkData(VEC4_VEC heights_and_normals)
        :heights_and_normals(heights_and_normals){}

};

_chunkData generateChunkData(int size, glm::vec2 center);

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
    GLuint texture, lightTexture;
    glm::vec2 center;

    // HeightMapWrapper(int size, glm::vec2 center)
    //     :size(size), center(center){
    //     glGenTextures(1, &texture);
    //     requestHeightData(size, center, [this](FLOAT_VEC v){onDataRecv(v);});
    // }

    HeightMapWrapper(int size, glm::vec2 center);
    void makeReady();
    void update();

    bool ready();

    // height + normal on texture unit 1, horizon map on unit 2
    void bind();

    ~HeightMapWrapper();


private:
    bool isReady = false;
    // shared with the worker, so a chunk can be evicted while it is still being generated
    struct Pending{
        _chunkData data{VEC4_VEC()};
        std::atomic<bool> done{false};
    };
    std::shared_ptr<Pending> pending;
    int size;
    float scale;
};

namespace E_T_TYPES{
    using PAIR_MESH_MAP         = std::map<IIPAIR, Mesh*>;
    using PAIR_HEIGHT_MAP       = std::unordered_map<IIPAIR, HeightMapWrapper*, pair_hash>;
    using PAIR_HEIGHT_LRU_CACHE = LRUCache<IIPAIR, std::shared_ptr<HeightMapWrapper>, pair_hash>;
    using MESH_VEC              = std::vector<Mesh>;
}

class EndlessTerrain{

public:
	glm::mat4 proj;

    EndlessTerrain(Camera& player, int size = SIZE, float scale = SCALE);

    const E_T_TYPES::PAIR_HEIGHT_LRU_CACHE &getHistory();

    // ~EndlessTerrain(){
    //     for (auto& [k, v] : history){
    //         delete v;
    //     }
    //     // history.clear();
    // }

    void update();

    // whether everything that was needed for the last picture was there
    bool isComplete() const { return complete; }

    // lodBias > 0 draws coarser meshes (used for the water reflection)
    void draw(Shader& shader, int lodBias = 0);

private:
    E_T_TYPES::MESH_VEC LODMeshes;
    Camera& player;
    bool complete = false;
    int size, chunkSize; 
    // MeshTypes::PAIR_HEIGHT_MAP history;
    /*
    TO DO:
        use LRUCache with capacity ~ 100 for history
    */
    // E_T_TYPES::PAIR_HEIGHT_MAP history;
    
    // LRUCache<IIPAIR, std::shared_ptr<HeightMapWrapper>, pair_hash> history;
    E_T_TYPES::PAIR_HEIGHT_LRU_CACHE history;
    float scale;
    std::vector<glm::ivec2> offsets; // chunks around the player, nearest first
};

#endif
