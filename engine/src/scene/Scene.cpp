#include "scene/Scene.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Name.hpp"
#include "graphics/AssetStore.hpp"
#include "graphics/EmbeddedFiles.hpp"
#include <algorithm>
#include <atomic>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>
#include <system_error>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <variant>

namespace ecs {

namespace {

// Ordered: fields stay in the order they're described, so that a change
// in the editor is a one-line diff.
using Json = nlohmann::ordered_json;

constexpr int kVersion = 1;
constexpr char const *kTransform = "ecs::Transform";

#ifdef SOLYPENGINE_EDITOR_TOOLS
// --- Values to JSON ---

// The double whose shortest writing is the float's own: 0.3f gives 0.3,
// not 0.30000001192092896.
double readable(float value)
{
    char text[32];
    auto const written = std::to_chars(text, text + sizeof(text), value);
    double result = static_cast<double>(value);
    std::from_chars(text, written.ptr, result);
    return result;
}

template<typename Vector>
Json floats_to_json(Vector const& vector, int count)
{
    Json array = Json::array();
    for (int i = 0; i < count; ++i)
        array.push_back(readable(vector[i]));
    return array;
}

Json asset_to_json(registry& reg, renderer::AssetId id)
{
    auto store = reg.resource<assets::AssetStore>();
    if (!store.is_valid())
        return nullptr;
    auto const& all = store->get_all();
    auto const found = all.find(id);
    if (found == all.end())
        return nullptr;
    return std::visit([](auto const& asset) -> Json {
        using T = std::decay_t<decltype(asset)>;
        if constexpr (std::is_same_v<T, assets::TextureAsset>)
            return { { "texture", asset.get_path() } };
        else if constexpr (std::is_same_v<T, assets::FontAsset>)
            return { { "font", asset.get_path() } };
        else if constexpr (std::is_same_v<T, assets::SoundAsset>)
            return { { "sound", asset.get_path() } };
        else if constexpr (std::is_same_v<T, assets::MusicAsset>)
            return { { "music", asset.get_path() } };
        else if constexpr (std::is_same_v<T, assets::ModelAsset>)
            return { { "model", asset.get_path() } };
        else if constexpr (std::is_same_v<T, assets::ShaderAsset>)
            return { { "shader", Json::array({ asset.get_vertex_path(), asset.get_fragment_path() }) } };
        else
            return { { "target", Json::array({ asset.get_name(), asset.get_width(), asset.get_height() }) } };
    }, found->second);
}

// `scene`: the number of the one being written.
Json value_to_json(registry& reg, std::uint32_t scene, FieldInfo const& field, FieldValue const& value)
{
    return std::visit([&](auto const& v) -> Json {
        using T = std::decay_t<decltype(v)>;
        if constexpr (std::is_same_v<T, std::int64_t>) {
            if (v >= 0 && static_cast<std::size_t>(v) < field.labels.size())
                return field.labels[static_cast<std::size_t>(v)];
            return v;
        } else if constexpr (std::is_same_v<T, float>) {
            return readable(v);
        } else if constexpr (std::is_same_v<T, glm::vec2> || std::is_same_v<T, glm::vec3> || std::is_same_v<T, glm::vec4>) {
            return floats_to_json(v, T::length());
        } else if constexpr (std::is_same_v<T, glm::quat>) {
            return floats_to_json(glm::vec4{ v.w, v.x, v.y, v.z }, 4);
        } else if constexpr (std::is_same_v<T, renderer::Color>) {
            return floats_to_json(v.value(), 4);
        } else if constexpr (std::is_same_v<T, renderer::AssetId>) {
            return asset_to_json(reg, v);
        } else if constexpr (std::is_same_v<T, std::optional<entity>>) {
            // Its object's id: the entity's own means nothing in a file.
            auto& links = reg.get_components<SceneObject>();
            return v && reg.is_entity_valid(*v) && links.contains(*v) && links[*v]->scene == scene
                ? Json(links[*v]->id) : Json(nullptr);
        } else {
            return v; // bool, string
        }
    }, value);
}

#endif

// --- JSON to values --- (nullopt: not what the field takes)

std::optional<float> json_to_float(Json const& json)
{
    if (!json.is_number())
        return std::nullopt;
    float const value = json.get<float>();
    return std::isfinite(value) ? std::optional(value) : std::nullopt;
}

template<int Count>
std::optional<glm::vec<Count, float>> json_to_floats(Json const& json)
{
    if (!json.is_array() || json.size() != static_cast<std::size_t>(Count))
        return std::nullopt;
    glm::vec<Count, float> vector{ 0.0f };
    for (int i = 0; i < Count; ++i) {
        auto const value = json_to_float(json[static_cast<std::size_t>(i)]);
        if (!value)
            return std::nullopt;
        vector[i] = *value;
    }
    return vector;
}

std::optional<glm::quat> json_to_rotation(Json const& json)
{
    auto const v = json_to_floats<4>(json);
    if (!v || glm::length(*v) < 1.0e-6f)
        return std::nullopt;
    return glm::normalize(glm::quat(v->x, v->y, v->z, v->w)); // w first, as written
}

std::optional<renderer::AssetId> json_to_asset(registry& reg, Json const& json)
{
    if (json.is_null())
        return renderer::AssetId{ 0 };
    auto store = reg.resource<assets::AssetStore>();
    if (!store.is_valid() || !json.is_object() || json.size() != 1)
        return std::nullopt;

    // Registering what already is gives the same id back.
    std::string const kind = json.begin().key();
    Json const& what = json.begin().value();
    if (what.is_string()) {
        std::string const file = what.get<std::string>();
        if (kind == "texture") return store->register_asset<assets::TextureAsset>(file);
        if (kind == "font") return store->register_asset<assets::FontAsset>(file);
        if (kind == "sound") return store->register_asset<assets::SoundAsset>(file);
        if (kind == "music") return store->register_asset<assets::MusicAsset>(file);
        if (kind == "model") return store->register_asset<assets::ModelAsset>(file);
    } else if (kind == "shader" && what.is_array() && what.size() == 2 && what[0].is_string() && what[1].is_string()) {
        return store->register_asset<assets::ShaderAsset>(what[0].get<std::string>(), what[1].get<std::string>());
    } else if (kind == "target" && what.is_array() && what.size() == 3 && what[0].is_string()
        && what[1].is_number_integer() && what[2].is_number_integer()) {
        return store->register_asset<assets::RenderTargetAsset>(what[0].get<std::string>(), what[1].get<int>(),
            what[2].get<int>());
    }
    return std::nullopt;
}

template<typename T>
std::optional<FieldValue> to_field(std::optional<T> const& value)
{
    if (!value)
        return std::nullopt;
    return FieldValue(std::in_place_type<T>, *value);
}

// `current`: the field's value, for the type it takes.
std::optional<FieldValue> json_to_value(registry& reg, FieldInfo const& field, FieldValue const& current, Json const& json)
{
    return std::visit([&](auto const& v) -> std::optional<FieldValue> {
        using T = std::decay_t<decltype(v)>;
        if constexpr (std::is_same_v<T, bool>) {
            return json.is_boolean() ? std::optional<FieldValue>(json.get<bool>()) : std::nullopt;
        } else if constexpr (std::is_same_v<T, std::int64_t>) {
            if (json.is_number_integer())
                return FieldValue(std::in_place_type<std::int64_t>, json.get<std::int64_t>());
            if (!json.is_string())
                return std::nullopt;
            auto const label = std::find(field.labels.begin(), field.labels.end(), json.get<std::string>());
            if (label == field.labels.end())
                return std::nullopt;
            return FieldValue(std::in_place_type<std::int64_t>, label - field.labels.begin());
        } else if constexpr (std::is_same_v<T, float>) {
            return to_field(json_to_float(json));
        } else if constexpr (std::is_same_v<T, glm::vec2> || std::is_same_v<T, glm::vec3> || std::is_same_v<T, glm::vec4>) {
            return to_field<T>(json_to_floats<T::length()>(json));
        } else if constexpr (std::is_same_v<T, glm::quat>) {
            return to_field(json_to_rotation(json));
        } else if constexpr (std::is_same_v<T, renderer::Color>) {
            auto const rgba = json_to_floats<4>(json);
            if (!rgba)
                return std::nullopt;
            return FieldValue(renderer::Color(rgba->r, rgba->g, rgba->b, rgba->a));
        } else if constexpr (std::is_same_v<T, std::string>) {
            return json.is_string() ? std::optional<FieldValue>(json.get<std::string>()) : std::nullopt;
        } else if constexpr (std::is_same_v<T, renderer::AssetId>) {
            return to_field(json_to_asset(reg, json));
        } else {
            return std::nullopt; // an entity: instantiate() does them
        }
    }, current);
}

#ifdef SOLYPENGINE_EDITOR_TOOLS
// --- Writing ---

bool is_flat(Json const& json)
{
    auto const holds_values = [](Json const& j) {
        return std::none_of(j.begin(), j.end(), [](Json const& child) { return child.is_structured(); });
    };
    if (json.is_array())
        return holds_values(json);
    // An asset.
    return json.is_object() && json.size() == 1
        && (!json.begin()->is_structured() || (json.begin()->is_array() && holds_values(*json.begin())));
}

// Json::dump, but with vectors and assets on one line.
void write(Json const& json, std::string& out, int depth, bool flat = false)
{
    if (!json.is_structured() || json.empty()) {
        out += json.dump(-1, ' ', false, Json::error_handler_t::replace);
        return;
    }
    // Not a component with a single field: depth 4 is where fields are.
    flat = flat || (is_flat(json) && (json.is_array() || depth >= 5));
    auto const new_line = [&](int at) {
        if (flat)
            out += ' ';
        else
            out.append("\n").append(static_cast<std::size_t>(at) * 2, ' ');
    };
    bool const array = json.is_array();
    out += array ? '[' : '{';
    bool first = true;
    for (auto const& [key, value] : json.items()) {
        if (!first)
            out += ',';
        if (!(flat && array && first))
            new_line(depth + 1);
        first = false;
        if (!array)
            out += Json(key).dump(-1, ' ', false, Json::error_handler_t::replace) + ": ";
        write(value, out, depth + 1, flat);
    }
    if (!(flat && array))
        new_line(depth);
    out += array ? ']' : '}';
}

#endif

// --- The document ---

// Why `root` isn't a scene; empty if it is one.
std::string problem_with(Json const& root)
{
    if (!root.is_object())
        return "not an object";
    if (auto const version = root.find("version"); version == root.end() || *version != kVersion)
        return "\"version\" isn't " + std::to_string(kVersion);
    auto const entities = root.find("entities");
    if (entities == root.end() || !entities->is_array())
        return "no \"entities\" list";

    std::set<std::uint32_t> ids;
    for (std::size_t i = 0; i < entities->size(); ++i) {
        Json const& object = (*entities)[i];
        std::string const which = "entity " + std::to_string(i) + ": ";
        if (!object.is_object())
            return which + "not an object";
        auto const id = object.find("id");
        if (id == object.end() || !id->is_number_unsigned() || id->get<std::uint64_t>() == 0
            || id->get<std::uint64_t>() > 0xFFFFFFFEu)
            return which + "no valid \"id\"";
        if (!ids.insert(id->get<std::uint32_t>()).second)
            return which + "id " + id->dump() + " is already taken";
        if (auto const name = object.find("name"); name != object.end() && !name->is_string())
            return which + "\"name\" isn't text";
        if (auto const parent = object.find("parent"); parent != object.end()
            && (!parent->is_number_unsigned() || parent->get<std::uint64_t>() > 0xFFFFFFFEu))
            return which + "\"parent\" isn't an id";
        auto const components = object.find("components");
        if (components == object.end() || !components->is_object())
            return which + "no \"components\"";
        for (auto const& [name, fields] : components->items())
            if (!fields.is_object())
                return which + name + " isn't an object";
    }
    return {};
}

#ifdef SOLYPENGINE_EDITOR_TOOLS
// Kept apart from the components: "name", "parent", and the object itself.
bool is_component_saved(ComponentInfo const& info)
{
    return info.type != typeid(Name) && info.type != typeid(GlobalTransform) && info.type != typeid(SceneObject);
}
#endif

}

struct Scene::Data {
    std::uint32_t const number = [] {
        static std::atomic<std::uint32_t> made{ 0 };
        return ++made;
    }();
    Json root = { { "version", kVersion }, { "entities", Json::array() } };
#ifdef SOLYPENGINE_EDITOR_TOOLS
    bool modified = false;
#endif

