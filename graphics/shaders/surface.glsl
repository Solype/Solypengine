// Solypengine surfaces: what Cuboids and Planes look made of
// (renderer::Surface), computed instead of read from a texture, so it needs
// no file and follows any size.
//
//   void solySurface(int kind, vec3 at, vec3 facing, inout vec3 color,
//                    inout vec3 normal, inout float shine)
//       `at`: where on it, in world units; `facing`: its flat normal.
// lighting.glsl's; the sky has none.
#ifndef SOLY_DETAILED
#define SOLY_DETAILED 0
#endif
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
#define SOLY_PLASTER 11
#define SOLY_PANELS 12
#define SOLY_STONE 13
#define SOLY_RUBBLE 14
#define SOLY_GLOW 15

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

// Fine noise, even where a pixel would hold more than one of its grains.
// `size`: how large those are.
float solyGrain(vec2 p, vec2 size, float pixel)
{
    float seen = 1.0 - clamp(pixel/min(size.x, size.y), 0.0, 1.0);
    return seen <= 0.0 ? 0.5 : mix(0.5, solyNoise(p/size), seen);
}

// 0 in the joint, 1 away from it: `edge` is the distance to it. No thinner
// than a pixel, and gone where it would only shimmer.
float solyJoint(float edge, float width, float pixel)
{
    float line = smoothstep(width, width + max(pixel, width*0.5), edge);
    return mix(line, 1.0, clamp(pixel/(width*6.0), 0.0, 1.0));
}

// 1 in a round spot of that radius, 0 around: `away` is the distance to its middle.
float solySpot(float away, float radius, float pixel)
{
    return (1.0 - smoothstep(radius, radius + max(pixel, radius*0.3), away))*(1.0 - clamp(pixel/(radius*2.0), 0.0, 1.0));
}

// Thin lines that wander, in some places only.
float solyCracks(vec2 p, float size, float pixel)
{
    float away = abs(solyNoise(p/size) + 0.25*solyNoise(p*5.0/size) - 0.625)*size;
    return (1.0 - smoothstep(0.15, 0.15 + max(pixel, 0.3), away))*smoothstep(0.62, 0.75, solyNoise(p/(size*2.7) + 31.0))
        *(1.0 - clamp(pixel/1.2, 0.0, 1.0));
}

// How far from the edge of the cell of that size, and which cell.
float solyEdge(vec2 p, vec2 size, out vec2 cell)
{
    cell = floor(p/size);
    vec2 inside = p - cell*size;
    vec2 away = min(inside, size - inside);
    return min(away.x, away.y);
}

