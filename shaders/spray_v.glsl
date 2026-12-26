#version 430 core

// drops and mist in the air, see SeaLife::drawSpray

layout (location = 0) in vec4 aDrop; // position, size
layout (location = 1) in float aAlpha;
layout (location = 2) in float aGrowth;
layout (location = 3) in vec3 aVelocity;

uniform mat4 view;
uniform mat4 proj;

out vec2 at;
out vec3 world;
flat out float alpha;
flat out float mist;
flat out float seed;

void main(){
    const vec2 corners[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    at = corners[gl_VertexID];
    vec4 p = view * vec4(aDrop.xyz, 1.0);
    vec2 way = (mat3(view) * aVelocity).xy;
    float fast = length(way);
    vec2 along = fast > 0.01 ? way / fast : vec2(0.0, 1.0);
    // single drops are drawn out along their way
    float stretch = aGrowth > 0.001 ? 1.0 : 1.0 + 0.35 * fast;
    p.xy += (along * at.y * stretch + vec2(along.y, -along.x) * at.x) * aDrop.w;
    world = aDrop.xyz;
    alpha = aAlpha;
    mist = step(0.001, aGrowth);
    seed = float(gl_InstanceID % 61);
    gl_Position = proj * p;
}