    Json& objects() { return root["entities"]; }
    Json const& objects() const { return root["entities"]; }

    Json *find(std::uint32_t id)
    {
        for (Json& object : objects())
            if (object["id"].get<std::uint32_t>() == id)
                return &object;
        return nullptr;
    }

#ifdef SOLYPENGINE_EDITOR_TOOLS
    // The object `entity` was made from, nullptr for anything else.
    Json *object_of(registry& reg, entity const& entity)
    {
        auto& links = reg.get_components<SceneObject>();
        return links.contains(entity) && links[entity]->scene == number ? find(links[entity]->id) : nullptr;
    }
#endif
};

Scene::Scene() : _data(std::make_unique<Data>()) {}
Scene::~Scene() = default;

bool Scene::parse(std::string_view text, std::string& error)
{
    Json root;
    try {
        root = Json::parse(text);
    } catch (Json::exception const& e) {
        error = e.what();
        return false;
    }
    if (std::string const problem = problem_with(root); !problem.empty()) {
        error = problem;
        return false;
    }
    _data->root = std::move(root);
#ifdef SOLYPENGINE_EDITOR_TOOLS
    _data->modified = false;
#endif
    return true;
}

bool Scene::load(std::string const& file, std::string& error)
{
    if (auto const embedded = assets::find_embedded_file(file))
        return parse({ reinterpret_cast<char const *>(embedded->data()), embedded->size() }, error);
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        error = "can't be opened";
        return false;
    }
    std::ostringstream text;
    text << in.rdbuf();
    return parse(text.str(), error);
}