// Its look at a point: height (0 to 1), what its color is multiplied by, how
// much it shines, and what covers its color (mortar...), by how much.
// `looks`: false for the height alone.
float solyRelief(int kind, vec2 p, float pixel, bool wall, bool looks, out vec3 tone, out float gloss, out vec4 over)
{
    vec2 cell;
    tone = vec3(1.0);
    gloss = 1.0;
    over = vec4(0.0);
    if (kind == SOLY_BRICK) {
        vec2 size = vec2(25.0, 8.333);
        float grain = solyGrain(p, vec2(0.9), pixel);
        // Edges that aren't straight.
        p += (vec2(solyGrain(p, vec2(2.2), pixel), solyGrain(p + 40.0, vec2(2.2), pixel)) - 0.5)*0.7;
        p.x += mod(floor(p.y/size.y), 2.0)*size.x*0.5;
        float edge = solyEdge(p, size, cell);
        float joint = solyJoint(edge, 0.55, pixel);
        float one = solyHash(cell);
        float height = joint*(0.72 + 0.28*grain) + 0.12*(1.0 - joint)*grain;
        if (looks) {
            float other = solyHash(cell + 71.0);
            // A few burnt darker, each its own red.
            tone = vec3(0.76 + 0.40*one)*(one < 0.12 ? 0.72 : 1.0)*mix(vec3(1.06, 0.97, 0.92), vec3(0.95, 1.0, 1.10), other);
            tone *= (0.88 + 0.24*grain)*(0.86 + 0.28*solyClouds(p*0.011));
            over = vec4(vec3(0.66, 0.63, 0.58)*(0.80 + 0.35*grain), (1.0 - joint)*0.9);
            gloss = 0.5*joint;
        }
        return height;
    }
    if (kind == SOLY_CONCRETE) {
        // Poured in panels; on walls, the holes of the forms and the lines of their boards.
        vec2 size = vec2(125.0, 116.67);
        float edge = solyEdge(p, size, cell);
        float joint = solyJoint(edge, 0.5, pixel);
        vec2 inside = p - cell*size;
        vec2 corner = min(inside, size - inside);
        float hole = wall ? 1.0 - solySpot(length(corner - vec2(16.0)), 1.7, pixel) : 1.0;
        float grain = solyGrain(p, vec2(0.7), pixel);
        // Bubbles of air.
        float pores = smoothstep(0.88, 0.95, solyGrain(p + 9.0, vec2(1.3), pixel));
        float boards = wall ? solyJoint(solyEdge(p, vec2(1000.0, 14.583), cell), 0.18, pixel) : 1.0;
        cell = floor(p/size);
        if (looks) {
            float crack = solyCracks(p, 90.0, pixel);
            float stains = wall ? solyNoise(vec2(p.x*0.07, p.y*0.006)) : solyClouds(p*0.02 + 40.0);
            tone = vec3((0.76 + 0.30*solyClouds(p*0.028 + cell*7.0) + 0.12*solyHash(cell))*(0.88 + 0.20*stains)*(0.93 + 0.14*grain));
            tone *= mix(vec3(1.03, 1.0, 0.95), vec3(0.97, 1.0, 1.03), solyNoise(p*0.009));
            tone *= mix(0.5, 1.0, joint)*mix(0.35, 1.0, hole)*(1.0 - 0.35*pores)*mix(0.90, 1.0, boards)*(1.0 - 0.45*crack);
            gloss = 0.6 + 0.5*stains;
        }
        return min(min(joint, hole), 1.0 - 0.5*pores - 0.12*(1.0 - boards));
    }
    if (kind == SOLY_WOOD || kind == SOLY_PLANKS) {
        vec2 size = kind == SOLY_WOOD ? vec2(150.0, 12.5) : vec2(400.0, 16.667);
        float row = floor(p.y/size.y);
        p.x += solyHash(vec2(row, 3.0))*size.x;
        float joint = solyJoint(solyEdge(p, size, cell), 0.18, pixel);
        float one = solyHash(cell);
        // The rings of the tree, cut along: long arches.
        vec2 q = vec2(p.x, p.y + one*300.0);
        float bend = solyNoise(vec2(q.x*0.018, q.y*0.09))*5.0;
        float rings = mix(0.5 + 0.5*sin((q.y*0.42 + bend)*6.2832), 0.5, clamp(pixel*0.7, 0.0, 1.0));
        float fibers = solyGrain(q, vec2(9.0, 0.35), pixel);
        if (looks) {
            float other = solyHash(cell + 9.0);
            tone = vec3((0.86 + 0.20*one)*(0.88 + 0.18*rings)*(0.86 + 0.28*fibers)*(0.92 + 0.16*solyNoise(q*0.03)));
            tone *= mix(vec3(1.05, 0.98, 0.90), vec3(0.97, 1.0, 1.05), other);
            tone *= mix(0.42, 1.0, joint);
            gloss = joint*(0.55 + 0.6*fibers + 0.3*rings);
        }
        return joint*(0.82 + 0.08*rings + 0.10*fibers);
    }
    if (kind == SOLY_FABRIC) {
        vec2 weave = abs(sin(p*3.14159*0.9));
        float threads = mix(weave.x*weave.y, 0.4, clamp(pixel*2.0, 0.0, 1.0));
        if (looks)
            tone = vec3(0.80 + 0.22*threads + 0.14*solyClouds(p*0.05));
        gloss = 0.1;
        return threads*0.6;
    }
    if (kind == SOLY_METAL) {
        vec2 size = vec2(100.0, 50.0);
        float joint = solyJoint(solyEdge(p, size, cell), 0.35, pixel);
        if (looks) {
            float brushed = solyGrain(p, vec2(16.0, 0.3), pixel);
            tone = vec3((0.86 + 0.18*brushed + 0.14*solyClouds(p*0.02))*mix(0.5, 1.0, joint));
            gloss = (1.6 + 1.6*brushed)*joint;
        }
        return joint;
    }
    if (kind == SOLY_TILES) {
        // Small ones on walls, one row over the middle of the other.
        vec2 size = wall ? vec2(25.0, 12.5) : vec2(50.0);
        if (wall)
            p.x += mod(floor(p.y/size.y), 2.0)*size.x*0.5;
        float edge = solyEdge(p, size, cell);
        float joint = solyJoint(edge, wall ? 0.28 : 0.4, pixel);
        // Rounded edges.
        float height = joint*(0.6 + 0.4*smoothstep(0.0, 1.6, edge));
        if (looks) {
            float one = solyHash(cell);
            float specks = solyGrain(p, vec2(0.8), pixel);
            tone = vec3((0.92 + 0.10*one)*(0.95 + 0.10*solyNoise(p*0.07 + cell*3.0))*(wall ? 1.0 : 0.93 + 0.14*specks));
            tone *= mix(vec3(1.015, 1.0, 0.98), vec3(0.985, 1.0, 1.02), solyHash(cell + 5.0));
            // Each a little more or less polished; dull where one walks the most.
            gloss = joint*(0.7 + 0.8*one)*(0.5 + solyNoise(p*0.02));
            over = vec4(vec3(0.42, 0.41, 0.39), (1.0 - joint)*0.75);
        }
        return height;
    }
    if (kind == SOLY_GRASS) {
        float blades = mix(solyNoise(vec2(p.x*0.9, p.y*0.35)), 0.5, clamp(pixel*0.6, 0.0, 1.0));
        if (looks)
            tone = vec3((0.66 + 0.5*solyClouds(p*0.006))*(0.86 + 0.28*solyClouds(p*0.05))*(0.72 + 0.56*blades));
        gloss = 0.0;
        return blades;
    }
    if (kind == SOLY_ASPHALT) {
        float grain = solyGrain(p, vec2(0.77), pixel);
        if (looks)
            tone = vec3((0.84 + 0.26*solyClouds(p*0.01))*(0.80 + 0.40*grain)*(1.0 - 0.5*solyCracks(p, 160.0, pixel)));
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
        if (looks)
            tone = vec3((0.93 + 0.09*turned)*(0.78 + 0.44*loops)*(0.90 + 0.20*solyClouds(p*0.015)));
        gloss = 0.0;
        return loops*0.6;
    }
    if (kind == SOLY_PLASTER) {
        // Painted with a roller, over what isn't quite flat.
        float grain = solyGrain(p, vec2(0.85), pixel);
        float skin = solyGrain(p, vec2(3.5, 2.6), pixel);
        if (looks) {
            float crack = solyCracks(p, 130.0, pixel);
            float runs = wall ? solyNoise(vec2(p.x*0.045, p.y*0.004)) : 0.5;
            tone = vec3((0.93 + 0.12*solyClouds(p*0.016))*(0.96 + 0.07*runs)*(0.965 + 0.07*grain)*(1.0 - 0.30*crack));
            tone *= mix(vec3(1.012, 1.0, 0.98), vec3(0.985, 1.0, 1.015), solyNoise(p*0.007));
            gloss = 0.4 + 0.6*skin;
        }
        return 0.30*grain + 0.35*skin;
    }
    if (kind == SOLY_PANELS) {
        // Sheet metal, painted: a raised middle, a screw in each corner.
        vec2 size = vec2(100.0, 175.0);
        float edge = solyEdge(p, size, cell);
        vec2 inside = p - cell*size;
        vec2 corner = min(inside, size - inside);
        float seam = solyJoint(edge, 0.7, pixel);
        float raised = smoothstep(9.0, 9.0 + max(1.6, pixel), edge);
        float screw = solySpot(length(corner - vec2(4.8)), 1.3, pixel);
        if (looks) {
            float one = solyHash(cell);
            float scuffs = solyGrain(p, vec2(22.0, 0.5), pixel);
            // Dirt runs down from the seams, and stays on the edges.
            float runs = solyNoise(vec2(p.x*0.16, p.y*0.012))*smoothstep(0.0, size.y, inside.y);
            tone = vec3((0.93 + 0.12*one)*(0.93 + 0.12*solyNoise(p*0.03))*(0.96 + 0.08*scuffs)*(1.0 - 0.12*runs));
            tone *= mix(0.32, 1.0, seam)*mix(0.93, 1.0, raised);
            over = vec4(vec3(0.62, 0.63, 0.64), 0.75*screw);
            gloss = seam*(1.0 + 1.2*scuffs)*(1.0 + screw);
        }
        return seam*(0.45 + 0.35*raised) + 0.35*screw;
    }
    if (kind == SOLY_STONE) {
        // Cut blocks, one row over the middle of the other.
        vec2 size = wall ? vec2(87.5, 43.75) : vec2(75.0, 50.0);
        p.x += mod(floor(p.y/size.y), 2.0)*size.x*0.5;
        float edge = solyEdge(p, size, cell);
        float joint = solyJoint(edge, 0.55, pixel);
        float grain = solyGrain(p, vec2(0.9), pixel);
        float pits = smoothstep(0.74, 0.86, solyGrain(p, vec2(3.2, 1.5), pixel));
        if (looks) {
            float one = solyHash(cell);
            float runs = wall ? solyNoise(vec2(p.x*0.05, p.y*0.005)) : 0.5;
            tone = vec3((0.88 + 0.17*one)*(0.88 + 0.22*solyClouds(vec2(p.x*0.02, p.y*0.05) + cell*3.0))*(0.93 + 0.14*grain)*(0.88 + 0.2*runs));
            tone *= mix(vec3(1.02, 1.0, 0.97), vec3(0.985, 1.0, 1.015), solyHash(cell + 23.0));
            tone *= mix(0.55, 1.0, joint)*(1.0 - 0.22*pits);
            gloss = 0.5*joint;
        }
        return joint*(0.55 + 0.30*smoothstep(0.0, 2.2, edge) + 0.15*grain) - 0.25*pits;
    }
    if (kind == SOLY_RUBBLE) {
        // What is inside a wall: stones and bits in old mortar.
        float large = solyGrain(p, vec2(3.6, 3.0), pixel);
        float small = solyGrain(p + 13.0, vec2(1.7), pixel);
        float stones = smoothstep(0.42, 0.62, large);
        if (looks) {
            tone = vec3((0.78 + 0.20*stones)*(0.74 + 0.52*small)*(0.85 + 0.3*solyNoise(p*0.05)));
            tone *= mix(vec3(1.03, 0.99, 0.94), vec3(0.98, 1.0, 1.02), solyNoise(p*0.13 + 3.0));
            gloss = 0.1;
        }
        return 0.65*stones + 0.35*small;
    }
    return 1.0;
}

