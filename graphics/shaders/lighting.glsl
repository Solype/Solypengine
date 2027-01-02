// Solypengine lighting library - fragment stage. Pulled into a shader
// with   #include "lighting.glsl"   (the ShaderLibrary resolves it: next
// to the including file first, then in the engine's shader directory),
// after the #version line.
//
// Declares every scene uniform the renderer sets (lights, camera, fog,
// shadows) and gives two functions:
//
//   vec3 solyShade(vec3 baseColor, vec3 normal, vec3 position)
//       ambient + every light's diffuse and specular contribution, with
//       shadows, for a surface of `baseColor` at world `position`. The
//       color for the screen, whether Environment::filmic or not.
//   vec3 solyFog(vec3 color, vec3 position)
//       distance fog applied to an already-shaded color.
//
// Everything is in render space (Y up), matching lit.vs' fragPosition /
// fragNormal outputs.
#define SOLY_MAX_LIGHTS 8
#define SOLY_LIGHT_DIRECTIONAL 0
#define SOLY_LIGHT_POINT 1
#define SOLY_LIGHT_SPOT 2

uniform vec3 ambient;
uniform vec3 groundAmbient; // from below
uniform float exposure;     // 0: colors added up as they are (Environment::filmic)
uniform int lightCount;
uniform int lightType[SOLY_MAX_LIGHTS];
uniform vec3 lightColor[SOLY_MAX_LIGHTS];
uniform vec3 lightDirection[SOLY_MAX_LIGHTS];
uniform vec3 lightPosition[SOLY_MAX_LIGHTS];
uniform float lightRange[SOLY_MAX_LIGHTS];
uniform float lightInnerCos[SOLY_MAX_LIGHTS];
uniform float lightOuterCos[SOLY_MAX_LIGHTS];
uniform int lightStopped[SOLY_MAX_LIGHTS]; // Light::stopped
uniform int lightShadow[SOLY_MAX_LIGHTS];  // its row in lampShadowMap, -1: none (Light::shadows)
uniform sampler2DShadow lampShadowMap; // compared as it is read, see RaylibRenderer::room_for_lamp_shadows

uniform vec3 viewPosition;
uniform float specularStrength;
uniform float shininess;
// Per surface: scales specularStrength (0 = matte). Set per draw.
uniform float specularScale;
uniform float time;

uniform int fogEnabled;
uniform vec3 fogColor;
uniform float fogStart;
uniform float fogEnd;

// Index (into the light arrays) of the light casting shadows, -1 = none.
uniform int shadowLight;
uniform mat4 lightViewProj;
uniform sampler2D shadowMap;
uniform float shadowTexel;
uniform float shadowWorldTexel; // how large one is, in world units

// renderer::LightGrid: its layers side by side in one picture.
uniform sampler2D lightGrid;
uniform vec3 gridCorner; // in its own axes: z up
uniform vec3 gridSize;   // in cells
uniform float gridCell;
uniform float gridColumns; // layers in a row of the picture
uniform float gridMost;    // 0: none
uniform int gridSky;       // 1: the ambient light is in it (LightGrid::sky)

uniform int detailed;      // Environment::detailed
#define SOLY_DETAILED detailed
uniform float reflections; // Environment::reflections

// 1 = fully lit, 0 = fully in shadow. Surfaces facing away from the light
// get a bigger depth bias (they're the ones prone to self-shadowing
// "acne"); a few samples soften the edge.
float solyShadow(vec3 position, vec3 normal, vec3 toLight)
{
    // From a little off the surface, the more the light grazes it.
    float facing = clamp(dot(normal, toLight), 0.0, 1.0);
    position += normal*shadowWorldTexel*(0.8 + 2.2*sqrt(1.0 - facing*facing));
    vec4 clip = lightViewProj*vec4(position, 1.0);
    vec3 coords = clip.xyz/clip.w*0.5 + 0.5;
    if (coords.z > 1.0 || coords.x < 0.0 || coords.x > 1.0 || coords.y < 0.0 || coords.y > 1.0)
        return 1.0;

    // A little more than one world unit, however far the light's camera goes.
    float bias = 0.56*length(vec3(lightViewProj[0].z, lightViewProj[1].z, lightViewProj[2].z));
    // 3x3 texels, those at the sides counted for the part that is covered:
    // the edge slides from one to the next instead of jumping.
    vec2 at = coords.xy/shadowTexel - 0.5;
    ivec2 first = ivec2(floor(at)) - 1;
    vec2 part = fract(at);
    float lit = 0.0;
    // Its corners and its middle first: nearly everywhere, all in the light or none.
    float depth = coords.z - bias;
    float some = step(depth, texelFetch(shadowMap, first, 0).r) + step(depth, texelFetch(shadowMap, first + ivec2(3, 0), 0).r)
        + step(depth, texelFetch(shadowMap, first + ivec2(0, 3), 0).r) + step(depth, texelFetch(shadowMap, first + 3, 0).r)
        + step(depth, texelFetch(shadowMap, first + 1, 0).r);
    if (some == 0.0 || some == 5.0)
        return some*0.2;
    for (int x = 0; x < 4; ++x) {
        float across = x == 0 ? 1.0 - part.x : (x == 3 ? part.x : 1.0);
        for (int y = 0; y < 4; ++y) {
            float down = y == 0 ? 1.0 - part.y : (y == 3 ? part.y : 1.0);
            float closest = texelFetch(shadowMap, first + ivec2(x, y), 0).r;
            lit += (depth > closest) ? 0.0 : across*down;
        }
    }
    return lit/9.0;
}

