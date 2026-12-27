#version 330
// Solypengine lit shader - fragment stage, used for every 3D draw without
// a custom Material. Base color (texture * material * vertex color), an
// optional world-space checkerboard (planes), then the shared lighting
// and fog from lighting.glsl.
//
// A good starting point for a custom shader: copy it, keep the #include,
// change what happens to `base` (or after solyShade). Hot-reloaded in
// Debug builds, like everything in graphics/shaders/.
#include "lighting.glsl"
#include "surface.glsl"

in vec3 fragPosition;
in vec3 fragNormal;
in vec2 fragTexCoord;
in vec4 fragColor;
in vec3 fragLocal;
flat in vec3 fragHalf;
out vec4 finalColor;

uniform sampler2D texture0;
uniform vec4 colDiffuse;

uniform float checkerTile;
uniform vec4 checkerColor;
uniform int surfaceKind; // renderer::Surface

void main()
{
    vec4 base = texture(texture0, fragTexCoord)*colDiffuse*fragColor;
    if (checkerTile > 0.0) {
        vec2 cell = floor(fragPosition.xz/checkerTile);
        base = mix(base, checkerColor, mod(cell.x + cell.y, 2.0));
    }

    if (surfaceKind == SOLY_GLOW) {
        finalColor = vec4(solyFog(base.rgb, fragPosition), base.a);
        return;
    }

    vec3 normal = fragNormal;
    float shine = 1.0;
    vec3 side = vec3(0.0);
    // The normal in the same axes: which side of the box this is.
    if (surfaceKind == SOLY_PLANKS || detailed == 1)
        side = normalize(cross(dFdx(fragLocal), dFdy(fragLocal)));
    if (surfaceKind == SOLY_PLANKS) {
        solySurface(surfaceKind, fragLocal, side, base.rgb, side, shine);
    } else if (surfaceKind > 0) {
        normal = normalize(normal);
        solySurface(surfaceKind, fragPosition, normal, base.rgb, normal, shine);
    }
    if (detailed == 1 && fragHalf.x > 0.0) {
        normal = normalize(normal);
        solyBox(surfaceKind, fragLocal, fragHalf, side, fragPosition, base.rgb, normal);
    }
    if (detailed == 1 && surfaceKind == 0 && fragHalf.x <= 0.0)
        solyModel(fragLocal, side, base.rgb);
    vec3 color = solyShade(base.rgb, normal, fragPosition, shine, solySmooth(surfaceKind));
    finalColor = vec4(solyFog(color, fragPosition), base.a);
}
