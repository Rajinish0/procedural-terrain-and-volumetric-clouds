#version 430 core

// drops and mist in the air, see SeaLife::drawSpray

layout (location = 0) in vec4 aDrop; // position, size
layout (location = 1) in float aAlpha;
layout (location = 2) in float aTime;     // 0..1, how much of its life is over
layout (location = 3) in vec3 aVelocity;
layout (location = 4) in vec2 aWaterSeed; // SeaLife::Water, seed

uniform mat4 view;
uniform mat4 proj;
uniform vec3 cameraVelocity;

out vec2 at;
out vec3 world;
flat out float alpha;
flat out float water;
flat out float seed;
flat out float time;
flat out vec3 toCamera; // seen from the camera

void main(){
    const vec2 corners[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    at = corners[gl_VertexID];
    vec4 p = view * vec4(aDrop.xyz, 1.0);
    // drops are drawn out like in a photo, that depends on how fast they pass the camera
    vec2 way = (mat3(view) * (aVelocity - (aWaterSeed.x < 0.5 ? cameraVelocity : vec3(0.0)))).xy;
    float fast = length(way);
    vec2 along = fast > 0.01 ? way / fast : vec2(0.0, 1.0);
    water = aWaterSeed.x;
    seed = aWaterSeed.y;
    time = aTime;
    alpha = aAlpha * smoothstep(0.4, 1.6, -p.z);
    vec2 size = vec2(aDrop.w);
    if (water < 0.5){
        float least = -p.z * 0.0011; // about a pixel, smaller ones would flicker
        size.x = max(size.x, least);
        alpha *= aDrop.w / size.x;
        size.y = size.x + 0.0045 * fast;
    }
    else if (water > 1.5 && water < 3.5) size.y *= 1.35;
    vec3 corner = vec3(along * at.y * size.y + vec2(along.y, -along.x) * at.x * size.x, 0.0);
    p.xyz += corner;
    world = aDrop.xyz + transpose(mat3(view)) * corner;
    toCamera = transpose(mat3(view)) * normalize(-p.xyz);
    gl_Position = proj * p;
}
