#version 330
// Solypengine sky: behind the 3D world when Environment::sky is on. From the
// fog's color at the horizon to Environment::sky_color above, the sun where
// the first directional light comes from, and slow clouds.
#include "surface.glsl"

in vec2 fragTexCoord;
out vec4 finalColor;

uniform vec3 viewForward;
uniform vec3 viewRight; // as wide as half the picture, a unit ahead
uniform vec3 viewUp;
uniform vec3 horizonColor;
uniform vec3 skyColor;
uniform vec3 sunDirection; // towards it
uniform vec3 sunColor;
uniform vec3 cloudColor;
uniform float time;

void main()
{
    vec2 at = fragTexCoord*2.0 - 1.0;
    vec3 way = normalize(viewForward + viewRight*at.x + viewUp*at.y);
    float height = max(way.y, 0.0);
    vec3 color = mix(horizonColor, skyColor, 1.0 - pow(1.0 - height, 3.0));

    float toSun = max(dot(way, sunDirection), 0.0);
    color += sunColor*(pow(toSun, 8.0)*0.10 + pow(toSun, 90.0)*0.25);
    if (way.y > 0.01) {
        vec2 p = way.xz/(way.y + 0.12)*1.6 + time*0.004;
        float cloud = smoothstep(0.52, 0.80, solyClouds(p) + 0.18*solyNoise(p*9.0) - 0.06);
        color = mix(color, mix(cloudColor, sunColor, 0.25), cloud*0.75*smoothstep(0.02, 0.25, way.y));
    }
    color = mix(color, vec3(1.0, 0.98, 0.92), smoothstep(0.9994, 0.9997, toSun));
    finalColor = vec4(color, 1.0);
}
