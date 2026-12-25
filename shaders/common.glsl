// One sun, one sky and one haze for everything in the scene. All colors are linear HDR,
// composite.glsl does the tone mapping.

const vec3 SUN_COLOR   = vec3(3.60, 2.85, 2.05);
const vec3 SKY_AMBIENT = vec3(0.27, 0.39, 0.60);
const vec3 SKY_ZENITH  = vec3(0.060, 0.17, 0.43);
const vec3 SKY_HORIZON = vec3(0.50, 0.63, 0.78);
const vec3 SUN_GLOW    = vec3(1.00, 0.62, 0.32);

float saturate(float v){ return clamp(v, 0.0, 1.0); }

float remap(float v, float lo, float hi, float newLo, float newHi){
    return newLo + (v - lo) * (newHi - newLo) / (hi - lo);
}

vec3 skyColor(vec3 dir, vec3 sunDir){
    float up = max(dir.y, 0.0);
    float s = max(dot(dir, sunDir), 0.0);
    vec3 col = mix(SKY_HORIZON, SKY_ZENITH, 1.0 - exp(-up * 3.2));
    col += SUN_GLOW * (0.24 * pow(s, 6.0) * exp(-up * 1.8) + 0.45 * pow(s, 60.0));
    return col;
}

// the color distant things fade to: the sky just above the horizon in that direction
vec3 hazeColor(vec3 dir, vec3 sunDir){
    return skyColor(normalize(vec3(dir.x, max(dir.y, 0.02), dir.z)), sunDir);
}

float hazeAmount(float dist, float far){
    float haze = 1.0 - exp(-pow(dist * 0.00140, 1.6));
    return max(haze, smoothstep(far * 0.72, far * 0.97, dist)); // hides the end of the terrain
}