// From 0, rough, to 1, polished (solyShade).
float solySmooth(int kind)
{
    switch (kind) {
        case SOLY_TILES: return 0.80;
        case SOLY_WOOD: return 0.62;
        case SOLY_METAL: return 0.66;
        case SOLY_PANELS: return 0.55;
        case 0: return 0.50;
        case SOLY_PLANKS:
        case SOLY_STONE: return 0.36;
        case SOLY_CONCRETE:
        case SOLY_ASPHALT: return 0.30;
        case SOLY_PLASTER: return 0.25;
        default: return 0.10;
    }
}

// What a box has besides its surface: its edges are worn, round and a little
// paler, and what is plain isn't quite. `at` and `side`: in its own axes, from its
// middle; `half`: its size, halved; `place`: the same point as the normal is.
void solyBox(int kind, vec3 at, vec3 size, vec3 side, vec3 place, inout vec3 color, inout vec3 normal)
{
    vec3 dx = dFdx(at), dy = dFdy(at), wx = dFdx(place), wy = dFdy(place);
    float pixel = max(length(dx), length(dy));
    vec3 facing = abs(side);
    // A sphere's.
    if (max(facing.x, max(facing.y, facing.z)) < 0.999)
        return;
    int up = facing.x > 0.5 ? 0 : (facing.y > 0.5 ? 1 : 2);
    int a = (up + 1)%3, b = (up + 2)%3;
    if (kind == 0) {
        vec2 p = vec2(at[a], at[b]) + size.x*3.0 + float(up)*40.0;
        color *= 0.93 + 0.10*solyClouds(p*0.06) + 0.05*(solyGrain(p, vec2(0.6), pixel) - 0.5);
    }
    // Slabs side by side make one floor, or one wall: no edge between them.
    const float kRound = 0.9;
    float seen = 1.0 - clamp(pixel/kRound, 0.0, 1.0);
    if (seen <= 0.0 || (size[a] > 60.0 && size[b] > 60.0))
        return;
    vec2 away = vec2(size[a] - abs(at[a]), size[b] - abs(at[b]));
    float radius = min(kRound, 0.35*min(size[a], size[b]));
    vec2 bend = clamp(1.0 - away/radius, 0.0, 1.0)*vec2(sign(at[a]), sign(at[b]))*seen;
    if (bend == vec2(0.0))
        return;
    // Its two axes along the surface, as the normal is.
    float xx = dot(wx, wx), xy = dot(wx, wy), yy = dot(wy, wy);
    float whole = xx*yy - xy*xy;
    if (whole <= 0.0)
        return;
    vec3 alongA = wx*(yy*dx[a] - xy*dy[a]) + wy*(xx*dy[a] - xy*dx[a]);
    vec3 alongB = wx*(yy*dx[b] - xy*dy[b]) + wy*(xx*dy[b] - xy*dx[b]);
    normal = normalize(normal + (alongA*bend.x + alongB*bend.y)/whole*0.8);
    color *= 1.0 + 0.12*max(abs(bend.x), abs(bend.y));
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
    vec3 tone;
    float gloss;
    vec4 over;
    float height = solyRelief(kind, p, pixel, wall, true, tone, gloss, over);
    color = mix(color*tone, over.rgb, over.a);
    shine *= gloss;

    // Its slope tilts the light, up close.
    float near = 1.0 - clamp(pixel/0.9, 0.0, 1.0);
    if (near <= 0.0)
        return;
    // From the pixels beside it: the height is worked out once, not three times.
    vec2 stepX = dFdx(p), stepY = dFdy(p);
    float whole = stepX.x*stepY.y - stepX.y*stepY.x;
    if (abs(whole) < 1e-8)
        return;
    float riseX = dFdx(height), riseY = dFdy(height);
    vec2 slope = vec2(riseX*stepY.y - riseY*stepX.y, riseY*stepX.x - riseX*stepY.x)/whole;
    slope *= min(1.0, 3.0/max(length(slope), 0.001));
    normal = normalize(normal - (across*slope.x + up*slope.y)*(SOLY_DETAILED == 1 ? 0.6 : 0.35)*near);
    // What is lower gets less light.
    if (SOLY_DETAILED == 1)
        color *= mix(1.0, 0.80 + 0.26*height, near);
}

// What a model has besides its flat colors: it isn't the same everywhere, up close it
// has a grain. `at`: on the model at rest, in world units, for it to stay in place.
void solyModel(vec3 at, vec3 side, inout vec3 color)
{
    vec3 facing = abs(side);
    vec2 p = facing.x > max(facing.y, facing.z) ? at.yz : (facing.y > facing.z ? at.xz : at.xy);
    vec2 steps = fwidth(p);
    float pixel = max(max(steps.x, steps.y), 0.0001);
    color *= 0.945 + 0.05*solyNoise(p*0.11) + 0.08*(solyGrain(p, vec2(0.16, 0.10), pixel) - 0.25);
}