// The same as solyShadow, of a lamp: what it sees all around it, in six squares side by
// side (RaylibRenderer::begin_lamp_side, whose axes and numbers these are).
float solyLampShadow(int row, vec3 position, vec3 normal, vec3 lamp, float range)
{
    float side = float(textureSize(lampShadowMap, 0).x/6);
    vec3 way = position - lamp;
    // From a little off the surface: more where a texel is wider, or the light grazes it.
    float away = max(abs(way.x), max(abs(way.y), abs(way.z)));
    float facing = clamp(dot(normal, -normalize(way)), 0.0, 1.0);
    way += normal*(away*2.0/side*(1.0 + 2.5*sqrt(1.0 - facing*facing)) + 0.05);
    vec3 size = abs(way);
    int face;
    vec3 ahead, up;
    if (size.x >= size.y && size.x >= size.z) {
        face = way.x > 0.0 ? 0 : 1;
        ahead = vec3(sign(way.x), 0.0, 0.0);
        up = vec3(0.0, 1.0, 0.0);
    } else if (size.y >= size.z) {
        face = way.y > 0.0 ? 2 : 3;
        ahead = vec3(0.0, sign(way.y), 0.0);
        up = vec3(0.0, 0.0, 1.0);
    } else {
        face = way.z > 0.0 ? 4 : 5;
        ahead = vec3(0.0, 0.0, sign(way.z));
        up = vec3(0.0, 1.0, 0.0);
    }
    float deep = max(dot(way, ahead), 1e-3);
    // A little wider than a quarter turn: room for the texels around.
    float wide = 1.0 - 8.0/side;
    vec2 at = (vec2(dot(way, cross(ahead, up)), dot(way, up))/deep*wide*0.5 + 0.5)*side - 0.5;
    const float near = 2.0;
    float far = max(range, near*2.0);
    float depth = ((far + near)/(far - near) - 2.0*far*near/((far - near)*deep))*0.5 + 0.5;

    // 3x3 texels, those at the sides counted for the part that is covered: 4x4 of them,
    // which the card reads and compares four at a time, where between them gives each its
    // weight. The room above keeps them all in this square.
    vec2 texel = 1.0/vec2(textureSize(lampShadowMap, 0));
    vec2 part = fract(at);
    vec2 first = vec2(face, row)*side + floor(at) + 0.5;
    vec2 less = 2.0 - part, more = 1.0 + part;
    vec2 low = (first - 1.0 + 1.0/less)*texel, high = (first + 1.0 + part/more)*texel;
    return (less.x*less.y*textureLod(lampShadowMap, vec3(low, depth), 0.0)
        + more.x*less.y*textureLod(lampShadowMap, vec3(high.x, low.y, depth), 0.0)
        + less.x*more.y*textureLod(lampShadowMap, vec3(low.x, high.y, depth), 0.0)
        + more.x*more.y*textureLod(lampShadowMap, vec3(high, depth), 0.0))/9.0;
}

// Where a cell of the grid is in the picture.
ivec2 solyGridTexel(ivec3 cell)
{
    int columns = int(gridColumns);
    return ivec2(cell.z%columns, cell.z/columns)*ivec2(gridSize.xy) + cell.xy;
}

