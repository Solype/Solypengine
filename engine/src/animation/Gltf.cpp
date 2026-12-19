#include "animation/Model.hpp"
#include "graphics/EmbeddedFiles.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <glm/gtc/type_ptr.hpp>
#include <iterator>
#include <limits>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>

// glTF 2.0: a JSON text saying what is where in a block of bytes, in the
// same file (.glb) or not (.gltf).
namespace anim {

namespace {

using Json = nlohmann::json;

[[noreturn]] void fail(std::string const& why) { throw std::runtime_error(why); }

std::string read_file(std::string const& path)
{
    if (auto const embedded = assets::find_embedded_file(path))
        return { reinterpret_cast<char const *>(embedded->data()), embedded->size() };
    std::ifstream in(path, std::ios::binary);
    if (!in)
        fail("can't be opened");
    return { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
}

std::string from_base64(std::string_view text)
{
    std::string bytes;
    std::uint32_t bits = 0;
    int count = 0;
    for (char const c : text) {
        int const value = c >= 'A' && c <= 'Z' ? c - 'A'
            : c >= 'a' && c <= 'z' ? c - 'a' + 26
            : c >= '0' && c <= '9' ? c - '0' + 52
            : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (value < 0)
            break; // the padding
        bits = (bits << 6) | static_cast<std::uint32_t>(value);
        if ((count += 6) >= 8) {
            count -= 8;
            bytes.push_back(static_cast<char>((bits >> count) & 0xFF));
        }
    }
    return bytes;
}

std::uint32_t read_u32(std::string_view bytes, std::size_t at)
{
    std::uint32_t value = 0;
    if (bytes.size() < 4 || at > bytes.size() - 4)
        fail("cut short");
    std::memcpy(&value, bytes.data() + at, 4);
    return value;
}

class File {
public:
    File(std::string_view bytes, std::string const& directory)
    {
        std::string_view text = bytes;
        std::string_view binary;
        if (bytes.starts_with("glTF")) {
            if (read_u32(bytes, 4) != 2)
                fail("not glTF 2.0");
            // Chunks: their length, their kind, their bytes.
            text = {};
            for (std::size_t at = 12; at + 8 <= bytes.size();) {
                std::size_t const length = read_u32(bytes, at);
                std::uint32_t const kind = read_u32(bytes, at + 4);
                if (length > bytes.size() - at - 8)
                    fail("cut short");
                if (kind == 0x4E4F534A && text.empty())
                    text = bytes.substr(at + 8, length);
                else if (kind == 0x004E4942 && binary.empty())
                    binary = bytes.substr(at + 8, length);
                at += 8 + length;
            }
        }
        root = Json::parse(text);
        for (Json const& extension : list("extensionsRequired"))
            if (extension == "KHR_draco_mesh_compression" || extension == "EXT_meshopt_compression")
                fail("compressed (" + extension.get<std::string>() + ")");
        for (Json const& buffer : list("buffers")) {
            std::string const uri = buffer.value("uri", "");
            if (uri.empty())
                _buffers.emplace_back(binary);
            else if (uri.starts_with("data:"))
                _buffers.push_back(from_base64(std::string_view(uri).substr(std::min(uri.find(',') + 1, uri.size()))));
            else
                _buffers.push_back(read_file((std::filesystem::path(directory) / uri).string()));
        }
    }

    // An array at the top of the file; empty if there is none.
    Json const& list(char const *name) const
    {
        static Json const none = Json::array();
        auto const found = root.find(name);
        return found == root.end() ? none : *found;
    }
    Json const& item(char const *name, std::size_t index) const
    {
        Json const& all = list(name);
        if (!all.is_array() || index >= all.size())
            fail(std::string(name) + " " + std::to_string(index) + " isn't there");
        return all[index];
    }
    std::string const& buffer(std::size_t index) const
    {
        if (index >= _buffers.size())
            fail("buffer " + std::to_string(index) + " isn't there");
        return _buffers[index];
    }

    Json root;

private:
    std::vector<std::string> _buffers;
};

// A column of numbers, or of vectors, checked to be all within its buffer.
class Accessor {
public:
    Accessor(File const& file, std::size_t index)
    {
        Json const& accessor = file.item("accessors", index);
        if (accessor.contains("sparse"))
            fail("sparse accessors");
        _count = accessor.at("count").get<std::size_t>();
        _type = accessor.at("componentType").get<int>();
        _normalized = accessor.value("normalized", false);
        std::string const shape = accessor.at("type").get<std::string>();
        _components = shape == "SCALAR" ? 1 : shape == "VEC2" ? 2 : shape == "VEC3" ? 3 : shape == "VEC4" ? 4 : shape == "MAT4" ? 16 : 0;
        std::size_t const width = _type == 5120 || _type == 5121 ? 1 : _type == 5122 || _type == 5123 ? 2
            : _type == 5125 || _type == 5126 ? 4 : 0;
        if (_components == 0 || width == 0)
            fail("accessor " + std::to_string(index) + " of an unknown type");
        _width = width;
        if (!accessor.contains("bufferView"))
            fail("accessor " + std::to_string(index) + " without data");

        Json const& view = file.item("bufferViews", accessor["bufferView"].get<std::size_t>());
        std::string const& buffer = file.buffer(view.at("buffer").get<std::size_t>());
        std::size_t const view_offset = view.value("byteOffset", std::size_t{ 0 });
        std::size_t const view_length = view.at("byteLength").get<std::size_t>();
        std::size_t const offset = accessor.value("byteOffset", std::size_t{ 0 });
        std::size_t const size = width * static_cast<std::size_t>(_components);
        _stride = view.value("byteStride", size);
        // Written so that nothing can overflow.
        if (view_offset > buffer.size() || view_length > buffer.size() - view_offset || offset > view_length
            || _stride < size || _stride > 1024
            || (_count > 0 && (view_length - offset < size || _count - 1 > (view_length - offset - size) / _stride)))
            fail("accessor " + std::to_string(index) + " past the end of its data");
        _data = buffer.data() + view_offset + offset;
    }

    std::size_t count() const { return _count; }
    int components() const { return _components; }

    void read(std::size_t index, float *out, int count) const
    {
        for (int c = 0; c < std::min(count, _components); ++c) {
            float const value = _type == 5126 ? raw<float>(index, c) : static_cast<float>(integer(index, c));
            out[c] = !_normalized ? value
                : _type == 5121 ? value / 255.0f
                : _type == 5123 ? value / 65535.0f
                : _type == 5120 ? std::max(value / 127.0f, -1.0f)
                : _type == 5122 ? std::max(value / 32767.0f, -1.0f) : value;
        }
    }
    std::int64_t integer(std::size_t index, int component) const
    {
        switch (_type) {
            case 5120: return raw<std::int8_t>(index, component);
            case 5121: return raw<std::uint8_t>(index, component);
            case 5122: return raw<std::int16_t>(index, component);
            case 5123: return raw<std::uint16_t>(index, component);
            case 5125: return raw<std::uint32_t>(index, component);
            default: fail("whole numbers expected");
        }
    }

private:
    template<typename T>
    T raw(std::size_t index, int component) const
    {
        T value;
        std::memcpy(&value, _data + index * _stride + static_cast<std::size_t>(component) * _width, sizeof(T));
        return value;
    }

    char const *_data = nullptr;
    std::size_t _count = 0;
    std::size_t _stride = 0;
    std::size_t _width = 0;
    int _components = 0;
    int _type = 0;
    bool _normalized = false;
};

template<int N>
glm::vec<N, float> vector(Json const& node, char const *name, glm::vec<N, float> otherwise)
{
    auto const found = node.find(name);
    if (found == node.end())
        return otherwise;
    auto const values = found->get<std::vector<float>>();
    if (values.size() != static_cast<std::size_t>(N))
        fail(std::string("a ") + name + " of " + std::to_string(values.size()) + " numbers");
    glm::vec<N, float> out;
    for (int i = 0; i < N; ++i)
        out[i] = values[static_cast<std::size_t>(i)];
    return out;
}

BonePose rest_of(Json const& node)
{
    BonePose rest;
    if (auto const matrix = node.find("matrix"); matrix != node.end()) {
        auto const values = matrix->get<std::vector<float>>();
        if (values.size() != 16)
            fail("a matrix of " + std::to_string(values.size()) + " numbers");
        glm::mat4 const m = glm::make_mat4(values.data());
        glm::mat3 turn(m);
        for (int axis = 0; axis < 3; ++axis) {
            rest.scale[axis] = glm::length(turn[axis]);
            turn[axis] = rest.scale[axis] > 0.0f ? turn[axis] / rest.scale[axis] : glm::mat3(1.0f)[axis];
        }
        if (glm::determinant(turn) < 0.0f) {
            rest.scale.x = -rest.scale.x;
            turn[0] = -turn[0];
        }
        rest.rotation = glm::normalize(glm::quat_cast(turn));
        rest.translation = glm::vec3(m[3]);
        return rest;
    }
    rest.translation = vector<3>(node, "translation", rest.translation);
    rest.scale = vector<3>(node, "scale", rest.scale);
    glm::vec4 const q = vector<4>(node, "rotation", { 0.0f, 0.0f, 0.0f, 1.0f });
    rest.rotation = glm::quat(q.w, q.x, q.y, q.z);
    return rest;
}

void read_bones(File const& file, Model& model)
{
    Json const& nodes = file.list("nodes");
    model.bones.resize(nodes.size());
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        model.bones[i].name = nodes[i].value("name", "");
        model.bones[i].rest = rest_of(nodes[i]);
        if (auto const children = nodes[i].find("children"); children != nodes[i].end())
            for (Json const& child : *children) {
                auto const index = child.get<std::size_t>();
                if (index >= nodes.size() || model.bones[index].parent >= 0)
                    fail("node " + std::to_string(index) + " isn't the child of one node");
                model.bones[index].parent = static_cast<int>(i);
            }
    }
    std::vector<std::vector<int>> children(model.bones.size());
    for (std::size_t i = 0; i < model.bones.size(); ++i)
        (model.bones[i].parent < 0 ? model.parents_first : children[static_cast<std::size_t>(model.bones[i].parent)])
            .push_back(static_cast<int>(i));
    for (std::size_t i = 0; i < model.parents_first.size(); ++i) {
        auto const& next = children[static_cast<std::size_t>(model.parents_first[i])];
        model.parents_first.insert(model.parents_first.end(), next.begin(), next.end());
    }
    if (model.parents_first.size() != model.bones.size())
        fail("nodes in a loop");
}

int bone_index(Json const& value, Model const& model)
{
    auto const index = value.get<std::size_t>();
    if (index >= model.bones.size())
        fail("node " + std::to_string(index) + " isn't there");
    return static_cast<int>(index);
}

// The skin kept, if there is one.
std::optional<std::size_t> read_skin(File const& file, Model& model)
{
    for (Json const& node : file.list("nodes")) {
        if (!node.contains("mesh") || !node.contains("skin"))
            continue;
        auto const index = node["skin"].get<std::size_t>();
        Json const& skin = file.item("skins", index);
        for (Json const& joint : skin.at("joints"))
            model.joints.push_back(bone_index(joint, model));
        model.inverse_binds.assign(model.joints.size(), glm::mat4(1.0f));
        if (skin.contains("inverseBindMatrices")) {
            Accessor const binds(file, skin["inverseBindMatrices"].get<std::size_t>());
            if (binds.components() != 16 || binds.count() < model.joints.size())
                fail("a skin without all its matrices");
            for (std::size_t j = 0; j < model.joints.size(); ++j)
                binds.read(j, glm::value_ptr(model.inverse_binds[j]), 16);
        }
        return index;
    }
    return std::nullopt;
}

void read_primitive(File const& file, Json const& primitive, bool skinned, glm::mat4 const& world, Model& model)
{
    if (primitive.value("mode", 4) != 4) // triangles
        return;
    Json const& attributes = primitive.at("attributes");
    auto const attribute = [&](char const *name) -> std::optional<Accessor> {
        auto const found = attributes.find(name);
        return found == attributes.end() ? std::nullopt : std::optional<Accessor>(std::in_place, file, found->get<std::size_t>());
    };
    auto const positions = attribute("POSITION");
    if (!positions)
        return;
    auto const normals = attribute("NORMAL");
    auto const joints = attribute("JOINTS_0");
    auto const weights = attribute("WEIGHTS_0");
    for (auto const *other : { &normals, &joints, &weights })
        if (*other && (*other)->count() < positions->count())
            fail("vertices without all their attributes");
    bool const follows = skinned && joints && weights && joints->components() == 4;

    glm::mat3 const turn = glm::transpose(glm::inverse(glm::mat3(world)));
    auto const first = model.positions.size();
    if (positions->count() > std::numeric_limits<std::uint32_t>::max() - first)
        fail("too many vertices");
    for (std::size_t v = 0; v < positions->count(); ++v) {
        glm::vec3 position(0.0f);
        glm::vec3 normal(0.0f, 1.0f, 0.0f);
        glm::uvec4 joint(0);
        glm::vec4 weight(0.0f);
        positions->read(v, glm::value_ptr(position), 3);
        if (normals)
            normals->read(v, glm::value_ptr(normal), 3);
        if (follows) {
            weights->read(v, glm::value_ptr(weight), 4);
            for (int k = 0; k < 4; ++k) {
                joint[k] = static_cast<std::uint32_t>(joints->integer(v, k));
                if (weight[k] > 0.0f && joint[k] >= model.joints.size())
                    fail("a vertex of a joint that isn't there");
            }
        } else {
            // Where its node puts it.
            position = glm::vec3(world * glm::vec4(position, 1.0f));
            normal = turn * normal;
        }
        float const length = glm::length(normal);
        model.positions.push_back(position);
        model.normals.push_back(length > 0.0f ? normal / length : glm::vec3(0.0f, 1.0f, 0.0f));
        model.vertex_joints.push_back(joint);
        model.vertex_weights.push_back(weight);
    }

    glm::vec3 color(1.0f);
    if (primitive.contains("material")) {
        Json const& material = file.item("materials", primitive["material"].get<std::size_t>());
        if (auto const pbr = material.find("pbrMetallicRoughness"); pbr != material.end())
            color = glm::vec3(vector<4>(*pbr, "baseColorFactor", glm::vec4(1.0f)));
    }
    std::optional<Accessor> indices;
    if (primitive.contains("indices"))
        indices.emplace(file, primitive["indices"].get<std::size_t>());
    std::size_t const corners = indices ? indices->count() : positions->count();
    for (std::size_t k = 0; k + 2 < corners; k += 3) {
        Model::Triangle triangle{ {}, color };
        for (std::size_t c = 0; c < 3; ++c) {
            std::size_t const index = indices ? static_cast<std::size_t>(indices->integer(k + c, 0)) : k + c;
            if (index >= positions->count())
                fail("a triangle of a vertex that isn't there");
            triangle.vertices[c] = static_cast<std::uint32_t>(first + index);
        }
        model.triangles.push_back(triangle);
    }
}

void read_clips(File const& file, Model& model)
{
    for (Json const& source : file.list("animations")) {
        Model::Clip clip;
        clip.name = source.value("name", "");
        Json const& samplers = source.at("samplers");
        for (Json const& from : source.at("channels")) {
            Json const& target = from.at("target");
            std::string const path = target.at("path").get<std::string>();
            if (!target.contains("node") || (path != "translation" && path != "rotation" && path != "scale"))
                continue;
            Model::Channel channel;
            channel.bone = bone_index(target["node"], model);
            channel.path = path == "translation" ? Model::Channel::Path::Translation
                : path == "rotation" ? Model::Channel::Path::Rotation : Model::Channel::Path::Scale;

            Json const& sampler = samplers.at(from.at("sampler").get<std::size_t>());
            std::string const kind = sampler.value("interpolation", "LINEAR");
            channel.step = kind == "STEP";
            // Those have three values a key: a slope, the value, a slope.
            bool const cubic = kind == "CUBICSPLINE";
            Accessor const times(file, sampler.at("input").get<std::size_t>());
            Accessor const values(file, sampler.at("output").get<std::size_t>());
            int const components = channel.path == Model::Channel::Path::Rotation ? 4 : 3;
            if (values.components() != components || values.count() / (cubic ? 3 : 1) < times.count())
                fail("an animation without all its values");
            for (std::size_t k = 0; k < times.count(); ++k) {
                float time = 0.0f;
                glm::vec4 value(0.0f);
                times.read(k, &time, 1);
                values.read(cubic ? k * 3 + 1 : k, glm::value_ptr(value), components);
                if (!std::isfinite(time) || (k > 0 && time < channel.times.back()))
                    fail("an animation going back in time");
                channel.times.push_back(time);
                channel.values.push_back(value);
            }
            if (channel.times.empty())
                continue;
            clip.duration = std::max(clip.duration, channel.times.back());
            clip.channels.push_back(std::move(channel));
        }
        model.clips.push_back(std::move(clip));
    }
}

}

std::shared_ptr<Model const> parse_model(std::string_view bytes, std::string const& directory, std::string& error)
{
    try {
        File const file(bytes, directory);
        auto model = std::make_shared<Model>();
        read_bones(file, *model);
        auto const skin = read_skin(file, *model);

        LocalPose rest;
        std::vector<glm::mat4> bones;
        sample_clip(*model, -1, 0.0f, false, rest);
        place_bones(*model, rest, bones);
        for (int const joint : model->joints)
            model->inverse_rests.push_back(glm::inverse(bones[static_cast<std::size_t>(joint)]));
        Json const& nodes = file.list("nodes");
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            if (!nodes[i].contains("mesh"))
                continue;
            bool const skinned = skin && nodes[i].contains("skin") && nodes[i]["skin"].get<std::size_t>() == *skin;
            for (Json const& primitive : file.item("meshes", nodes[i]["mesh"].get<std::size_t>()).at("primitives"))
                read_primitive(file, primitive, skinned, bones[i], *model);
        }
        read_clips(file, *model);

        std::vector<glm::mat4> matrices;
        std::vector<glm::vec3> positions;
        std::vector<glm::vec3> normals;
        skin_matrices(*model, bones, matrices);
        skin_vertices(*model, matrices, positions, normals);
        for (std::size_t v = 0; v < positions.size(); ++v) {
            model->low = v == 0 ? positions[v] : glm::min(model->low, positions[v]);
            model->high = v == 0 ? positions[v] : glm::max(model->high, positions[v]);
        }
        return model;
    } catch (std::exception const& problem) { // the JSON reader's too
        error = problem.what();
        return nullptr;
    }
}

std::shared_ptr<Model const> load_model(std::string const& path, std::string& error)
{
    try {
        return parse_model(read_file(path), std::filesystem::path(path).parent_path().string(), error);
    } catch (std::exception const& problem) {
        error = problem.what();
        return nullptr;
    }
}

}
