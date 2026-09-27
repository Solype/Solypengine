#version 330
// bullethell - dissolve: a dying robot breaking up into glowing embers.
// Set on the robot through a components3d::Material by EnemyDeathSystem,
// which drives `progress` from 0 (intact) to 1 (gone).
//
// Lit and fogged like everything else through the engine's lighting
// library; only what's specific to the effect lives here. The vertex
// stage is the engine's (ShaderAsset with no vertex path), so the robot
// stays skinned and keeps playing its death animation while it dissolves.
#include "lighting.glsl"

in vec3 fragPosition;
in vec3 fragNormal;
in vec2 fragTexCoord;
in vec4 fragColor;
out vec4 finalColor;

uniform sampler2D texture0;
uniform vec4 colDiffuse;

uniform float progress;
uniform vec3 edgeColor;

float hash(vec3 p)
{
    p = fract(p*0.3183099 + 0.1);
    p *= 17.0;
    return fract(p.x*p.y*p.z*(p.x + p.y + p.z));
}

// Smooth 3D value noise in [0, 1].
float noise(vec3 x)
{
    vec3 i = floor(x);
    vec3 f = fract(x);
    f = f*f*(3.0 - 2.0*f);
    return mix(mix(mix(hash(i + vec3(0, 0, 0)), hash(i + vec3(1, 0, 0)), f.x),
                   mix(hash(i + vec3(0, 1, 0)), hash(i + vec3(1, 1, 0)), f.x), f.y),
               mix(mix(hash(i + vec3(0, 0, 1)), hash(i + vec3(1, 0, 1)), f.x),
                   mix(hash(i + vec3(0, 1, 1)), hash(i + vec3(1, 1, 1)), f.x), f.y), f.z);
}

void main()
{
    // Everything under the threshold is gone; the threshold sweeps from
    // just below 0 to just above 1 so both ends are clean.
    float n = noise(fragPosition*0.35);
    float threshold = progress*1.1 - 0.05;
    if (n < threshold)
        discard;

    vec4 base = texture(texture0, fragTexCoord)*colDiffuse*fragColor;
    vec3 color = solyShade(base.rgb, fragNormal, fragPosition);

    // A hot rim right at the edge of what's burning away.
    float rim = 1.0 - smoothstep(0.0, 0.08, n - threshold);
    color = mix(color, edgeColor*2.5, rim*step(0.001, progress));

    finalColor = vec4(solyFog(color, fragPosition), base.a);
}