// Nothing solid in the grid between a surface and a light, from cell to cell. What
// the surface is itself, if thinner than its cells, doesn't count. Of a cell cut in
// two (LightGrid::kHalf), only its solid half stops it.
bool solyReached(vec3 position, vec3 normal, vec3 light)
{
    ivec3 most = ivec3(gridSize) - 1;
    vec3 from = ((position + normal*2.0).xzy - gridCorner)/gridCell;
    ivec3 cell = ivec3(floor(from));
    // In what is solid, and thinner than it says: from in front of it.
    if (cell == clamp(cell, ivec3(0), most) && texelFetch(lightGrid, solyGridTexel(cell), 0).a <= 0.0)
        from = ((position + normal*gridCell*0.5).xzy - gridCorner)/gridCell;
    vec3 way = (light.xzy - gridCorner)/gridCell - from;
    way = mix(way, vec3(1e-4), lessThan(abs(way), vec3(1e-4)));
    // The part of the way in the grid: there is nothing around.
    vec3 low = -from/way;
    vec3 high = (gridSize - from)/way;
    vec3 first = min(low, high);
    vec3 last = max(low, high);
    float start = max(max(first.x, first.y), max(first.z, 0.0));
    float end = min(min(last.x, last.y), min(last.z, 1.0));
    if (start >= end)
        return true;
    cell = clamp(ivec3(floor(from + way*start)), ivec3(0), most);
    ivec3 turn = ivec3(sign(way));
    vec3 each = 1.0/abs(way);
    vec3 next = (vec3(cell) + max(sign(way), 0.0) - from)/way;
    ivec2 texel = solyGridTexel(cell);
    bool itself = start <= 0.0;
    float since = start;
    for (int i = 0; i < 256; ++i) {
        float until = min(next.x, min(next.y, next.z));
        // Not the last one: a lamp may be in what holds it.
        if (until >= end)
            return true;
        float open = texelFetch(lightGrid, texel, 0).a;
        int cut = int(open*255.0 + 0.5) - 2;
        if (cut >= 0 && cut < 4) {
            // How far from the corner of what is solid, where it comes in and out.
            vec2 corner = floor(from.xy + way.xy*(since + until)*0.5) + vec2(cut & 1, cut >> 1);
            vec2 into = abs(from.xy + way.xy*since - corner);
            vec2 out_ = abs(from.xy + way.xy*until - corner);
            if (min(into.x + into.y, out_.x + out_.y) < 0.98)
                return false;
        } else if (open <= 0.0 || (open < 0.999 && !itself)) {
            return false;
        }
        since = until;
        itself = itself && open < 0.999;
        if (next.x <= until) {
            texel.x += turn.x;
            next.x += each.x;
        } else if (next.y <= until) {
            texel.y += turn.y;
            next.y += each.y;
        } else {
            ivec2 before = solyGridTexel(ivec3(0, 0, cell.z));
            cell.z += turn.z;
            texel += solyGridTexel(ivec3(0, 0, cell.z)) - before;
            next.z += each.z;
        }
    }
    return true;
}

vec4 solyGridLayer(vec2 at, float layer)
{
    // In whole numbers: divided as they are, some layers fall in the one before.
    vec2 first = vec2(solyGridTexel(ivec3(0, 0, int(layer))));
    return textureLod(lightGrid, (first + at)/vec2(textureSize(lightGrid, 0)), 0.0);
}

// The same at a point, in cells; what is solid has none.
vec3 solyGridAt(vec3 at)
{
    at = clamp(at, vec3(0.5), gridSize - 0.5);
    float layer = floor(at.z - 0.5);
    vec4 light = mix(solyGridLayer(at.xy, layer), solyGridLayer(at.xy, min(layer + 1.0, gridSize.z - 1.0)), at.z - 0.5 - layer);
    // Less and less where there is hardly any air, rather than all at once.
    vec3 root = light.rgb/max(light.a, 0.15);
    return root*root*gridMost;
}

// The light of the air in front of a surface: what is solid around counts for
// nothing, so no wall lets any through nor darkens its corners.
vec3 solyGridLight(vec3 position, vec3 normal)
{
    vec3 at = ((position + normal*gridCell*0.5).xzy - gridCorner)/gridCell;
    if (any(lessThan(at, vec3(0.0))) || any(greaterThan(at, gridSize)))
        return vec3(0.0);
    at = clamp(at, vec3(0.5), gridSize - 0.5);
    float layer = floor(at.z - 0.5);
    vec4 light = mix(solyGridLayer(at.xy, layer), solyGridLayer(at.xy, min(layer + 1.0, gridSize.z - 1.0)), at.z - 0.5 - layer);
    vec3 root = light.rgb/max(light.a, 0.004);
    vec3 here = root*root*gridMost;
    // More on what faces the light: where there is more of it further on.
    if (gridSky == 1)
        here = max(here + clamp(solyGridAt(at + normal.xzy*1.3) - here, -0.45*here, 0.8*here), 0.0);
    // From all around, a little more from above.
    return here*(0.78 + 0.22*normal.y);
}