#ifdef SOLYPENGINE_EDITOR_TOOLS
std::string Scene::to_json() const
{
    std::string text;
    write(_data->root, text, 0);
    text += '\n';
    return text;
}

bool Scene::save(std::string& error)
{
    if (path.empty()) {
        error = "this scene has no file";
        return false;
    }
    std::string const temporary = path + ".tmp";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        out << to_json();
        out.close();
        if (!out) {
            error = "can't write " + temporary;
            return false;
        }
    }
    std::error_code failure;
    std::filesystem::rename(temporary, path, failure);
    if (failure) {
        error = "can't replace " + path + ": " + failure.message();
        return false;
    }
    _data->modified = false;
    return true;
}

bool Scene::modified() const { return _data->modified; }

void Scene::keep(registry& reg) const
{
    if (auto draft = reg.resource<SceneDraft>(); draft.is_valid() && !path.empty())
        draft->drafts[path] = { to_json(), _data->modified };
}

bool Scene::resume(registry& reg)
{
    auto resource = reg.resource<SceneDraft>();
    if (!resource.is_valid())
        return false;
    auto const draft = resource->drafts.extract(path);
    std::string error;
    if (!draft || !parse(draft.mapped().text, error))
        return false;
    _data->modified = draft.mapped().modified;
    return true;
}

