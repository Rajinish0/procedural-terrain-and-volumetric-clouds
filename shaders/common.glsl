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

// The sun does not shine into the haze behind a mountain, see Lighting::shadeAmount
uniform float shadeAmount;
uniform float sunAtCamera = 1.0; // 0 in the shade of a mountain .. 1

// landing light of the airplane
uniform vec3 beamPos;
uniform vec3 beamDir;
uniform float beamStrength;

// fog that lies on the water, see Lighting::fog
uniform float fog;
uniform float fogBottom;

// bad weather, see Lighting::addStorm
uniform float storm;     // 0..1
uniform float rain;      // 0..1
uniform float wet;       // 0..1, everything outside
uniform float flash;     // brightness of the lightning
uniform float winter;    // 0 summer .. 1 everything is white
uniform float snowfall;  // 0..1, instead of the rain when it is cold
uniform vec3 strikePos;
const vec3 FLASH_COLOR = vec3(0.72, 0.80, 1.0);

// a signal flare, black when there is none
uniform vec3 flarePos;
uniform vec3 flareColor;

float saturate(float v){ return clamp(v, 0.0, 1.0); }

float remap(float v, float lo, float hi, float newLo, float newHi){
    return newLo + (v - lo) * (newHi - newLo) / (hi - lo);
}

// lit: how much sun reaches the air there, 1 for the sky itself
vec3 skyColor(vec3 dir, float lit){
    float up = max(dir.y, 0.0);
    vec3 col = mix(skyHorizon, skyZenith, 1.0 - exp(-up * 3.2));

    // after sunset the horizon still glows where the sun went down
    float side = dot(dir.xz, sunPosition.xz) / (length(dir.xz) * length(sunPosition.xz) + 1e-4) * 0.5 + 0.5;
    col += twilight * mix(0.25, 1.0, lit) * side * side * side * exp(-up * 5.0);

    float s = max(dot(dir, sunPosition), 0.0);
    float m = max(-dot(dir, sunPosition), 0.0);
    lit = mix(0.06, 1.0, lit);
    col += lit * sunGlow  * (0.24 * pow(s, 6.0) * exp(-up * 1.8) + 0.45 * pow(s, 60.0));
    col += lit * moonGlow * (0.24 * pow(m, 6.0) * exp(-up * 1.8) + 0.45 * pow(m, 60.0));
    return col;
}

vec3 skyColor(vec3 dir){ return skyColor(dir, 1.0); }

// the color distant things fade to: the sky just above the horizon in that direction
vec3 hazeColor(vec3 dir, float lit){
    return skyColor(normalize(vec3(dir.x, max(dir.y, 0.02), dir.z)), lit);
}

vec3 hazeColor(vec3 dir){ return hazeColor(dir, 1.0); }

float hazeDepth(float dist){
    return pow(dist * 0.00140 * (1.0 + 1.1 * rain + 2.2 * snowfall), 1.6);
}

// hides the end of the terrain
float endOfView(float dist, float far){
    return smoothstep(far * 0.72, far * 0.97, dist);
}

// one number for the haze close to the water, for lights and the like
float hazeAmount(float dist, float far){
    return max(1.0 - exp(-hazeDepth(dist)), endOfView(dist, far));
}

const float HAZE_HEIGHT = 200.0; // it gets thinner by 63 % over this height

/*
What is left of a color at p, and the haze in front of it. After "Better Fog" by Inigo Quilez:
the haze lies in the valleys, so the peaks are clearer. And red, green and blue fade at
their own speed: far away it first turns blue, or golden when the sun is low.
lit: how much of the way is in the sun
*/
vec3 applyHaze(vec3 col, vec3 camera, vec3 p, float far, float lit){
    vec3 way = p - camera;
    float dist = length(way);

    // the average thickness of the haze between the two heights
    float a = max(camera.y - fogBottom, 0.0) / HAZE_HEIGHT, b = max(p.y - fogBottom, 0.0) / HAZE_HEIGHT;
    float thickness = abs(b - a) > 0.01 ? (exp(-a) - exp(-b)) / (b - a) : exp(-0.5 * (a + b));
    float depth = hazeDepth(dist * 1.12 * thickness);

    float golden = smoothstep(0.70, 1.15, skyHorizon.r / skyHorizon.b) * lit;
    vec3 lost = exp(-depth * vec3(0.75, 1.0, 1.30));
    vec3 scattered = 1.0 - exp(-depth * mix(vec3(0.70, 1.0, 1.45), vec3(1.30, 1.0, 0.85), golden));

    vec3 dir = way / dist;
    return mix(col * lost + hazeColor(dir, lit) * scattered, hazeColor(dir), endOfView(dist, far));
}

