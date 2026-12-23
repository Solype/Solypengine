// Solypengine surfaces: what Cuboids and Planes look made of
// (renderer::Surface), computed instead of read from a texture, so it needs
// no file and follows any size.
//
//   void solySurface(int kind, vec3 at, vec3 facing, inout vec3 color,
//                    inout vec3 normal, inout float shine)
//       `at`: where on it, in world units; `facing`: its flat normal.
#define SOLY_BRICK 1
#define SOLY_CONCRETE 2
#define SOLY_WOOD 3
#define SOLY_FABRIC 4
#define SOLY_METAL 5
#define SOLY_TILES 6
#define SOLY_PLANKS 7
#define SOLY_GRASS 8
#define SOLY_ASPHALT 9
#define SOLY_CARPET 10

float solyHash(vec2 p)
{
    p = fract(p*vec2(0.1031, 0.1030));
    p += dot(p, p.yx + 33.33);
    return fract((p.x + p.y)*p.x);
}

float solyNoise(vec2 p)
{
    vec2 cell = floor(p);
    vec2 f = fract(p);
    f = f*f*(3.0 - 2.0*f);
    return mix(mix(solyHash(cell), solyHash(cell + vec2(1.0, 0.0)), f.x),
        mix(solyHash(cell + vec2(0.0, 1.0)), solyHash(cell + vec2(1.0, 1.0)), f.x), f.y);
}

float solyClouds(vec2 p)
{
    return solyNoise(p)*0.5 + solyNoise(p*2.03 + 17.0)*0.3 + solyNoise(p*4.01 + 5.0)*0.2;
}

// 0 in the joint, 1 away from it: `edge` is the distance to it. No thinner
// than a pixel, and gone where it would only shimmer.
float solyJoint(float edge, float width, float pixel)
{
    float line = smoothstep(width, width + max(pixel, width*0.5), edge);
    return mix(line, 1.0, clamp(pixel/(width*6.0), 0.0, 1.0));
}

// How far from the edge of the cell of that size, and which cell.
float solyEdge(vec2 p, vec2 size, out vec2 cell)
{
    cell = floor(p/size);
    vec2 inside = p - cell*size;
    vec2 away = min(inside, size - inside);
    return min(away.x, away.y);
}