#endif

std::uint32_t Scene::number() const { return _data->number; }

std::size_t Scene::object_count() const { return _data->objects().size(); }

std::vector<std::string> Scene::instantiate(registry& reg, Filter const& accept)
{
    std::vector<std::string> problems;
    reg.register_component<SceneObject>();
    auto const infos = reg.component_infos();
    std::unordered_map<std::uint32_t, entity> made;
    // Fields pointing to another entity: once they are all made.
    struct Pointer {
        ComponentInfo const *info;
        FieldInfo const *field;
        entity owner;
        std::uint32_t target;
        std::string where;
    };
    std::vector<Pointer> pointers;

    for (Json const& object : _data->objects()) {
        Json const& components = object["components"];
        if (accept) {
            std::vector<std::string> names;
            for (auto const& [name, fields] : components.items())
                names.push_back(name);
            if (!accept(names))
                continue;
        }

        auto const id = object["id"].get<std::uint32_t>();
        std::string const which = "entity " + std::to_string(id) + ": ";
        entity const e = reg.create_entity();
        made.emplace(id, e);
        reg.emplace_component<SceneObject>(e, _data->number, id);
        if (auto const name = object.find("name"); name != object.end())
            reg.emplace_component<Name>(e, Name{ name->get<std::string>() });

        for (auto const& [name, fields] : components.items()) {
            auto const info = std::find_if(infos.begin(), infos.end(), [&](auto const *i) { return i->name == name; });
            if (info == infos.end() || !(*info)->add) {
                problems.push_back(which + "unknown component " + name);
                continue;
            }
            (*info)->add(reg, e);
            void *component = (*info)->find(reg, e);
            for (auto const& [field_name, json] : fields.items()) {
                auto const field = std::find_if((*info)->fields.begin(), (*info)->fields.end(),
                    [&](FieldInfo const& f) { return f.name == field_name && f.set; });
                if (field == (*info)->fields.end()) {
                    problems.push_back(which + name + " has no field " + field_name);
                    continue;
                }
                if (field->is_entity && json.is_null()) {
                    field->set(component, std::optional<entity>{});
                    continue;
                }
                if (field->is_entity && json.is_number_unsigned()) {
                    pointers.push_back({ *info, &*field, e, json.get<std::uint32_t>(), which + name + "." + field_name });
                    continue;
                }
                if (auto const value = json_to_value(reg, *field, field->get(component), json))
                    field->set(component, *value);
                else
                    problems.push_back(which + name + "." + field_name + " can't be " + json.dump(-1, ' ', false,
                        Json::error_handler_t::replace));
            }
        }
        // What goes with a Transform, and holds the parent.
        if (reg.get_components<Transform>().contains(e))
            reg.emplace_component<GlobalTransform>(e);
    }

    for (Json const& object : _data->objects()) {
        auto const child = made.find(object["id"].get<std::uint32_t>());
        auto const parent_id = object.find("parent");
        if (child == made.end() || parent_id == object.end())
            continue;
        auto const parent = made.find(parent_id->get<std::uint32_t>());
        auto& globals = reg.get_components<GlobalTransform>();
        if (parent == made.end() || !globals.contains(child->second)) {
            problems.push_back("entity " + std::to_string(child->first) + ": can't be attached to " + parent_id->dump());
            continue;
        }
        // Up from the parent: in a loop, nothing would have a place.
        bool loops = false;
        for (std::optional<entity> at = parent->second; at && !loops; at = globals[*at]->_parent) {
            loops = *at == child->second;
            if (!globals.contains(*at))
                break;
        }
        if (loops) {
            problems.push_back("entity " + std::to_string(child->first) + ": its parents lead back to itself");
            continue;
        }
        globals[child->second]->_parent = parent->second;
    }
    for (Pointer const& pointer : pointers) {
        if (auto const target = made.find(pointer.target); target != made.end())
            pointer.field->set(pointer.info->find(reg, pointer.owner), std::optional<entity>{ target->second });
        else
            problems.push_back(pointer.where + " points to " + std::to_string(pointer.target) + ", which isn't there");
    }
    return problems;
}