// where the shade of the mountains is only known at the camera, that is enough for reflections
vec3 applyHaze(vec3 col, vec3 camera, vec3 p, float far){ return applyHaze(col, camera, p, far, sunAtCamera); }

const float FOG_HEIGHT = 9.0; // it gets thinner by 63 % over this height

// how much fog there is between two heights on a way of that length, without the banks
float fogDepth(float y0, float y1, float len){
    float a = exp(-max(y0 - fogBottom, 0.0) / FOG_HEIGHT), b = exp(-max(y1 - fogBottom, 0.0) / FOG_HEIGHT);
    float dh = abs(y1 - y0) / FOG_HEIGHT;
    return 0.012 * fog * len * (dh > 0.01 ? abs(a - b) / dh : 0.5 * (a + b));
}

// below: how much fog is above that point, towards the light
vec3 fogColor(vec3 dir, float above, float lit){
    float mu = dot(dir, sunDirection);
    float forward = 0.51 / pow(1.49 - 1.4 * mu, 1.5); // it glows when the sun is behind it
    return sunColor * mix(0.05, 1.0, lit) * (0.125 + 0.11 * forward) * (0.35 + 0.65 * exp(-above)) + skyAmbient * 0.85;
}

vec3 fogColor(vec3 dir, float above){ return fogColor(dir, above, sunAtCamera); }

// for the reflections: the way from the water to p, seen from the camera below the surface
vec3 reflectedFog(vec3 col, vec3 p, vec3 camera){
    if (fog <= 0.0) return col;
    vec3 way = p - camera;
    float len = length(way);
    float depth = fogDepth(fogBottom, p.y, len * saturate((p.y - fogBottom) / max(way.y, 1e-3)));
    return mix(fogColor(way / len, 0.4), col, exp(-depth));
}

// what is wet mirrors the sky, most of all when it lies flat
vec3 wetShine(vec3 N, vec3 V){
    if (wet <= 0.0) return vec3(0.0);
    vec3 R = reflect(-V, N);
    float fresnel = 0.03 + 0.97 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
    return skyColor(vec3(R.x, abs(R.y), R.z)) * fresnel * wet * smoothstep(0.1, 0.9, N.y);
}

// for colors that were picked for the day and don't depend on the light otherwise
vec3 dimAtNight(vec3 col){
    return col * skyAmbient / vec3(0.27, 0.39, 0.60);
}

const vec3 SNOW = vec3(0.80, 0.85, 0.92);

// How much of the land is white at this height above the water. The snow comes down from the
// mountains, see Weather::snowCover
float snowCover(float altitude){
    return smoothstep(mix(50.0, -36.0, winter), mix(66.0, -16.0, winter), altitude);
}

// the light that comes back from the ground, where that is not white
vec3 fromGround(vec3 summer, float altitude){
    return dimAtNight(winter > 0.0 ? mix(summer, vec3(0.17, 0.20, 0.25), snowCover(altitude)) : summer);
}

vec3 beamLight(vec3 p, vec3 n){
    if (beamStrength <= 0.0) return vec3(0.0);
    vec3 L = beamPos - p;
    float d = length(L);
    L /= d;
    float cone = smoothstep(0.970, 0.997, dot(-L, beamDir));
    return vec3(1.0, 0.92, 0.76) * beamStrength * cone * max(dot(n, L), 0.0) / (1.0 + d * d / 1600.0);
}
