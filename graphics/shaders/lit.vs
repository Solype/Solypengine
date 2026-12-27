#version 330
// Solypengine lit shader - vertex stage. Used for every 3D draw (see
// RaylibRenderer): skinning (useSkinning) + world-space position/normal
// for the fragment stage's lighting. Attribute/uniform names are rlgl's
// defaults, so raylib fills mvp/matModel/matNormal/boneMatrices itself.
//
// Edited live: in Debug builds the renderer reads this very file and
// reloads it on save (a compile error keeps the previous version running,
// see the log). Release builds read the copy shipped in ./renderers/shaders.
#define MAX_BONE_NUM 128
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;
in vec4 vertexBoneIds;
in vec4 vertexBoneWeights;
uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;
uniform mat4 boneMatrices[MAX_BONE_NUM];
uniform int useSkinning;
out vec3 fragPosition;
out vec3 fragNormal;
out vec2 fragTexCoord;
out vec4 fragColor;
out vec3 fragLocal; // in the model's own axes, at rest, at its size (surface.glsl)
flat out vec3 fragHalf; // see lit_instanced.vs
void main()
{
    vec4 position = vec4(vertexPosition, 1.0);
    vec4 normal = vec4(vertexNormal, 0.0);
    if (useSkinning == 1) {
        mat4 skin =
            vertexBoneWeights.x*boneMatrices[int(vertexBoneIds.x)] +
            vertexBoneWeights.y*boneMatrices[int(vertexBoneIds.y)] +
            vertexBoneWeights.z*boneMatrices[int(vertexBoneIds.z)] +
            vertexBoneWeights.w*boneMatrices[int(vertexBoneIds.w)];
        position = skin*position;
        normal = skin*normal;
    }
    fragPosition = vec3(matModel*position);
    fragNormal = vec3(matNormal*normal);
    fragLocal = vertexPosition*vec3(length(matModel[0].xyz), length(matModel[1].xyz), length(matModel[2].xyz));
    fragHalf = vec3(0.0);
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    gl_Position = mvp*position;
}
