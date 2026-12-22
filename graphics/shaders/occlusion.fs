#version 330
// Solypengine ambient occlusion: how much of what is around each point of the
// picture is in its way, from the depth alone. 1: nothing. At half the
// picture's size, over a 4x4 pattern that post.fs averages out.
out vec4 finalColor;

uniform sampler2D depthMap;
uniform vec2 halfSize; // of the picture, a unit ahead
uniform vec2 planes;   // near, far
uniform float radius;  // world units

float depthAt(vec2 at)
{
    float z = textureLod(depthMap, at, 0.0).r*2.0 - 1.0;
    return 2.0*planes.x*planes.y/(planes.y + planes.x - z*(planes.y - planes.x));
}
// At the middle of a texel: the depth read is that point's, not another's.
vec3 placeAt(vec2 at)
{
    vec2 size = vec2(textureSize(depthMap, 0));
    at = (floor(at*size) + 0.5)/size;
    float depth = depthAt(at);
    return vec3((at*2.0 - 1.0)*halfSize*depth, -depth);
}

void main()
{
    vec2 texel = 1.0/vec2(textureSize(depthMap, 0));
    // Not fragTexCoord: half as many pixels, it falls between two texels.
    vec2 center = (floor(gl_FragCoord.xy)*2.0 + 0.5)*texel;
    vec3 here = placeAt(center);
    if (-here.z > planes.y*0.5) {
        finalColor = vec4(1.0);
        return;
    }
    // Across an edge the slope means nothing: the side that changes least.
    vec3 right = placeAt(center + vec2(texel.x, 0.0)) - here;
    vec3 left = here - placeAt(center - vec2(texel.x, 0.0));
    vec3 above = placeAt(center + vec2(0.0, texel.y)) - here;
    vec3 below = here - placeAt(center - vec2(0.0, texel.y));
    vec3 normal = normalize(cross(abs(right.z) < abs(left.z) ? right : left, abs(above.z) < abs(below.z) ? above : below));

    ivec2 cell = ivec2(gl_FragCoord.xy) & 3;
    float turn = float((cell.x*5 + cell.y*7 + cell.x*cell.y*3) & 15)/16.0;
    vec2 reach = radius/(halfSize*2.0*-here.z);
    reach *= min(1.0, 0.2/max(reach.x, 0.0001)); // up close: no farther than that, to stay quick

    const int kSamples = 10;
    float hidden = 0.0;
    for (int i = 0; i < kSamples; ++i) {
        float away = (float(i) + 0.5 + turn*0.5)/float(kSamples);
        float angle = (float(i)*2.3999632 + turn*6.2831853);
        vec3 other = placeAt(center + vec2(cos(angle), sin(angle))*reach*away) - here;
        float far = dot(other, other);
        float up = dot(other, normal) - 0.006*-here.z;
        hidden += max(up, 0.0)/sqrt(far + 1.0)*max(1.0 - far/(radius*radius), 0.0);
    }
    finalColor = vec4(vec3(clamp(1.0 - hidden*2.4/float(kSamples), 0.0, 1.0)), 1.0);
}
