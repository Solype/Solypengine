#version 330
// Solypengine last pass over the 3D world, before the 2D: ambient occlusion
// and the rays of the sun (occlusion.fs), jagged edges smoothed (FXAA), what is
// bright glowing (bloom.fs), its colors, darker corners.
in vec2 fragTexCoord;
out vec4 finalColor;

uniform sampler2D texture0;
uniform sampler2D depthMap;
uniform sampler2D occlusionMap;
uniform vec2 planes;
uniform float occlusion; // strength, 0: none
uniform vec3 rays; // their color, 0: none
uniform sampler2D bloomMap;
uniform float bloom; // 0: none
uniform float saturation;
uniform float contrast;
uniform float vignette;
uniform float monochrome; // 0: the colors as they are
uniform vec3 tint;
uniform float grain;
uniform float time;
uniform float smoothing; // 1: jagged edges smoothed
uniform vec2 fog; // where what is hidden doesn't show any more

float depthAt(vec2 at)
{
    float z = textureLod(depthMap, at, 0.0).r*2.0 - 1.0;
    return 2.0*planes.x*planes.y/(planes.y + planes.x - z*(planes.y - planes.x));
}

float lightOf(vec3 color) { return dot(color, vec3(0.299, 0.587, 0.114)); }

vec3 smoothed(vec2 at)
{
    vec2 texel = 1.0/vec2(textureSize(texture0, 0));
    vec3 here = texture(texture0, at).rgb;
    float middle = lightOf(here);
    float nw = lightOf(texture(texture0, at + vec2(-1.0, 1.0)*texel).rgb);
    float ne = lightOf(texture(texture0, at + vec2(1.0, 1.0)*texel).rgb);
    float sw = lightOf(texture(texture0, at + vec2(-1.0, -1.0)*texel).rgb);
    float se = lightOf(texture(texture0, at + vec2(1.0, -1.0)*texel).rgb);
    float low = min(middle, min(min(nw, ne), min(sw, se)));
    float high = max(middle, max(max(nw, ne), max(sw, se)));
    if (high - low < max(0.04, high*0.11))
        return here;
    vec2 along = vec2((nw + ne) - (sw + se), (nw + sw) - (ne + se));
    float least = 1.0/(min(abs(along.x), abs(along.y)) + max((nw + ne + sw + se)*0.03125, 0.0078125));
    along = clamp(along*least, -8.0, 8.0)*texel;
    vec3 inner = 0.5*(texture(texture0, at - along/6.0).rgb + texture(texture0, at + along/6.0).rgb);
    vec3 outer = inner*0.5 + 0.25*(texture(texture0, at - along*0.5).rgb + texture(texture0, at + along*0.5).rgb);
    float light = lightOf(outer);
    return light < low || light > high ? inner : outer;
}

void main()
{
    vec3 color = smoothing > 0.5 ? smoothed(fragTexCoord) : texture(texture0, fragTexCoord).rgb;
    if (occlusion > 0.0 || rays != vec3(0.0)) {
        // The 4x4 pattern averaged, over what is at the same distance.
        vec2 texel = 1.0/vec2(textureSize(occlusionMap, 0));
        float here = depthAt(fragTexCoord);
        vec2 sum = vec2(0.0);
        float weights = 0.0001;
        for (int x = 0; x < 4; ++x) {
            for (int y = 0; y < 4; ++y) {
                vec2 at = fragTexCoord + (vec2(x, y) - 1.5)*texel;
                float weight = max(1.0 - abs(depthAt(at) - here)/(0.03*here + 1.0), 0.0) + 0.0005;
                sum += textureLod(occlusionMap, at, 0.0).rg*weight;
                weights += weight;
            }
        }
        float seen = 1.0 - clamp((here - fog.x)/max(fog.y - fog.x, 0.001), 0.0, 1.0);
        sum /= weights;
        color *= mix(1.0, sum.r, occlusion*seen);
        color += (1.0 - color)*rays*sum.g;
    }
    if (bloom > 0.0)
        color += (1.0 - color)*min(textureLod(bloomMap, fragTexCoord, 0.0).rgb*bloom, 1.0);
    if (saturation != 1.0 || contrast != 1.0) {
        color = max(mix(vec3(lightOf(color)), color, saturation), 0.0);
        // Around the middle, the black and the white where they are.
        color = mix(color, color*color*(3.0 - 2.0*color), contrast - 1.0);
    }
    if (monochrome > 0.0) {
        // Grains of two pixels, others many times a second.
        vec2 at = floor(gl_FragCoord.xy*0.5) + floor(mod(time, 60.0)*24.0)*vec2(37.0, 17.0);
        float noise = fract(sin(dot(mod(at, 1013.0), vec2(12.9898, 78.233)))*43758.5453) - 0.5;
        float light = clamp(lightOf(color) + noise*grain, 0.0, 1.0);
        color = mix(color, mix(tint*light, vec3(light), light*light*0.6), monochrome);
    }
    vec2 off = fragTexCoord - 0.5;
    color *= 1.0 - vignette*smoothstep(0.12, 0.5, dot(off, off));
    // Less than one step of color, so a gradient shows no bands.
    color += (fract(52.9829189*fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5)/255.0;
    finalColor = vec4(color, 1.0);
}
