#version 430

// One step of the waves around the boat, see include/wake.h

layout (local_size_x = 16, local_size_y = 16, local_size_z = 1) in;
layout (rgba16f, binding = 0) uniform writeonly image2D result; // height, speed upwards, foam

uniform sampler2D state;
uniform vec2 corner;  // of the area, in texels
uniform vec2 shift;   // how far it has moved since the last step
uniform bool start;
uniform float texel;
uniform float dt;
uniform vec2 boat, direction, oldBoat, oldDirection;
uniform float speed;  // of the boat
uniform float engine; // -1..1

const float WAVE_SPEED = 5.0;

vec4 load(ivec2 p){
    p += ivec2(shift);
    if (start || any(lessThan(p, ivec2(0))) || any(greaterThanEqual(p, textureSize(state, 0)))) return vec4(0.0);
    return texelFetch(state, p, 0);
}

// 1 in the middle of the boat, 0 outside
float hull(vec2 p, vec2 middle, vec2 dir){
    p -= middle;
    float along = dot(p, dir), side = dot(p, vec2(-dir.y, dir.x));
    float width = 1.25 * (1.0 - 0.75 * smoothstep(0.5, 3.8, along));
    return smoothstep(1.25, 0.45, length(vec2(along / 3.8, side / width)));
}

float hash(vec2 p){
    vec3 q = fract(p.xyx * vec3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

void main(){
    ivec2 px = ivec2(gl_GlobalInvocationID.xy);
    vec4 here = load(px);
    vec4 around = load(px + ivec2(1, 0)) + load(px - ivec2(1, 0)) + load(px + ivec2(0, 1)) + load(px - ivec2(0, 1));
    float height = here.r, up = here.g, foam = here.b;

    up += (around.r - 4.0 * height) * WAVE_SPEED * WAVE_SPEED / (texel * texel) * dt;
    up += (around.g - 4.0 * up) * 0.03; // no ripples as small as a texel
    up *= exp(-0.35 * dt);
    height = (height + up * dt) * exp(-0.12 * dt);
    foam = mix(foam, around.b * 0.25, 0.020) * exp(-0.28 * dt);

    vec2 p = (corner + vec2(px) + 0.5) * texel;
    float now = hull(p, boat, direction), before = hull(p, oldBoat, oldDirection);
    height += 0.50 * (now - before);

    // the propeller stirs up the water, and the bow breaks it at higher speed
    vec2 q = p - boat;
    float along = dot(q, direction), side = dot(q, vec2(-direction.y, direction.x));
    float noise = 0.4 + 1.2 * hash(corner + vec2(px) + fract(boat * 7.31) * 61.0);
    float stern = exp(-pow((along + 4.0) / 0.9, 2.0) - pow(side / 0.95, 2.0));
    foam += noise * stern * (1.6 * abs(engine) + 0.35 * abs(speed)) * dt;
    float edge = exp(-pow((abs(side) - 1.25 * (1.0 - 0.75 * smoothstep(0.3, 3.6, along))) / 0.40, 2.0)) * smoothstep(4.0, 3.0, along) * smoothstep(-4.0, -1.0, along);
    foam += noise * edge * 3.0 * smoothstep(4.0, 14.0, speed) * dt;

    // waves leave the area instead of coming back from its edge
    vec2 border = min(vec2(px), vec2(textureSize(state, 0) - 1 - px));
    float inside = smoothstep(0.0, 24.0, min(border.x, border.y));
    up *= mix(0.90, 1.0, inside);
    height *= mix(0.95, 1.0, inside);
    imageStore(result, px, vec4(clamp(height, -1.0, 1.0), clamp(up, -8.0, 8.0), min(foam, 1.4), 0.0));
}
