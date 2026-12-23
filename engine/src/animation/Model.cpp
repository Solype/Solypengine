#include "animation/Model.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/gtc/matrix_transform.hpp>

namespace anim {

namespace {

glm::quat as_quat(glm::vec4 const& v) { return { v.w, v.x, v.y, v.z }; }

// Between two rotations. Close to each other, as two keys or two ticks are, the
// straight line is the same to a thousandth of a degree, without trigonometry.
glm::quat turn_between(glm::quat const& a, glm::quat const& b, float t)
{
    float const cosine = glm::dot(a, b);
    if (std::abs(cosine) < 0.999f)
        return glm::normalize(glm::slerp(a, b, t));
    return glm::normalize(a * (1.0f - t) + b * (cosine < 0.0f ? -t : t));
}

// A bone in its parent: translation, rotation and scale in one go.
glm::mat4 matrix_of(BonePose const& pose)
{
    glm::mat3 const turn = glm::mat3_cast(pose.rotation);
    return { glm::vec4(turn[0] * pose.scale.x, 0.0f), glm::vec4(turn[1] * pose.scale.y, 0.0f),
        glm::vec4(turn[2] * pose.scale.z, 0.0f), glm::vec4(pose.translation, 1.0f) };
}

// parent * local, neither with a perspective: their last row is 0 0 0 1.
glm::mat4 placed_in(glm::mat4 const& parent, glm::mat4 const& local)
{
    glm::vec3 const x(parent[0]), y(parent[1]), z(parent[2]);
    auto const turned = [&](glm::vec4 const& v) { return x * v.x + y * v.y + z * v.z; };
    return { glm::vec4(turned(local[0]), 0.0f), glm::vec4(turned(local[1]), 0.0f), glm::vec4(turned(local[2]), 0.0f),
        glm::vec4(turned(local[3]) + glm::vec3(parent[3]), 1.0f) };
}

// At `time`, or the nearest key out of them.
glm::vec4 sample(Model::Channel const& channel, float time)
{
    auto const next = std::ranges::upper_bound(channel.times, time);
    if (next == channel.times.begin())
        return channel.values.front();
    if (next == channel.times.end())
        return channel.values.back();
    auto const i = static_cast<std::size_t>(next - channel.times.begin());
    glm::vec4 const& a = channel.values[i - 1];
    glm::vec4 const& b = channel.values[i];
    if (channel.step || a == b)
        return a;
    float const t = (time - channel.times[i - 1]) / (channel.times[i] - channel.times[i - 1]);
    if (channel.path != Model::Channel::Path::Rotation)
        return glm::mix(a, b, t);
    glm::quat const q = turn_between(as_quat(a), as_quat(b), t);
    return { q.x, q.y, q.z, q.w };
}

}

int Model::find_bone(std::string_view name) const
{
    for (int const joint : joints)
        if (bones[static_cast<std::size_t>(joint)].name == name)
            return joint;
    auto const found = std::ranges::find(bones, name, &Bone::name);
    return found == bones.end() ? -1 : static_cast<int>(found - bones.begin());
}

int Model::find_clip(std::string_view name) const
{
    auto const found = std::ranges::find(clips, name, &Clip::name);
    return found == clips.end() ? -1 : static_cast<int>(found - clips.begin());
}

void sample_clip(Model const& model, int clip, float time, bool looping, LocalPose& pose)
{
    pose.resize(model.bones.size());
    for (std::size_t i = 0; i < pose.size(); ++i)
        pose[i] = model.bones[i].rest;
    if (clip < 0 || static_cast<std::size_t>(clip) >= model.clips.size())
        return;
    Model::Clip const& from = model.clips[static_cast<std::size_t>(clip)];
    if (looping && from.duration > 0.0f)
        time -= std::floor(time / from.duration) * from.duration;
    for (Model::Channel const& channel : from.channels) {
        glm::vec4 const value = sample(channel, time);
        BonePose& bone = pose[static_cast<std::size_t>(channel.bone)];
        switch (channel.path) {
            case Model::Channel::Path::Translation: bone.translation = glm::vec3(value); break;
            case Model::Channel::Path::Rotation: bone.rotation = glm::normalize(as_quat(value)); break;
            case Model::Channel::Path::Scale: bone.scale = glm::vec3(value); break;
        }
    }
}

void blend_pose(LocalPose& pose, LocalPose const& other, float weight, std::vector<bool> const& only)
{
    weight = std::clamp(weight, 0.0f, 1.0f);
    for (std::size_t i = 0; weight > 0.0f && i < std::min(pose.size(), other.size()); ++i) {
        if (!only.empty() && !only[i])
            continue;
        pose[i].translation = glm::mix(pose[i].translation, other[i].translation, weight);
        pose[i].rotation = turn_between(pose[i].rotation, other[i].rotation, weight);
        pose[i].scale = glm::mix(pose[i].scale, other[i].scale, weight);
    }
}

std::vector<bool> bones_under(Model const& model, int bone)
{
    std::vector<bool> under(model.bones.size(), false);
    for (int const i : model.parents_first) {
        int const parent = model.bones[static_cast<std::size_t>(i)].parent;
        under[static_cast<std::size_t>(i)] = i == bone || (parent >= 0 && under[static_cast<std::size_t>(parent)]);
    }
    return under;
}

void place_bones(Model const& model, LocalPose const& pose, std::vector<glm::mat4>& bones)
{
    bones.resize(model.bones.size());
    for (int const index : model.parents_first) {
        auto const i = static_cast<std::size_t>(index);
        glm::mat4 const local = matrix_of(pose[i]);
        int const parent = model.bones[i].parent;
        bones[i] = parent < 0 ? local : placed_in(bones[static_cast<std::size_t>(parent)], local);
    }
}

void skin_matrices(Model const& model, std::vector<glm::mat4> const& bones, std::vector<glm::mat4>& skin)
{
    skin.resize(model.joints.size());
    for (std::size_t j = 0; j < skin.size(); ++j)
        skin[j] = bones[static_cast<std::size_t>(model.joints[j])] * model.inverse_binds[j];
}

void skin_vertices(Model const& model, std::vector<glm::mat4> const& skin, std::vector<glm::vec3>& positions,
    std::vector<glm::vec3>& normals)
{
    positions = model.positions;
    normals = model.normals;
    for (std::size_t v = 0; v < positions.size(); ++v) {
        glm::vec4 const& weight = model.vertex_weights[v];
        if (weight == glm::vec4(0.0f))
            continue;
        glm::mat4 blend(0.0f);
        for (int k = 0; k < 4; ++k)
            if (weight[k] > 0.0f)
                blend += skin[model.vertex_joints[v][k]] * weight[k];
        positions[v] = glm::vec3(blend * glm::vec4(positions[v], 1.0f));
        glm::vec3 const normal = glm::mat3(blend) * normals[v];
        if (float const length = glm::length(normal); length > 0.0f)
            normals[v] = normal / length;
    }
}

std::shared_ptr<Model const> Models::load(std::string const& path)
{
    auto const [found, added] = _models.try_emplace(path);
    if (added) {
        std::string error;
        found->second = load_model(path, error);
        if (!found->second)
            std::fprintf(stderr, "Model '%s': %s\n", path.c_str(), error.c_str());
    }
    return found->second;
}

std::shared_ptr<Model const> Models::find(renderer::AssetId id, assets::AssetStore const& store)
{
    auto const *asset = store.get<assets::ModelAsset>(id);
    return asset ? load(asset->get_path()) : nullptr;
}

}