std::optional<Transform> Scene::start_transform(SceneObject const& object) const
{
    Json const *data = object.scene == _data->number ? _data->find(object.id) : nullptr;
    if (!data)
        return std::nullopt;
    Json const& components = (*data)["components"];
    auto const fields = components.find(kTransform);
    if (fields == components.end())
        return std::nullopt;

    // By hand rather than through the description: a game asks for this
    // from its systems, which have no registry.
    Transform transform;
    if (auto const json = fields->find("position"); json != fields->end())
        if (auto const position = json_to_floats<3>(*json))
            transform.set_local_position(*position);
    if (auto const json = fields->find("rotation"); json != fields->end())
        if (auto const rotation = json_to_rotation(*json))
            transform.set_local_rotation(*rotation);
    if (auto const json = fields->find("scale"); json != fields->end())
        if (auto const scale = json_to_floats<3>(*json))
            transform.set_local_scale(*scale);
    return transform;
}

#ifdef SOLYPENGINE_EDITOR_TOOLS
bool Scene::contains(registry& reg, entity const& entity) const
{
    return _data->object_of(reg, entity) != nullptr;
}

std::vector<std::string> Scene::add(registry& reg, entity const& entity)
{
    if (contains(reg, entity))
        return {};

    std::uint32_t id = 1;
    for (Json const& object : _data->objects())
        id = std::max(id, object["id"].get<std::uint32_t>() + 1);

    Json object = { { "id", id } };
    auto& names = reg.get_components<Name>();
    if (names.contains(entity))
        object["name"] = names[entity]->value;
    auto& globals = reg.get_components<GlobalTransform>();
    if (globals.contains(entity) && globals[entity]->_parent)
        if (Json const *parent = _data->object_of(reg, *globals[entity]->_parent))
            object["parent"] = (*parent)["id"];
    object["components"] = Json::object();
    _data->objects().push_back(std::move(object));
    _data->modified = true;
    reg.emplace_component<SceneObject>(entity, _data->number, id);

    std::vector<std::string> left_out;
    for (ComponentInfo const *info : reg.component_infos()) {
        if (!is_component_saved(*info) || !info->find(reg, entity))
            continue;
        if (info->described && info->add)
            record_component(reg, entity, *info);
        else
            left_out.push_back(info->short_name());
    }
    return left_out;
}

