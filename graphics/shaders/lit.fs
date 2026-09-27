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

in vec3 fragPosition;
in vec3 fragNormal;
in vec2 fragTexCoord;
in vec4 fragColor;
out vec4 finalColor;

uniform sampler2D texture0;
uniform vec4 colDiffuse;

uniform float checkerTile;
uniform vec4 checkerColor;

void main()
{
    vec4 base = texture(texture0, fragTexCoord)*colDiffuse*fragColor;
    if (checkerTile > 0.0) {
        vec2 cell = floor(fragPosition.xz/checkerTile);
        base = mix(base, checkerColor, mod(cell.x + cell.y, 2.0));
    }

    vec3 color = solyShade(base.rgb, fragNormal, fragPosition);
    finalColor = vec4(solyFog(color, fragPosition), base.a);
}
