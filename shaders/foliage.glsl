// The pictures of branches and leaves, see TreeModels::paintFoliage

uniform sampler2DArray foliage;

struct Foliage{ bool there; float bright, color; };

// look: place in the picture, TreeModels::Material. facing: 0 when it is seen from the edge
Foliage foliageAt(vec3 look, int kind, float facing){
    if (look.z < 0.5) return Foliage(true, 0.5, 0.5);
    vec4 t = texture(foliage, vec3(look.xy, float(kind)));
    if (look.z > 1.5) return Foliage(true, t.r * (0.3 + 0.7 * t.a), 0.5);
    // flat pieces must not look like lines
    float seen = t.a * (kind == 0 ? smoothstep(0.0, 0.12, facing) : smoothstep(0.05, 0.35, facing));
    return Foliage(seen > 0.45, t.r, t.g);
}
