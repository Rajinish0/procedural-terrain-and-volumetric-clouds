#version 430

// Generates the textures of the cloud layer once at startup. Everything here tiles.

layout (local_size_x = 8, local_size_y = 8, local_size_z = 1) in;
layout (rgba8, binding = 0) uniform writeonly image3D volume;
layout (rgba8, binding = 1) uniform writeonly image2D map;

const int SHAPE = 0, DETAIL = 1, WEATHER = 2;
uniform int kind;
uniform int slice;

vec3 hash(ivec3 c, int seed){ // pcg3d by Mark Jarzynski and Marc Olano
    uvec3 v = uvec3(c + seed * 131) * 1664525u + 1013904223u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    v ^= v >> 16u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    return vec3(v & 0xffffu) / 65535.0;
}

ivec3 wrap(ivec3 c, int cells){
    return ((c % cells) + cells) % cells;
}

// 1 at the feature points, 0 far away from them
float worley(vec3 p, int cells, int seed){
    p *= float(cells);
    ivec3 cell = ivec3(floor(p));
    vec3 f = p - vec3(cell);
    float nearest = 1.0;
    for (int z = -1; z <= 1; ++z)
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x){
                ivec3 o = ivec3(x, y, z);
                vec3 d = vec3(o) + hash(wrap(cell + o, cells), seed) - f;
                nearest = min(nearest, dot(d, d));
            }
    return 1.0 - sqrt(nearest);
}

float worleyFbm(vec3 p, int cells, int seed){
    return worley(p, cells, seed) * 0.625 + worley(p, cells * 2, seed + 1) * 0.25 + worley(p, cells * 4, seed + 2) * 0.125;
}

float perlin(vec3 p, int cells, int seed){
    p *= float(cells);
    ivec3 cell = ivec3(floor(p));
    vec3 f = p - vec3(cell);
    vec3 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    float corner[8];
    for (int i = 0; i < 8; ++i){
        ivec3 o = ivec3(i & 1, (i >> 1) & 1, i >> 2);
        corner[i] = dot(normalize(hash(wrap(cell + o, cells), seed) * 2.0 - 1.0001), f - vec3(o));
    }
    return mix(mix(mix(corner[0], corner[1], u.x), mix(corner[2], corner[3], u.x), u.y),
               mix(mix(corner[4], corner[5], u.x), mix(corner[6], corner[7], u.x), u.y), u.z);
}

float perlinFbm(vec3 p, int cells, int octaves, int seed){
    float sum = 0.0, amplitude = 1.0;
    for (int i = 0; i < octaves; ++i){
        sum += perlin(p, cells, seed + i) * amplitude;
        cells *= 2;
        amplitude *= 0.5;
    }
    return clamp(sum * 0.75 + 0.5, 0.0, 1.0);
}

void main(){
    ivec2 px = ivec2(gl_GlobalInvocationID.xy);

    if (kind == WEATHER){
        vec2 uv = (vec2(px) + 0.5) / vec2(imageSize(map));
        float height   = perlinFbm(vec3(uv, 0.5), 5, 3, 40);
        float coverage = perlinFbm(vec3(uv, 0.5), 4, 5, 60);
        imageStore(map, px, vec4(height, coverage, 0.0, 1.0));
        return;
    }

    ivec3 voxel = ivec3(px, slice);
    vec3 p = (vec3(voxel) + 0.5) / vec3(imageSize(volume));

    if (kind == SHAPE){
        // perlin noise connects the round worley cells: big shapes with a cauliflower surface
        float billows = worleyFbm(p, 6, 10);
        float shape = mix(billows, 1.0, perlinFbm(p, 4, 5, 1));
        imageStore(volume, voxel, vec4(shape, worleyFbm(p, 6, 10), worleyFbm(p, 12, 20), worleyFbm(p, 24, 30)));
    }
    else {
        // distance to the feature points: the space between them is what gets carved away
        imageStore(volume, voxel, vec4(1.0 - worley(p, 4, 70), 1.0 - worley(p, 8, 71), 1.0 - worley(p, 16, 72), 1.0));
    }
}
