#version 330
// Solypengine lit shader - vertex stage for instanced draws (see
// RaylibRenderer::draw_cubes_instanced and draw_models_instanced): many
// copies of one mesh in one draw call, each placed by its own
// instanceTransform (a per-instance attribute) instead of matModel.
// Paired with lit.fs for the real pass and depth.fs for the shadow pass,
// like lit.vs.
//
// instanceTransform sits at a fixed location (10..13), past every one
// raylib binds itself, so the lit and depth programs agree on it.
//
// instanceExtras == 1 (models): the matrix's bottom row, always
// (0, 0, 0, 1) for a placement, carries the instance's own data instead:
//   x: index of its pose's first bone matrix in boneTexture
//   y: its tint's red, green and blue, packed (r * 65536 + g * 256 + b)
//   z: its tint's alpha (0..255)
// boneTexture holds every precomputed pose of the model's clips (see
// RaylibRenderer::load_model): each bone matrix is 4 texels in a row, its
// columns.
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;
in vec4 vertexBoneIds;
in vec4 vertexBoneWeights;
layout(location = 10) in mat4 instanceTransform;
uniform mat4 mvp; // view * projection here: the model part is per instance
uniform int instanceExtras;
uniform int useSkinning;
uniform sampler2D boneTexture;
// To the bit, whatever the fragment stage: the depth is drawn first, on its own.
invariant gl_Position;
out vec3 fragPosition;
out vec3 fragNormal;
out vec2 fragTexCoord;
out vec4 fragColor;
out vec3 fragLocal;
flat out vec3 fragHalf; // a box's size, halved; 0 for a model

mat4 boneMatrix(int index)
{
    int texel = index*4;
    int width = textureSize(boneTexture, 0).x;
    ivec2 at = ivec2(texel % width, texel / width);
    return mat4(
        texelFetch(boneTexture, at, 0),
        texelFetch(boneTexture, at + ivec2(1, 0), 0),
        texelFetch(boneTexture, at + ivec2(2, 0), 0),
        texelFetch(boneTexture, at + ivec2(3, 0), 0));
}

void main()
{
    mat4 model = instanceTransform;
    vec4 position = vec4(vertexPosition, 1.0);
    vec4 normal = vec4(vertexNormal, 0.0);
    vec4 tint = vec4(1.0);
    if (instanceExtras == 1) {
        vec4 extras = vec4(model[0][3], model[1][3], model[2][3], model[3][3]);
        model[0][3] = 0.0;
        model[1][3] = 0.0;
        model[2][3] = 0.0;
        model[3][3] = 1.0;
        int rgb = int(round(extras.y)); // exact integers, up to 2^24 - 1 (white)
        tint = vec4(float((rgb >> 16) & 255), float((rgb >> 8) & 255), float(rgb & 255), extras.z)/255.0;
        if (useSkinning == 1) {
            int first = int(round(extras.x));
            mat4 skin =
                vertexBoneWeights.x*boneMatrix(first + int(vertexBoneIds.x)) +
                vertexBoneWeights.y*boneMatrix(first + int(vertexBoneIds.y)) +
                vertexBoneWeights.z*boneMatrix(first + int(vertexBoneIds.z)) +
                vertexBoneWeights.w*boneMatrix(first + int(vertexBoneIds.w));
            position = skin*position;
            normal = skin*normal;
        }
    }
    vec4 world = model*position;
    fragPosition = world.xyz;
    fragLocal = vertexPosition*vec3(length(model[0].xyz), length(model[1].xyz), length(model[2].xyz));
    fragHalf = instanceExtras == 1 ? vec3(0.0) : 0.5*vec3(length(model[0].xyz), length(model[1].xyz), length(model[2].xyz));
    // The transposed inverse, of what turns and stretches along its own axes only.
    mat3 turned = mat3(model);
    fragNormal = turned*(normal.xyz/max(vec3(dot(turned[0], turned[0]), dot(turned[1], turned[1]), dot(turned[2], turned[2])), 1e-12));
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor*tint;
    gl_Position = mvp*world;
}
