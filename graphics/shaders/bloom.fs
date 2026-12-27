#version 330
// Solypengine bloom: what is nearly white of the picture, then blurred one way and
// the other; post.fs adds it. At an eighth of the picture's size.
in vec2 fragTexCoord;
out vec4 finalColor;

uniform sampler2D texture0;
uniform vec2 along; // the way it is blurred, a texel long; 0: what is bright, picked

void main()
{
    vec3 sum = vec3(0.0);
    if (along == vec2(0.0)) {
        vec2 texel = 1.0/vec2(textureSize(texture0, 0));
        for (int x = 0; x < 4; ++x)
            for (int y = 0; y < 4; ++y) {
                vec3 color = textureLod(texture0, fragTexCoord + (vec2(x, y) - 1.5)*2.0*texel, 0.0).rgb;
                sum += color*smoothstep(0.86, 1.0, dot(color, vec3(0.35, 0.5, 0.15)));
            }
        finalColor = vec4(sum/16.0, 1.0);
        return;
    }
    // Between two texels each: 13 of them.
    const float at[4] = float[4](0.0, 1.4585, 3.4039, 5.3518);
    const float part[4] = float[4](0.1100, 0.2069, 0.1540, 0.0841);
    sum = textureLod(texture0, fragTexCoord, 0.0).rgb*part[0];
    for (int i = 1; i < 4; ++i)
        sum += (textureLod(texture0, fragTexCoord + along*at[i], 0.0).rgb + textureLod(texture0, fragTexCoord - along*at[i], 0.0).rgb)*part[i];
    finalColor = vec4(sum, 1.0);
}