void Scene::remove(registry& reg, entity const& entity)
{
    Json const *object = _data->object_of(reg, entity);
    if (!object)
        return;

    // Its children too, and theirs: until a pass finds no more.
    std::set<std::uint32_t> gone{ (*object)["id"].get<std::uint32_t>() };
    for (bool found = true; found;) {
        found = false;
        for (Json const& other : _data->objects()) {
            auto const parent = other.find("parent");
            if (parent != other.end() && gone.contains(parent->get<std::uint32_t>()))
                found = gone.insert(other["id"].get<std::uint32_t>()).second || found;
        }
    }

    Json kept = Json::array();
    for (Json& other : _data->objects())
        if (!gone.contains(other["id"].get<std::uint32_t>()))
            kept.push_back(std::move(other));
    _data->objects() = std::move(kept);
    // Nobody points to them anymore.
    for (ComponentInfo const *info : reg.component_infos())
        for (FieldInfo const& field : info->fields)
            if (field.is_entity)
                for (Json& other : _data->objects())
                    if (auto const component = other["components"].find(info->name); component != other["components"].end())
                        if (auto const target = component->find(field.name); target != component->end()
                            && target->is_number_unsigned() && gone.contains(target->get<std::uint32_t>()))
                            *target = nullptr;
    _data->modified = true;

    auto& links = reg.get_components<SceneObject>();
    std::vector<std::size_t> const linked = links.used_indices(); // a copy: erased from below
    for (std::size_t const index : linked)
        if (links.contains(index) && links[index]->scene == _data->number && gone.contains(links[index]->id))
            links.erase(index);
}

void Scene::record_component(registry& reg, entity const& entity, ComponentInfo const& info)
{
    Json *object = _data->object_of(reg, entity);
    if (!object || !is_component_saved(info) || !info.find(reg, entity))
        return;
    (*object)["components"][info.name] = Json::object();
    _data->modified = true;
    for (FieldInfo const& field : info.fields)
        if (field.set)
            record_field(reg, entity, info, field);
}

void Scene::record_field(registry& reg, entity const& entity, ComponentInfo const& info, FieldInfo const& field)
{
    if (info.type == typeid(GlobalTransform) && field.is_entity) {
        record_parent(reg, entity);
        return;
    }
    Json *object = _data->object_of(reg, entity);
    void const *component = info.find(reg, entity);
    if (!object || !component || !is_component_saved(info))
        return;
    (*object)["components"][info.name][field.name] = value_to_json(reg, _data->number, field, field.get(component));
    _data->modified = true;
}

void Scene::record_name(registry& reg, entity const& entity)
{
    Json *object = _data->object_of(reg, entity);
    if (!object)
        return;
    auto& names = reg.get_components<Name>();
    if (names.contains(entity)) {
        // "name" comes right after "id", also when it's new.
        Json renamed = { { "id", (*object)["id"] }, { "name", names[entity]->value } };
        for (auto const& [key, value] : object->items())
            if (key != "id" && key != "name")
                renamed[key] = value;
        *object = std::move(renamed);
    } else {
        object->erase("name");
    }
    _data->modified = true;
}

void Scene::record_parent(registry& reg, entity const& entity)
{
    Json *object = _data->object_of(reg, entity);
    if (!object)
        return;
    auto& globals = reg.get_components<GlobalTransform>();
    Json const *parent = globals.contains(entity) && globals[entity]->_parent
        ? _data->object_of(reg, *globals[entity]->_parent) : nullptr;
    if (parent) {
        // Before the components, also when it's new.
        Json attached = Json::object();
        for (auto const& [key, value] : object->items())
            if (key == "id" || key == "name")
                attached[key] = value;
        attached["parent"] = (*parent)["id"];
        for (auto const& [key, value] : object->items())
            if (key != "parent")
                attached[key] = value;
        *object = std::move(attached);
    } else {
        object->erase("parent");
    }
    _data->modified = true;
    for (ComponentInfo const *info : reg.component_infos())
        if (info->type == typeid(Transform))
            record_component(reg, entity, *info);
}

void Scene::forget_component(registry& reg, entity const& entity, ComponentInfo const& info)
{
    Json *object = _data->object_of(reg, entity);
    if (object && (*object)["components"].erase(info.name) > 0)
        _data->modified = true;
}

#endif

}
