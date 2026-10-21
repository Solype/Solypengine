#include "ascii/ModelLibrary.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>

#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

namespace renderer {

namespace {

using Model = ModelLibrary::Model;

glm::mat4 node_matrix(Model::Node const& node)
{
    return glm::translate(glm::mat4(1.0f), node.translation) * glm::mat4_cast(node.rotation)
        * glm::scale(glm::mat4(1.0f), node.scale);
}

// A channel's value at `time` (within its keyframes, clamped outside).
glm::vec4 sample(Model::Channel const& channel, float time)
{
    auto const next = std::upper_bound(channel.times.begin(), channel.times.end(), time);
    if (next == channel.times.begin())
        return channel.values.front();
    if (next == channel.times.end())
        return channel.values.back();
    auto const i = static_cast<std::size_t>(next - channel.times.begin());
    glm::vec4 const& a = channel.values[i - 1];
    glm::vec4 const& b = channel.values[i];
    if (channel.step)
        return a;
    float const span = channel.times[i] - channel.times[i - 1];
    float const t = span > 0.0f ? (time - channel.times[i - 1]) / span : 0.0f;
    if (channel.path != Model::Channel::Path::Rotation)
        return glm::mix(a, b, t);
    glm::quat const q = glm::slerp(glm::quat(a.w, a.x, a.y, a.z), glm::quat(b.w, b.x, b.y, b.z), t);
    return { q.x, q.y, q.z, q.w };
}

}

void ModelLibrary::load(AssetId id, std::string const& path)
{
    cgltf_options options{};
    cgltf_data *data = nullptr;
    if (cgltf_parse_file(&options, path.c_str(), &data) != cgltf_result_success
        || cgltf_load_buffers(&options, data, path.c_str()) != cgltf_result_success) {
        std::fprintf(stderr, "ASCII renderer: can't load model '%s'\n", path.c_str());
        cgltf_free(data);
        return;
    }
    auto node_index = [data](cgltf_node const* node) { return static_cast<int>(node - data->nodes); };

    Model model;
    model.nodes.resize(data->nodes_count);
    for (cgltf_size i = 0; i < data->nodes_count; ++i) {
        cgltf_node const& source = data->nodes[i];
        Model::Node& node = model.nodes[i];
        node.parent = source.parent ? node_index(source.parent) : -1;
        // shortcut: a node given as a matrix keeps the identity (glTF
        // exporters write TRS for animated nodes); decompose it if needed.
        if (source.has_translation)
            node.translation = glm::make_vec3(source.translation);
        if (source.has_rotation)
            node.rotation = glm::quat(source.rotation[3], source.rotation[0], source.rotation[1], source.rotation[2]);
        if (source.has_scale)
            node.scale = glm::make_vec3(source.scale);
    }

    // shortcut: one skin per model (the first one used), as for raylib.
    cgltf_skin const* skin = nullptr;
    for (cgltf_size i = 0; i < data->nodes_count && !skin; ++i)
        if (data->nodes[i].mesh && data->nodes[i].skin)
            skin = data->nodes[i].skin;
    if (skin) {
        for (cgltf_size j = 0; j < skin->joints_count; ++j) {
            model.joint_nodes.push_back(node_index(skin->joints[j]));
            glm::mat4 inverse_bind(1.0f);
            if (skin->inverse_bind_matrices)
                cgltf_accessor_read_float(skin->inverse_bind_matrices, j, glm::value_ptr(inverse_bind), 16);
            model.inverse_binds.push_back(inverse_bind);
        }
    }

    for (cgltf_size n = 0; n < data->nodes_count; ++n) {
        cgltf_node const& node = data->nodes[n];
        if (!node.mesh)
            continue;
        bool const skinned = node.skin == skin && skin;
        // Unskinned meshes are baked where their node puts them.
        glm::mat4 world(1.0f);
        cgltf_node_transform_world(&node, glm::value_ptr(world));
        glm::mat3 const world_normals = glm::transpose(glm::inverse(glm::mat3(world)));

        for (cgltf_size p = 0; p < node.mesh->primitives_count; ++p) {
            cgltf_primitive const& primitive = node.mesh->primitives[p];
            if (primitive.type != cgltf_primitive_type_triangles)
                continue;
            cgltf_accessor const *positions = nullptr, *normals = nullptr, *joints = nullptr, *weights = nullptr;
            for (cgltf_size a = 0; a < primitive.attributes_count; ++a) {
                cgltf_attribute const& attribute = primitive.attributes[a];
                if (attribute.index != 0)
                    continue;
                switch (attribute.type) {
                    case cgltf_attribute_type_position: positions = attribute.data; break;
                    case cgltf_attribute_type_normal: normals = attribute.data; break;
                    case cgltf_attribute_type_joints: joints = attribute.data; break;
                    case cgltf_attribute_type_weights: weights = attribute.data; break;
                    default: break;
                }
            }
            if (!positions)
                continue;

            auto const first = static_cast<std::uint32_t>(model.positions.size());
            for (cgltf_size v = 0; v < positions->count; ++v) {
                glm::vec3 position(0.0f);
                glm::vec3 normal(0.0f, 1.0f, 0.0f);
                glm::uvec4 joint(0);
                glm::vec4 weight(0.0f);
                cgltf_accessor_read_float(positions, v, glm::value_ptr(position), 3);
                if (normals)
                    cgltf_accessor_read_float(normals, v, glm::value_ptr(normal), 3);
                if (skinned && joints && weights) {
                    cgltf_accessor_read_uint(joints, v, glm::value_ptr(joint), 4);
                    cgltf_accessor_read_float(weights, v, glm::value_ptr(weight), 4);
                } else {
                    position = glm::vec3(world * glm::vec4(position, 1.0f));
                    normal = world_normals * normal;
                }
                model.positions.push_back(position);
                model.normals.push_back(glm::normalize(normal));
                model.joints.emplace_back(joint);
                model.weights.push_back(weight);
            }

            glm::vec3 color(1.0f);
            if (primitive.material && primitive.material->has_pbr_metallic_roughness)
                color = glm::make_vec3(primitive.material->pbr_metallic_roughness.base_color_factor);
            cgltf_size const index_count = primitive.indices ? primitive.indices->count : positions->count;
            for (cgltf_size k = 0; k + 2 < index_count; k += 3) {
                Triangle triangle{ {}, color };
                for (cgltf_size c = 0; c < 3; ++c)
                    triangle.vertices[c] = first + static_cast<std::uint32_t>(primitive.indices
                        ? cgltf_accessor_read_index(primitive.indices, k + c) : k + c);
                model.triangles.push_back(triangle);
            }
        }
    }

    for (cgltf_size a = 0; a < data->animations_count; ++a) {
        cgltf_animation const& source = data->animations[a];
        Model::Animation animation;
        for (cgltf_size c = 0; c < source.channels_count; ++c) {
            cgltf_animation_channel const& channel = source.channels[c];
            if (!channel.target_node || !channel.sampler)
                continue;
            Model::Channel out;
            out.node = node_index(channel.target_node);
            int components = 3;
            switch (channel.target_path) {
                case cgltf_animation_path_type_translation: out.path = Model::Channel::Path::Translation; break;
                case cgltf_animation_path_type_rotation: out.path = Model::Channel::Path::Rotation; components = 4; break;
                case cgltf_animation_path_type_scale: out.path = Model::Channel::Path::Scale; break;
                default: continue;
            }
            cgltf_animation_sampler const& sampler = *channel.sampler;
            out.step = sampler.interpolation == cgltf_interpolation_type_step;
            // Cubic splines store (in-tangent, value, out-tangent) per key:
            // only the values are kept, played linearly.
            bool const cubic = sampler.interpolation == cgltf_interpolation_type_cubic_spline;
            for (cgltf_size k = 0; k < sampler.input->count; ++k) {
                float time = 0.0f;
                glm::vec4 value(0.0f);
                cgltf_accessor_read_float(sampler.input, k, &time, 1);
                cgltf_accessor_read_float(sampler.output, cubic ? k * 3 + 1 : k, glm::value_ptr(value), static_cast<cgltf_size>(components));
                out.times.push_back(time);
                out.values.push_back(value);
                animation.duration = std::max(animation.duration, time);
            }
            if (!out.times.empty())
                animation.channels.push_back(std::move(out));
        }
        model.animations.push_back(std::move(animation));
    }
    cgltf_free(data);

    if (model.positions.empty())
        return;
    std::vector<glm::vec3> posed;
    std::vector<glm::vec3> posed_normals;
    pose(model, -1, 0.0f, false, posed, posed_normals);
    model.low = model.high = posed.front();
    for (glm::vec3 const& p : posed) {
        model.low = glm::min(model.low, p);
        model.high = glm::max(model.high, p);
    }
    _models[id] = std::move(model);
}

ModelLibrary::Model const* ModelLibrary::find(AssetId id) const
{
    auto it = _models.find(id);
    return it == _models.end() ? nullptr : &it->second;
}

void ModelLibrary::pose(Model const& model, int clip, float time, bool looping,
    std::vector<glm::vec3>& positions, std::vector<glm::vec3>& normals)
{
    std::vector<Model::Node> nodes = model.nodes;
    if (clip >= 0 && static_cast<std::size_t>(clip) < model.animations.size()) {
        Model::Animation const& animation = model.animations[static_cast<std::size_t>(clip)];
        if (animation.duration > 0.0f)
            time = looping ? time - std::floor(time / animation.duration) * animation.duration
                           : std::clamp(time, 0.0f, animation.duration);
        for (Model::Channel const& channel : animation.channels) {
            glm::vec4 const value = sample(channel, time);
            Model::Node& node = nodes[static_cast<std::size_t>(channel.node)];
            switch (channel.path) {
                case Model::Channel::Path::Translation: node.translation = glm::vec3(value); break;
                case Model::Channel::Path::Rotation: node.rotation = glm::quat(value.w, value.x, value.y, value.z); break;
                case Model::Channel::Path::Scale: node.scale = glm::vec3(value); break;
            }
        }
    }

    // Parents can come after their children in the file.
    std::vector<glm::mat4> globals(nodes.size());
    std::vector<bool> done(nodes.size(), false);
    std::function<glm::mat4 const&(int)> global = [&](int i) -> glm::mat4 const& {
        auto const n = static_cast<std::size_t>(i);
        if (!done[n]) {
            globals[n] = nodes[n].parent >= 0 ? global(nodes[n].parent) * node_matrix(nodes[n]) : node_matrix(nodes[n]);
            done[n] = true;
        }
        return globals[n];
    };
    std::vector<glm::mat4> skinning(model.joint_nodes.size());
    for (std::size_t j = 0; j < skinning.size(); ++j)
        skinning[j] = global(model.joint_nodes[j]) * model.inverse_binds[j];

    positions.resize(model.positions.size());
    normals.resize(model.normals.size());
    for (std::size_t v = 0; v < model.positions.size(); ++v) {
        glm::vec4 const& weight = model.weights[v];
        if (weight == glm::vec4(0.0f) || skinning.empty()) {
            positions[v] = model.positions[v];
            normals[v] = model.normals[v];
            continue;
        }
        glm::mat4 blend(0.0f);
        for (int k = 0; k < 4; ++k)
            if (weight[k] > 0.0f && model.joints[v][k] < skinning.size())
                blend += skinning[model.joints[v][k]] * weight[k];
        positions[v] = glm::vec3(blend * glm::vec4(model.positions[v], 1.0f));
        normals[v] = glm::normalize(glm::mat3(blend) * model.normals[v]);
    }
}

}
