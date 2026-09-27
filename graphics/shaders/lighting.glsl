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
//       shadows, for a surface of `baseColor` at world `position`.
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
uniform int lightCount;
uniform int lightType[SOLY_MAX_LIGHTS];
uniform vec3 lightColor[SOLY_MAX_LIGHTS];
uniform vec3 lightDirection[SOLY_MAX_LIGHTS];
uniform vec3 lightPosition[SOLY_MAX_LIGHTS];
uniform float lightRange[SOLY_MAX_LIGHTS];
uniform float lightInnerCos[SOLY_MAX_LIGHTS];
uniform float lightOuterCos[SOLY_MAX_LIGHTS];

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

// 1 = fully lit, 0 = fully in shadow. Surfaces facing away from the light
// get a bigger depth bias (they're the ones prone to self-shadowing
// "acne"); 3x3 samples soften the edge.
float solyShadow(vec3 position, vec3 normal, vec3 toLight)
{
    vec4 clip = lightViewProj*vec4(position, 1.0);
    vec3 coords = clip.xyz/clip.w*0.5 + 0.5;
    if (coords.z > 1.0 || coords.x < 0.0 || coords.x > 1.0 || coords.y < 0.0 || coords.y > 1.0)
        return 1.0;

    float bias = max(0.004*(1.0 - dot(normal, toLight)), 0.0008);
    float lit = 0.0;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float closest = texture(shadowMap, coords.xy + vec2(x, y)*shadowTexel).r;
            lit += (coords.z - bias > closest) ? 0.0 : 1.0;
        }
    }
    return lit/9.0;
}

vec3 solyShade(vec3 baseColor, vec3 normal, vec3 position)
{
    // A mesh with no normals gets a zero one: treat it as facing up
    // rather than dividing by zero.
    vec3 n = length(normal) > 0.0001 ? normalize(normal) : vec3(0.0, 1.0, 0.0);
    vec3 toView = normalize(viewPosition - position);

    vec3 diffuse = ambient;
    vec3 specular = vec3(0.0);
    for (int i = 0; i < lightCount; ++i) {
        vec3 toLight;
        float strength = 1.0;
        if (lightType[i] == SOLY_LIGHT_DIRECTIONAL) {
            toLight = -normalize(lightDirection[i]);
        } else {
            vec3 offset = lightPosition[i] - position;
            float dist = length(offset);
            toLight = offset/max(dist, 0.0001);
            float fade = clamp(1.0 - dist/max(lightRange[i], 0.0001), 0.0, 1.0);
            strength = fade*fade;
            if (lightType[i] == SOLY_LIGHT_SPOT) {
                float along = dot(-toLight, normalize(lightDirection[i]));
                strength *= smoothstep(lightOuterCos[i], lightInnerCos[i], along);
            }
        }
        if (i == shadowLight)
            strength *= solyShadow(position, n, toLight);

        float facing = max(dot(n, toLight), 0.0);
        diffuse += lightColor[i]*facing*strength;
        if (facing > 0.0) {
            vec3 halfway = normalize(toLight + toView);
            specular += lightColor[i]*pow(max(dot(n, halfway), 0.0), shininess)*specularStrength*specularScale*strength;
        }
    }
    return baseColor*diffuse + specular;
}

vec3 solyFog(vec3 color, vec3 position)
{
    if (fogEnabled != 1)
        return color;
    float fog = clamp((length(viewPosition - position) - fogStart)/max(fogEnd - fogStart, 0.0001), 0.0, 1.0);
    return mix(color, fogColor, fog);
}