// Height (0 to 1), and how much lighter or darker it is there.
float solyRelief(int kind, vec2 p, float pixel, bool wall, out float tone, out float gloss)
{
    vec2 cell;
    tone = 1.0;
    gloss = 1.0;
    if (kind == SOLY_BRICK) {
        vec2 size = vec2(25.0, 8.333);
        p.x += mod(floor(p.y/size.y), 2.0)*size.x*0.5;
        float joint = solyJoint(solyEdge(p, size, cell), 0.45, pixel);
        float grain = mix(solyNoise(p*1.1), 0.5, clamp(pixel, 0.0, 1.0));
        tone = mix(1.22, (0.80 + 0.32*solyHash(cell))*(0.92 + 0.16*grain), joint);
        return joint*(0.85 + 0.15*grain);
    }
    if (kind == SOLY_CONCRETE) {
        // Poured in panels; on walls, the holes of the forms at their corners.
        vec2 size = vec2(125.0, 116.67);
        float edge = solyEdge(p, size, cell);
        float joint = solyJoint(edge, 0.5, pixel);
        vec2 inside = p - cell*size;
        vec2 corner = min(inside, size - inside);
        float hole = wall ? mix(smoothstep(1.8, 1.8 + max(pixel, 0.5), length(corner - vec2(16.0))), 1.0, clamp(pixel/3.0, 0.0, 1.0)) : 1.0;
        tone = (0.80 + 0.36*solyClouds(p*0.035 + cell*7.0))*(0.95 + 0.1*mix(solyNoise(p*1.6), 0.5, clamp(pixel, 0.0, 1.0)))
            *mix(0.55, 1.0, joint)*mix(0.45, 1.0, hole);
        return min(joint, hole);
    }
    if (kind == SOLY_WOOD || kind == SOLY_PLANKS) {
        vec2 size = kind == SOLY_WOOD ? vec2(150.0, 12.5) : vec2(400.0, 16.667);
        float row = floor(p.y/size.y);
        p.x += solyHash(vec2(row, 3.0))*size.x;
        float joint = solyJoint(solyEdge(p, size, cell), 0.3, pixel);
        float rings = solyNoise(vec2(p.x*0.035, p.y*0.8 + solyHash(cell)*40.0));
        float grain = mix(solyNoise(vec2(p.x*0.12, p.y*3.0)), 0.5, clamp(pixel*2.0, 0.0, 1.0));
        tone = (0.78 + 0.26*solyHash(cell + 9.0))*(0.82 + 0.28*rings + 0.12*grain)*mix(0.45, 1.0, joint);
        return joint*(0.9 + 0.1*grain);
    }
    if (kind == SOLY_FABRIC) {
        vec2 weave = abs(sin(p*3.14159*0.9));
        float threads = mix(weave.x*weave.y, 0.4, clamp(pixel*2.0, 0.0, 1.0));
        tone = 0.80 + 0.22*threads + 0.14*solyClouds(p*0.05);
        gloss = 0.1;
        return threads*0.6;
    }
    if (kind == SOLY_METAL) {
        vec2 size = vec2(100.0, 50.0);
        float joint = solyJoint(solyEdge(p, size, cell), 0.35, pixel);
        float brushed = mix(solyNoise(vec2(p.x*0.06, p.y*4.0)), 0.5, clamp(pixel*3.0, 0.0, 1.0));
        tone = (0.88 + 0.16*brushed + 0.12*solyClouds(p*0.02))*mix(0.5, 1.0, joint);
        gloss = 2.5*joint;
        return joint;
    }
    if (kind == SOLY_TILES) {
        vec2 size = vec2(50.0);
        float joint = solyJoint(solyEdge(p, size, cell), 0.4, pixel);
        tone = (0.90 + 0.12*solyHash(cell) + 0.10*solyClouds(p*0.06 + cell*3.0))*mix(0.62, 1.0, joint);
        gloss = joint*(0.6 + 0.8*solyClouds(p*0.02));
        return joint;
    }
    if (kind == SOLY_GRASS) {
        float blades = mix(solyNoise(vec2(p.x*0.9, p.y*0.35)), 0.5, clamp(pixel*0.6, 0.0, 1.0));
        tone = (0.66 + 0.5*solyClouds(p*0.006))*(0.86 + 0.28*solyClouds(p*0.05))*(0.72 + 0.56*blades);
        gloss = 0.0;
        return blades;
    }
    if (kind == SOLY_ASPHALT) {
        float grain = mix(solyNoise(p*1.3), 0.5, clamp(pixel, 0.0, 1.0));
        tone = (0.84 + 0.26*solyClouds(p*0.01))*(0.80 + 0.40*grain);
        gloss = 0.3;
        return grain;
    }
    if (kind == SOLY_CARPET) {
        // Squares, laid one way then the other.
        vec2 size = vec2(50.0);
        cell = floor(p/size);
        float turned = mod(cell.x + cell.y, 2.0);
        vec2 q = turned > 0.5 ? p.yx : p;
        float loops = mix(solyNoise(vec2(q.x*1.6, q.y*0.5)), 0.5, clamp(pixel*1.4, 0.0, 1.0));
        tone = (0.93 + 0.09*turned)*(0.78 + 0.44*loops)*(0.94 + 0.12*solyClouds(p*0.03));
        gloss = 0.0;
        return loops*0.6;
    }
    return 1.0;
}

void solySurface(int kind, vec3 at, vec3 facing, inout vec3 color, inout vec3 normal, inout float shine)
{
    if (kind <= 0)
        return;
    // Seen along the axis it faces the most; up stays up on walls.
    vec3 side = abs(facing);
    vec3 across = vec3(1.0, 0.0, 0.0);
    vec3 up = vec3(0.0, 0.0, 1.0);
    if (side.y < max(side.x, side.z)) {
        across = side.x > side.z ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
        up = vec3(0.0, 1.0, 0.0);
    }
    vec2 p = vec2(dot(at, across), dot(at, up));
    vec2 steps = fwidth(p);
    float pixel = max(max(steps.x, steps.y), 0.001);

    bool wall = side.y < max(side.x, side.z);
    float tone;
    float gloss;
    float height = solyRelief(kind, p, pixel, wall, tone, gloss);
    color *= tone;
    shine *= gloss;

    // Its slope tilts the light, up close.
    float near = 1.0 - clamp(pixel/0.9, 0.0, 1.0);
    if (near <= 0.0)
        return;
    float ignored;
    float d = max(pixel, 0.25);
    float right = solyRelief(kind, p + vec2(d, 0.0), pixel, wall, ignored, ignored);
    float above = solyRelief(kind, p + vec2(0.0, d), pixel, wall, ignored, ignored);
    normal = normalize(normal - (across*(right - height) + up*(above - height))*(0.35/d)*near);
}
