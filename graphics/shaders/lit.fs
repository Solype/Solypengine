#version 330
// Solypengine lit shader - fragment stage: base color (texture * material
// * vertex color), optional world-space checkerboard (planes), then flat
// ambient + Lambert diffuse per light, point lights fading smoothly to 0
// at their range. Uniforms other than raylib's defaults are set by
// RaylibRenderer (set_lighting / set_checker).
//
// Hot-reloaded in Debug builds, like lit.vs.
#define MAX_LIGHTS 8
in vec3 fragPosition;
in vec3 fragNormal;
in vec2 fragTexCoord;
in vec4 fragColor;
out vec4 finalColor;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
uniform vec3 ambient;
uniform int lightCount;
uniform int lightDirectional[MAX_LIGHTS];
uniform vec3 lightColor[MAX_LIGHTS];
uniform vec3 lightDirection[MAX_LIGHTS];
uniform vec3 lightPosition[MAX_LIGHTS];
uniform float lightRange[MAX_LIGHTS];
uniform float checkerTile;
uniform vec4 checkerColor;
void main()
{
    vec4 base = texture(texture0, fragTexCoord)*colDiffuse*fragColor;
    if (checkerTile > 0.0) {
        vec2 cell = floor(fragPosition.xz/checkerTile);
        base = mix(base, checkerColor, mod(cell.x + cell.y, 2.0));
    }

    // A mesh with no normals gets a zero one: treat it as facing up
    // rather than dividing by zero.
    vec3 n = length(fragNormal) > 0.0001 ? normalize(fragNormal) : vec3(0.0, 1.0, 0.0);
    vec3 light = ambient;
    for (int i = 0; i < lightCount; ++i) {
        if (lightDirectional[i] == 1) {
            light += lightColor[i]*max(dot(n, -normalize(lightDirection[i])), 0.0);
        } else {
            vec3 toLight = lightPosition[i] - fragPosition;
            float dist = length(toLight);
            float fade = clamp(1.0 - dist/max(lightRange[i], 0.0001), 0.0, 1.0);
            light += lightColor[i]*max(dot(n, toLight/max(dist, 0.0001)), 0.0)*fade*fade;
        }
    }
    finalColor = vec4(base.rgb*light, base.a);
}
