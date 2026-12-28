// The cloud layer. Shared by the ray marcher and by the shadows the clouds cast on the ground.

uniform sampler3D texture_clouds; // r: perlin-worley, gba: worley fbm
uniform sampler3D detailTexture;
uniform sampler2D weather_data;   // r: how tall the clouds get, g: coverage

uniform float cloudBottom;
uniform float cloudTop;
uniform float noisePeriod;
uniform vec3 wind;
uniform float densityThreshold;
uniform float scale;
uniform float weatherScale;
uniform float higherScale;
uniform float SIGMA;

float cloudHeight(vec3 p){
    return (p.y - cloudBottom) / (cloudTop - cloudBottom);
}

// 0..1, extinction per world unit is this times extinction()
// width: size of the smallest thing that can be seen there. Anything finer would only be noise
float cloudDensity(vec3 p, bool detailed, float width){
    float h = cloudHeight(p);
    if (h <= 0.0 || h >= 1.0) return 0.0;
    p = (p + wind) / noisePeriod;

    vec2 weather = textureLod(weather_data, p.xz * weatherScale, 0.0).rg;
    float coverage = smoothstep(0.25, 0.75, weather.g);
    float top = mix(0.45, 1.0, smoothstep(0.25, 0.70, weather.r));

    float voxels = width / noisePeriod; // at a scale of one
    vec4 T = textureLod(texture_clouds, p * scale, clamp(log2(voxels * scale * 128.0), 0.0, 2.0));
    float base = remap(T.r, dot(T.gba, vec3(0.625, 0.25, 0.125)) - 1.0, 1.0, 0.0, 1.0);
    base = (base - 0.68) / 0.27; // the range the noise really uses

    // flat bottom, and the higher the fewer places are dense enough: rounded tops
    float x = h / top;
    float threshold = densityThreshold + 0.30 * (1.0 - coverage) + 0.26 * x * x;
    float d = saturate((base - threshold) / 0.13) * smoothstep(0.0, 0.10, h);
    if (d <= 0.0 || !detailed) return d;

    vec3 D = textureLod(detailTexture, p * higherScale, max(log2(voxels * higherScale * 64.0), 0.0)).rgb;
    float erosion = dot(D, vec3(0.625, 0.25, 0.125));
    erosion = saturate((erosion - 0.20) / 0.55);
    erosion = mix(1.0 - erosion, erosion, saturate(h * 4.0)); // wispy below, billowy above
    return saturate((d - erosion * 0.62 * (1.0 - d * 0.55)) * 1.25);
}

float cloudDensity(vec3 p, bool detailed){ return cloudDensity(p, detailed, 0.001); }

float extinction(){
    return SIGMA * 0.09;
}
