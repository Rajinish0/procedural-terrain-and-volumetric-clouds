// The race tracks on the ground, see Race::bind. The two nearest ones

uniform sampler2D circuitMask[2]; // distance to the middle of the track
uniform vec4 circuitArea[2];      // corner, size, used
uniform vec4 circuitStart[2];     // the starting line: a point and the direction

const float CIRCUIT_SPREAD = 12.0, CIRCUIT_HALF = 4.2; // see Race and Circuit

// m to the middle of the nearest track, CIRCUIT_SPREAD where there is none
float toCircuit(vec2 p, out int which){
    which = -1;
    for (int i = 0; i < 2; ++i){
        if (circuitArea[i].w <= 0.0) continue;
        vec2 uv = (p - circuitArea[i].xy) / circuitArea[i].z;
        if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) continue;
        float d = (i == 0 ? textureLod(circuitMask[0], uv, 0.0).r : textureLod(circuitMask[1], uv, 0.0).r) * CIRCUIT_SPREAD;
        if (d < CIRCUIT_SPREAD * 0.99){ which = i; return d; }
    }
    return CIRCUIT_SPREAD;
}

// White lines of chalk: the checkered starting line and the places behind it. blur: size of a pixel
float circuitChalk(vec2 p, int which, float blur){
    vec2 d = p - circuitStart[which].xy, along = circuitStart[which].zw;
    float y = dot(d, along), x = dot(d, vec2(-along.y, along.x));
    if (y > 1.5 || y < -21.0 || abs(x) > CIRCUIT_HALF) return 0.0;
    if (abs(y) < 0.72){
        vec2 q = vec2(x, y + 0.72) / 0.48, f = abs(fract(q) - 0.5) * 2.0;
        float even = mod(floor(q.x) + floor(q.y), 2.0);
        return mix(even, 0.5, clamp(blur * 2.0, 0.0, 1.0));
    }
    float chalk = 0.0;
    for (int i = 0; i < 4; ++i){ // the nose of the car touches the line, see Race::placeOf
        vec2 q = vec2(abs(x - (i % 2 == 1 ? 1.95 : -1.95)), y + 11.0 + 5.6 * float(i / 2));
        float front = max(abs(q.y - 2.1) - 0.06, q.x - 1.15), side = max(abs(q.x - 1.15) - 0.06, abs(q.y - 1.5) - 0.65);
        chalk = max(chalk, smoothstep(blur, -blur, min(front, side)));
    }
    return chalk;
}
