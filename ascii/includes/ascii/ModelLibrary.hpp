#pragma once

#include "graphics/RenderId.hpp"
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_precision.hpp>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace renderer {

// The glTF models (.glb/.gltf) the ASCII renderer draws: triangles with
// their material's base color, skinned on the CPU and posed at any time of
// any of the file's animations (clip indices in file order, like raylib's).
class ModelLibrary {
public:
    struct Triangle {
        std::uint32_t vertices[3];
        glm::vec3 color;
    };

    struct Model {
        // Model space (y up); a vertex without weights doesn't move.
        std::vector<glm::vec3> positions;
        std::vector<glm::vec3> normals;
        std::vector<glm::u16vec4> joints;
        std::vector<glm::vec4> weights;
        std::vector<Triangle> triangles;
        // The bind pose's bounds.
        glm::vec3 low{ 0.0f };
        glm::vec3 high{ 0.0f };

        // Skeleton: every node of the file, joints as node indices.
        struct Node {
            int parent = -1;
            glm::vec3 translation{ 0.0f };
            glm::quat rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
            glm::vec3 scale{ 1.0f };
        };
        std::vector<Node> nodes;
        std::vector<int> joint_nodes;
        std::vector<glm::mat4> inverse_binds;

        struct Channel {
            enum class Path { Translation, Rotation, Scale };
            int node;
            Path path;
            bool step;
            std::vector<float> times;
            std::vector<glm::vec4> values; // a rotation is (x, y, z, w)
        };
        struct Animation {
            float duration = 0.0f;
            std::vector<Channel> channels;
        };
        std::vector<Animation> animations;
    };

    // Loads `path` as asset `id`; logs and keeps nothing on failure.
    void load(AssetId id, std::string const& path);
    Model const* find(AssetId id) const;

    // The model's vertices at `time` seconds into animation `clip`
    // (looping, or holding its last pose), or in its bind pose for clip < 0.
    static void pose(Model const& model, int clip, float time, bool looping,
        std::vector<glm::vec3>& positions, std::vector<glm::vec3>& normals);

private:
    std::unordered_map<AssetId, Model> _models;
};

}
