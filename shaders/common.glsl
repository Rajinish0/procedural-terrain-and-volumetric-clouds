// One sun, one sky and one haze for everything in the scene. All colors are linear HDR,
// composite.glsl does the tone mapping.

// They change between day and night, see include/lighting.h

uniform vec3 sunDirection;   // towards the light that casts shadows, at night that is the moon
uniform vec3 sunColor;
uniform float lightStrength; // 0 at the horizon, where the light changes between sun and moon
uniform vec3 skyAmbient;
uniform vec3 skyZenith;
uniform vec3 skyHorizon;
uniform vec3 sunGlow;
uniform vec3 moonGlow;
uniform vec3 twilight;
uniform vec3 sunPosition;    // the moon is on the opposite side
uniform float night;     // 0..1

// landing light of the airplane
uniform vec3 beamPos;
uniform vec3 beamDir;
uniform float beamStrength;

float saturate(float v){ return clamp(v, 0.0, 1.0); }

float remap(float v, float lo, float hi, float newLo, float newHi){
    return newLo + (v - lo) * (newHi - newLo) / (hi - lo);
}

vec3 skyColor(vec3 dir){
    float up = max(dir.y, 0.0);
    vec3 col = mix(skyHorizon, skyZenith, 1.0 - exp(-up * 3.2));

    // after sunset the horizon still glows where the sun went down
    float side = dot(dir.xz, sunPosition.xz) / (length(dir.xz) * length(sunPosition.xz) + 1e-4) * 0.5 + 0.5;
    col += twilight * side * side * side * exp(-up * 5.0);

    float s = max(dot(dir, sunPosition), 0.0);
    float m = max(-dot(dir, sunPosition), 0.0);
    col += sunGlow  * (0.24 * pow(s, 6.0) * exp(-up * 1.8) + 0.45 * pow(s, 60.0));
    col += moonGlow * (0.24 * pow(m, 6.0) * exp(-up * 1.8) + 0.45 * pow(m, 60.0));
    return col;
}

// the color distant things fade to: the sky just above the horizon in that direction
vec3 hazeColor(vec3 dir){
    return skyColor(normalize(vec3(dir.x, max(dir.y, 0.02), dir.z)));
}

float hazeAmount(float dist, float far){
    float haze = 1.0 - exp(-pow(dist * 0.00140, 1.6));
    return max(haze, smoothstep(far * 0.72, far * 0.97, dist)); // hides the end of the terrain
}

// for colors that were picked for the day and don't depend on the light otherwise
vec3 dimAtNight(vec3 col){
    return col * skyAmbient / vec3(0.27, 0.39, 0.60);
}

vec3 beamLight(vec3 p, vec3 n){
    if (beamStrength <= 0.0) return vec3(0.0);
    vec3 L = beamPos - p;
    float d = length(L);
    L /= d;
    float cone = smoothstep(0.970, 0.997, dot(-L, beamDir));
    return vec3(1.0, 0.92, 0.76) * beamStrength * cone * max(dot(n, L), 0.0) / (1.0 + d * d / 1600.0);
}
