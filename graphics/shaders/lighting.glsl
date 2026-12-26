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
// Light::stops, one square under the other. Across and up a spot: 1 at its edge;
// 0: it goes through everything.
uniform sampler2D lightStops;
uniform vec3 lightAcross[SOLY_MAX_LIGHTS];
uniform vec3 lightUp[SOLY_MAX_LIGHTS];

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
    for (int x = 0; x < 4; ++x) {
        float across = x == 0 ? 1.0 - part.x : (x == 3 ? part.x : 1.0);
        for (int y = 0; y < 4; ++y) {
            float down = y == 0 ? 1.0 - part.y : (y == 3 ? part.y : 1.0);
            float closest = texelFetch(shadowMap, first + ivec2(x, y), 0).r;
            lit += (coords.z - bias > closest) ? 0.0 : across*down;
        }
    }
    return lit/9.0;
}

// How much of a spot gets that far, `way` from it: between the four nearest.
float solyReaches(int light, vec3 way, float along, float dist)
{
    float side = float(textureSize(lightStops, 0).x);
    vec2 at = clamp((vec2(dot(way, lightAcross[light]), dot(way, lightUp[light]))/along*0.5 + 0.5)*side - 0.5, vec2(0.0), vec2(side - 1.001));
    ivec2 first = ivec2(at);
    vec2 part = at - vec2(first);
    first.y += light*int(side);
    vec2 low = step(dist, vec2(texelFetch(lightStops, first, 0).r, texelFetch(lightStops, first + ivec2(1, 0), 0).r));
    vec2 high = step(dist, vec2(texelFetch(lightStops, first + ivec2(0, 1), 0).r, texelFetch(lightStops, first + ivec2(1, 1), 0).r));
    return mix(mix(low.x, low.y, part.x), mix(high.x, high.y, part.x), part.y);
}

vec4 solyGridLayer(vec2 at, float layer)
{
    vec2 tile = vec2(mod(layer, gridColumns), floor(layer/gridColumns));
    return textureLod(lightGrid, (tile*gridSize.xy + at)/vec2(textureSize(lightGrid, 0)), 0.0);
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
    // From all around, a little more from above.
    return root*root*gridMost*(0.78 + 0.22*normal.y);
}

vec3 solyShade(vec3 baseColor, vec3 normal, vec3 position, float shine)
{
    bool filmic = exposure > 0.0;
    if (filmic)
        baseColor = pow(max(baseColor, 0.0), vec3(2.2));
    // A mesh with no normals gets a zero one: treat it as facing up
    // rather than dividing by zero.
    vec3 n = length(normal) > 0.0001 ? normalize(normal) : vec3(0.0, 1.0, 0.0);
    vec3 toView = normalize(viewPosition - position);

    vec3 diffuse = mix(groundAmbient, ambient, n.y*0.5 + 0.5);
    if (gridMost > 0.0)
        diffuse += solyGridLight(position, n);
    vec3 specular = vec3(0.0);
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
                if (strength > 0.0 && dot(lightAcross[i], lightAcross[i]) > 0.0 && dot(n, toLight) > 0.0)
                    strength *= solyReaches(i, -toLight, along, dist);
            }
        }
        // Neither light nor shine on a side it doesn't reach.
        float facing = dot(n, toLight);
        if (facing <= 0.0)
            continue;
        if (i == shadowLight)
            strength *= solyShadow(position, n, toLight);

        diffuse += lightColor[i]*facing*strength;
        vec3 halfway = normalize(toLight + toView);
        specular += lightColor[i]*pow(max(dot(n, halfway), 0.0), shininess)*specularStrength*specularScale*shine*strength;
    }
    vec3 color = baseColor*diffuse + specular;
    if (!filmic)
        return color;
    color *= exposure;
    color = color*(2.51*color + 0.03)/(color*(2.43*color + 0.59) + 0.14);
    return pow(clamp(color, 0.0, 1.0), vec3(1.0/2.2));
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
