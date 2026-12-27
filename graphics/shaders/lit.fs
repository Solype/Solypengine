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
// Its photo, if there is one (Environment::surface_pictures): how wide it is, in
// world units, 0 without; how deep its relief is.
uniform sampler2D surfacePicture;
uniform sampler2D surfaceRelief;
uniform float surfaceWide;
uniform float surfaceDeep;

// As solySurface, from the photo. `toEye`: from there to the eye, in the axes of
// `at`; none: its relief stays flat.
void solyPhoto(vec3 at, vec3 facing, vec3 toEye, inout vec3 color, inout vec3 normal, inout float shine)
{
    vec3 side = abs(facing);
    vec3 across = vec3(1.0, 0.0, 0.0);
    vec3 up = vec3(0.0, 0.0, 1.0);
    if (side.y < max(side.x, side.z)) {
        across = side.x > side.z ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
        up = vec3(0.0, 1.0, 0.0);
    }
    vec2 p = vec2(dot(at, across), dot(at, up));
    // The pictures go down.
    vec2 uv = p*vec2(1.0, -1.0)/surfaceWide;
    vec2 stepX = dFdx(uv), stepY = dFdy(uv);

    // Up close, what is seen is where the eye's way meets the relief.
    float away = length(toEye);
    float deep = surfaceDeep*clamp(1.5 - away/400.0, 0.0, 1.0);
    if (detailed == 1 && deep > 0.0 && away > 0.0) {
        vec2 way = -vec2(dot(toEye, across), -dot(toEye, up))/max(abs(dot(toEye, facing)), 0.25*away)*deep/surfaceWide;
        const float kSteps = 8.0;
        float over = 1.0, before = 0.0;
        for (float i = 0.0; i <= kSteps; i += 1.0) {
            float down = i/kSteps;
            float under = 1.0 - textureGrad(surfaceRelief, uv + way*down, stepX, stepY).b;
            over = under - down;
            if (over <= 0.0) {
                uv += way*(down - (i > 0.0 ? over/(over - before)/kSteps : 0.0));
                break;
            }
            before = over;
        }
    }
    vec3 tone = textureGrad(surfacePicture, uv, stepX, stepY).rgb*2.0;
    vec3 relief = textureGrad(surfaceRelief, uv, stepX, stepY).rgb;
    // Large stains of its own, for it not to look the same every few steps.
    color *= tone*(0.75 + 0.24*solyNoise(p*0.009 + facing.xz*7.0));
    shine *= 0.35 + 0.9*relief.b*min(tone.g, 1.3);
    vec2 slope = relief.rg*2.0 - 1.0;
    normal = normalize(normal + across*slope.x + up*slope.y);
    if (detailed == 1)
        color *= 0.80 + 0.26*relief.b;
}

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
        if (surfaceWide > 0.0)
            solyPhoto(fragLocal, side, vec3(0.0), base.rgb, side, shine);
        else
            solySurface(surfaceKind, fragLocal, side, base.rgb, side, shine);
    } else if (surfaceKind > 0) {
        normal = normalize(normal);
        if (surfaceWide > 0.0)
            solyPhoto(fragPosition, normal, viewPosition - fragPosition, base.rgb, normal, shine);
        else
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
