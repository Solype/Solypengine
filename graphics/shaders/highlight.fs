#version 330
// Solypengine highlight pass - fragment stage (components3d::Highlight).
// Paired with lit.vs. One color whatever the light, strong at the edges and
// thinner in the middle: a shape that reads through a wall.
in vec3 fragPosition;
in vec3 fragNormal;
uniform vec3 viewPosition;
uniform vec4 highlightColor;
out vec4 finalColor;
void main()
{
    float facing = abs(dot(normalize(fragNormal), normalize(viewPosition - fragPosition)));
    finalColor = vec4(highlightColor.rgb, highlightColor.a*mix(1.0, 0.45, smoothstep(0.1, 0.8, facing)));
}