// `smoothness`: 0 rough, 1 polished; counts when `detailed`.
vec3 solyShade(vec3 baseColor, vec3 normal, vec3 position, float shine, float smoothness)
{
    bool filmic = exposure > 0.0;
    if (filmic)
        baseColor = pow(max(baseColor, 0.0), vec3(2.2));
    // A mesh with no normals gets a zero one: treat it as facing up
    // rather than dividing by zero.
    vec3 n = length(normal) > 0.0001 ? normalize(normal) : vec3(0.0, 1.0, 0.0);
    vec3 toView = normalize(viewPosition - position);

    vec3 diffuse = mix(groundAmbient, ambient, n.y*0.5 + 0.5);
    vec3 specular = vec3(0.0);
    if (gridMost > 0.0) {
        vec3 cell = (position.xzy - gridCorner)/gridCell;
        bool within = all(greaterThan(cell, vec3(0.0))) && all(lessThan(cell, gridSize));
        if (gridSky == 1 && within)
            diffuse = vec3(0.0);
        diffuse += solyGridLight(position, n);
        // What is brighter a little further on, the way the eye bounces off.
        float polish = reflections*specularStrength*specularScale*shine*smoothness;
        if ((within || gridSky == 1) && polish > 0.0) {
            float grazing = 1.0 - max(dot(n, toView), 0.0);
            float grazing2 = grazing*grazing;
            vec3 back = reflect(-toView, n);
            // The sky, out of the grid.
            vec3 seen = within ? solyGridAt(cell + n.xzy*0.6 + back.xzy*4.0) : ambient*clamp(back.y*2.0 + 0.3, 0.0, 1.0);
            specular += seen*polish*(0.06 + 0.94*grazing2*grazing2*grazing);
        }
    }
    bool fine = detailed == 1 && filmic;
    float tight = fine ? exp2(3.0 + 6.0*smoothness) : shininess;
    for (int i = 0; i < lightCount; ++i) {
        vec3 toLight;
        float strength = 1.0;
        if (lightType[i] == SOLY_LIGHT_DIRECTIONAL) {
            toLight = -normalize(lightDirection[i]);
        } else {
            vec3 offset = lightPosition[i] - position;
            float dist = length(offset);
            if (dist >= lightRange[i])
                continue;
            toLight = offset/max(dist, 0.0001);
            float fade = clamp(1.0 - dist/max(lightRange[i], 0.0001), 0.0, 1.0);
            strength = fade*fade;
            if (lightType[i] == SOLY_LIGHT_SPOT) {
                float along = dot(-toLight, normalize(lightDirection[i]));
                strength *= smoothstep(lightOuterCos[i], lightInnerCos[i], along);
            }
            // Out of its cone: most of what is around, for a narrow one that goes far.
            if (strength <= 0.0)
                continue;
            if (lightStopped[i] == 1 && gridMost > 0.0 && dot(n, toLight) > 0.0 && !solyReached(position, n, lightPosition[i]))
                continue;
        }
        // Neither light nor shine on a side it doesn't reach.
        float facing = dot(n, toLight);
        if (facing <= 0.0)
            continue;
        if (i == shadowLight)
            strength *= solyShadow(position, n, toLight);
        else if (lightShadow[i] >= 0)
            strength *= solyLampShadow(lightShadow[i], position, n, lightPosition[i], lightRange[i]);
        if (strength <= 0.0)
            continue;

        diffuse += lightColor[i]*facing*strength;
        vec3 halfway = normalize(toLight + toView);
        float spot = pow(max(dot(n, halfway), 0.0), tight);
        // As much light in a small spot as in a large one; more of it at a low angle.
        if (fine) {
            float low = 1.0 - max(dot(toView, halfway), 0.0);
            float low2 = low*low;
            spot *= (tight + 8.0)*0.02*min(facing*4.0, 1.0)*(1.0 + 10.0*low2*low2*low);
        }
        specular += lightColor[i]*spot*specularStrength*specularScale*shine*strength;
    }
    vec3 color = baseColor*diffuse + specular;
    if (!filmic)
        return color;
    color *= exposure;
    color = color*(2.51*color + 0.03)/(color*(2.43*color + 0.59) + 0.14);
    return pow(clamp(color, 0.0, 1.0), vec3(1.0/2.2));
}

vec3 solyShade(vec3 baseColor, vec3 normal, vec3 position, float shine)
{
    return solyShade(baseColor, normal, position, shine, 0.5);
}

vec3 solyShade(vec3 baseColor, vec3 normal, vec3 position)
{
    return solyShade(baseColor, normal, position, 1.0);
}

vec3 solyFog(vec3 color, vec3 position)
{
    if (fogEnabled != 1)
        return color;
    float fog = clamp((length(viewPosition - position) - fogStart)/max(fogEnd - fogStart, 0.0001), 0.0, 1.0);
    return mix(color, fogColor, fog);
}
