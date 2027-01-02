#version 330
// Solypengine: the 3D world, drawn smaller than the screen (Environment::render_scale),
// brought to its size. A Catmull-Rom curve between the pixels, in five readings: sharper
// than a plain blend, without going past the colors around.
in vec2 fragTexCoord;
out vec4 finalColor;

uniform sampler2D texture0;

void main()
{
    vec2 size = vec2(textureSize(texture0, 0));
    vec2 at = fragTexCoord*size;
    vec2 middle = floor(at - 0.5) + 0.5;
    vec2 f = at - middle;
    vec2 w0 = f*(-0.5 + f*(1.0 - 0.5*f));
    vec2 w1 = 1.0 + f*f*(-2.5 + 1.5*f);
    vec2 w2 = f*(0.5 + f*(2.0 - 1.5*f));
    vec2 w3 = f*f*(-0.5 + 0.5*f);
    vec2 w12 = w1 + w2;
    vec2 t0 = (middle - 1.0)/size, t12 = (middle + w2/w12)/size, t3 = (middle + 2.0)/size;
    vec3 a = textureLod(texture0, vec2(t12.x, t0.y), 0.0).rgb, b = textureLod(texture0, vec2(t0.x, t12.y), 0.0).rgb;
    vec3 c = textureLod(texture0, t12, 0.0).rgb;
    vec3 d = textureLod(texture0, vec2(t3.x, t12.y), 0.0).rgb, e = textureLod(texture0, vec2(t12.x, t3.y), 0.0).rgb;
    float wa = w12.x*w0.y, wb = w0.x*w12.y, wc = w12.x*w12.y, wd = w3.x*w12.y, we = w12.x*w3.y;
    vec3 color = (a*wa + b*wb + c*wc + d*wd + e*we)/(wa + wb + wc + wd + we);
    vec3 low = min(c, min(min(a, b), min(d, e))), high = max(c, max(max(a, b), max(d, e)));
    finalColor = vec4(clamp(color, low, high), 1.0);
}
