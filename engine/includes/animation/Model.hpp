#pragma once

#include "graphics/AssetStore.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// Models as the simulation knows them, without a renderer nor a GPU: the
// skeleton, its animations and the triangles of a glTF file (.glb, .gltf).
// A dedicated server has them too.
namespace anim {

// A bone's place relative to its parent's.
struct BonePose {
    glm::vec3 translation{ 0.0f };
    glm::quat rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
    glm::vec3 scale{ 1.0f };
};

// One per bone of a Model, in its order.
using LocalPose = std::vector<BonePose>;

// What a file holds, in its own space (Y up, its own unit). Never changes
// once loaded.
struct Model {
    // Every node of the file, those that deform nothing too: one added to a
    // hand in Blender says where a weapon goes.
    struct Bone {
        std::string name;
        int parent = -1;
        BonePose rest;
    };
    std::vector<Bone> bones;
    // Their indices, a parent always before its children.
    std::vector<int> parents_first;

    // Those the skin follows, in the order the vertices name them, and
    // what brings a vertex into each one's space.
    std::vector<int> joints;
    std::vector<glm::mat4> inverse_binds;
    // The same from where each is at rest, for a renderer whose vertices are
    // already there (raylib's).
    std::vector<glm::mat4> inverse_rests;

    struct Channel {
        enum class Path { Translation, Rotation, Scale };
        int bone = 0;
        Path path = Path::Translation;
        // Holds each key until the next.
        bool step = false;
        std::vector<float> times;
        std::vector<glm::vec4> values; // a rotation is (x, y, z, w)
    };
    struct Clip {
        std::string name;
        float duration = 0.0f;
        std::vector<Channel> channels;
    };
    // In the file's order: components3d::SkeletalAnimation::clip.
    std::vector<Clip> clips;

    struct Triangle {
        std::uint32_t vertices[3];
        glm::vec3 color; // its material's
    };
    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    // Up to four joints each. No weight: it doesn't follow the skeleton.
    std::vector<glm::uvec4> vertex_joints;
    std::vector<glm::vec4> vertex_weights;
    std::vector<Triangle> triangles;
    // The box around it all, at rest.
    glm::vec3 low{ 0.0f };
    glm::vec3 high{ 0.0f };

    // -1 if there is none. Those the skin follows first: a mesh often has
    // the name of its bone.
    int find_bone(std::string_view name) const;
    int find_clip(std::string_view name) const;
};

// Reads a file, one built into the executable first (EmbeddedFiles.hpp).
// Null, and why in `error`, if it can't be.
// shortcut: one skin per file, the first; cubic keys played as straight
// lines; no sparse nor compressed data.
std::shared_ptr<Model const> load_model(std::string const& path, std::string& error);
// The same from a file's bytes; `directory`: where the files it names are.
std::shared_ptr<Model const> parse_model(std::string_view bytes, std::string const& directory, std::string& error);

// --- Poses ---

// The bones at `time` seconds in `clip`: again from the start once over, or
// held at the end. At rest where the clip says nothing, or if there is none.
void sample_clip(Model const& model, int clip, float time, bool looping, LocalPose& pose);
// `pose` brought closer to `other`, by `weight` (0: not at all, 1: all the
// way). `only`: the bones concerned, all if empty.
void blend_pose(LocalPose& pose, LocalPose const& other, float weight, std::vector<bool> const& only = {});
// `bone` and everything attached to it, for blend_pose.
std::vector<bool> bones_under(Model const& model, int bone);
// Where each bone is in the model.
void place_bones(Model const& model, LocalPose const& pose, std::vector<glm::mat4>& bones);
// What moves the vertices: one per joint, from place_bones'.
void skin_matrices(Model const& model, std::vector<glm::mat4> const& bones, std::vector<glm::mat4>& skin);
// The vertices once moved.
void skin_vertices(Model const& model, std::vector<glm::mat4> const& skin, std::vector<glm::vec3>& positions,
    std::vector<glm::vec3>& normals);

// Resource: the files read so far, each once.
class Models {
public:
    // Null if it can't be read (said once on stderr).
    std::shared_ptr<Model const> load(std::string const& path);
    // A components3d::MeshRenderer's model.
    std::shared_ptr<Model const> find(renderer::AssetId id, assets::AssetStore const& store);

private:
    std::unordered_map<std::string, std::shared_ptr<Model const>> _models;
};

}
