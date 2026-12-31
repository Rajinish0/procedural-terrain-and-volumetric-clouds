#version 430 core

// the round map, see MiniMap

in vec2 at;
in vec2 local;
flat in vec2 size;
flat in vec4 color;
flat in int shape;
flat in float limit;

out vec4 col;

uniform sampler2D land;  // see MiniMap::survey
uniform vec2 center, up; // of the map in the texture. up: one unit on the map
uniform float radius, pixel, night, winter;

const int LAND = 0, BOX = 1, DISC = 2; // the others are polygons, their corners are between -1 and 1

const int FIRST[7] = int[7](0, 4, 22, 34, 41, 52, 57);
const vec2 POLYGONS[57] = vec2[57](
    // the arrow of the player
    vec2(0.0, -1.0), vec2(0.82, 0.90), vec2(0.0, 0.48), vec2(-0.82, 0.90),
    // the head of a horse
    vec2(-0.02, -1.0), vec2(0.10, -0.70), vec2(0.34, -0.52), vec2(0.62, -0.10), vec2(0.90, 0.14), vec2(0.92, 0.34), vec2(0.74, 0.48),
    vec2(0.52, 0.38), vec2(0.22, 0.24), vec2(0.06, 0.36), vec2(0.14, 0.62), vec2(0.34, 0.95), vec2(-0.86, 0.95), vec2(-0.80, 0.40),
    vec2(-0.66, -0.12), vec2(-0.44, -0.52), vec2(-0.24, -0.70), vec2(-0.20, -0.88),
    // a ship
    vec2(-0.95, 0.15), vec2(-0.55, 0.20), vec2(-0.55, -0.35), vec2(-0.12, -0.35), vec2(-0.12, -0.95), vec2(0.04, -0.95), vec2(0.04, -0.35), vec2(0.22, -0.35),
    vec2(0.22, 0.20), vec2(0.98, 0.05), vec2(0.62, 0.75), vec2(-0.72, 0.75),
    // a house
    vec2(0.0, -0.95), vec2(0.95, -0.08), vec2(0.66, -0.08), vec2(0.66, 0.80), vec2(-0.66, 0.80), vec2(-0.66, -0.08), vec2(-0.95, -0.08),
    // a broken ship that leans to the side
    vec2(-0.95, -0.12), vec2(-0.30, 0.12), vec2(-0.50, -0.82), vec2(-0.26, -0.92), vec2(0.0, 0.22), vec2(0.20, 0.30), vec2(0.30, 0.10), vec2(0.42, 0.38),
    vec2(0.95, 0.40), vec2(0.55, 0.88), vec2(-0.58, 0.62),
    // a flag, there is a race
    vec2(-0.62, -0.95), vec2(0.90, -0.46), vec2(-0.36, 0.05), vec2(-0.36, 0.95), vec2(-0.62, 0.95)
);

float toBox(vec2 p, vec2 b){
    vec2 d = abs(p) - b;
    return length(max(d, 0.0)) + min(max(d.x, d.y), 0.0);
}

// negative inside
float toPolygon(vec2 p, int first, int end, vec2 scale){
    float d = 1e9, s = 1.0;
    for (int i = first, j = end - 1; i < end; j = i++){
        vec2 a = POLYGONS[i] * scale, b = POLYGONS[j] * scale;
        vec2 e = b - a, w = p - a, q = w - e * clamp(dot(w, e) / dot(e, e), 0.0, 1.0);
        d = min(d, dot(q, q));
        bvec3 c = bvec3(p.y >= a.y, p.y < b.y, e.x * w.y > e.y * w.x);
        if (all(c) || all(not(c))) s = -s;
    }
    return s * sqrt(d);
}

vec3 landAt(vec2 p){
    vec4 m = texture(land, center + vec2(-up.y, up.x) * p.x - up * p.y);
    float above = (m.r - 0.5) * 16.0; // m, only up to 8
    float high = m.g * 128.0;

    vec3 water = mix(vec3(0.45, 0.66, 0.70), vec3(0.22, 0.43, 0.54), smoothstep(-0.3, -5.0, above));
    vec3 ground = mix(vec3(0.62, 0.71, 0.43), vec3(0.34, 0.49, 0.32), m.b);
    ground = mix(ground, vec3(0.63, 0.59, 0.53), smoothstep(34.0, 58.0, high));
    ground = mix(vec3(0.84, 0.78, 0.60), ground, smoothstep(0.3, 1.3, above));
    vec3 white = mix(vec3(0.91, 0.94, 0.97), vec3(0.62, 0.71, 0.72), m.b * 0.8);
    ground = mix(ground, white, max(winter * 0.92, smoothstep(68.0, 88.0, high)));
    ground *= mix(1.0, m.a * 2.0, 0.75);
    vec3 c = mix(water, ground, smoothstep(-0.25, 0.25, above));
    return mix(vec3(0.60, 0.65, 0.66), c, smoothstep(0.0, 0.08, m.a)); // not known yet
}

float cover(float d){ return clamp(0.5 - d / pixel, 0.0, 1.0); }

void main(){
    if (shape == LAND){
        vec3 c = vec3(0.0);
        for (int i = 0; i < 4; ++i) c += 0.25 * landAt(at + pixel * vec2(i % 2 == 0 ? -0.25 : 0.25, i < 2 ? -0.25 : 0.25));
        float d = length(at);
        c *= 1.0 - 0.28 * smoothstep(0.72 * radius, radius, d);
        c *= mix(vec3(1.0), vec3(0.42, 0.49, 0.64), night);
        // the edge around it
        float rim = 1.0 - cover(d - (radius - 1.0));
        c = mix(c, vec3(0.09, 0.11, 0.13), rim * 0.92);
        col = vec4(c, cover(d - (radius + 1.5)) * mix(0.95, 0.9, rim));
        return;
    }
    float d;
    if (shape == BOX) d = toBox(local, size);
    else if (shape == DISC) d = length(local) - size.x;
    else d = toPolygon(local, FIRST[shape - 3], FIRST[shape - 2], size);
    float alpha = color.a * cover(d) * cover(length(at) - (limit - 1.0));
    if (alpha <= 0.0) discard;
    col = vec4(color.rgb * mix(vec3(1.0), vec3(0.72, 0.76, 0.85), night), alpha);
}
