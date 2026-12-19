#include "scenes/Scenes.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include "graphics/EmbeddedFiles.hpp"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <system_error>
#include <utility>

namespace scenes {

namespace {

constexpr char const *kExtension = ".json";

}

void Scenes::open(std::string name)
{
    // What was asked for before would go at once.
    _requests.clear();
    _requests.push_back({ Request::Kind::Open, std::move(name) });
}

void Scenes::add(std::string name) { _requests.push_back({ Request::Kind::Add, std::move(name) }); }
void Scenes::remove(std::string name) { _requests.push_back({ Request::Kind::Remove, std::move(name) }); }

std::string Scenes::current() const { return _open.empty() ? std::string() : _open.front().name; }

bool Scenes::is_open(std::string const& name) const
{
    return std::ranges::find(_open, name, &Open::name) != _open.end();
}

std::vector<std::string> Scenes::names() const { return _names; }
std::string Scenes::error() const { return _error; }
bool Scenes::has_requests() const { return !_requests.empty(); }
std::uint64_t Scenes::changes() const { return _changes; }

std::string Scenes::path_of(std::string const& name) const { return _directory + "/" + name + kExtension; }

void Scenes::read_names()
{
    std::vector<std::string> files = assets::embedded_files_in(_directory);
    std::error_code failure; // no directory: no names
    for (auto file = std::filesystem::directory_iterator(_directory, failure);
        !failure && file != std::filesystem::directory_iterator(); file.increment(failure))
        files.push_back(file->path().filename().string());

    _names.clear();
    for (std::string const& file : files)
        if (std::filesystem::path const path(file); path.extension() == kExtension)
            _names.push_back(path.stem().string());
    std::ranges::sort(_names);
    _names.erase(std::unique(_names.begin(), _names.end()), _names.end());
}

void Scenes::begin(ecs::registry& reg, std::string const& usual, std::string const& level)
{
    std::string first = usual;
#ifdef SOLYPENGINE_EDITOR_TOOLS
    if (_edited)
        first = _edited->empty() ? level : *_edited;
#else
    static_cast<void>(level);
#endif
    open(first);
    apply(reg);
    if (!is_open(first) && first != usual) {
        open(usual);
        apply(reg);
    }
}

void Scenes::apply(ecs::registry& reg)
{
    _error.clear();
    if (auto settings = reg.resource<Settings>(); settings.is_valid())
        _directory = settings->directory;
    read_names();
    // Settings::opened may ask for more: next time.
    for (Request const& request : std::exchange(_requests, {}))
        if (!carry_out(reg, request))
            std::fprintf(stderr, "scenes: %s\n", _error.c_str());
}

bool Scenes::carry_out(ecs::registry& reg, Request const& request)
{
    std::string const& name = request.name;
    auto const found = std::ranges::find(_open, name, &Open::name);

    if (request.kind == Request::Kind::Remove) {
        if (found == _open.end())
            return true;
#ifdef SOLYPENGINE_EDITOR_TOOLS
        if (found->scene->modified())
            found->scene->keep(reg);
#endif
        auto& objects = reg.get_components<ecs::SceneObject>();
        std::uint32_t const number = found->scene->number();
        delete_entities(reg, [&](ecs::entity entity) {
            return objects.contains(entity) && objects[entity]->scene == number;
        });
        _open.erase(found);
        return true;
    }
    if (request.kind == Request::Kind::Add && found != _open.end())
        return true;

    auto scene = std::make_unique<ecs::Scene>();
    std::string const path = path_of(name);
    std::string problem;
    bool loaded = false;
#ifdef SOLYPENGINE_EDITOR_TOOLS
    scene->path = path;
    // Changes that aren't saved are found again when coming back, also to
    // this very scene.
    if (request.kind == Request::Kind::Open)
        for (Open const& open : _open)
            if (open.scene->modified())
                open.scene->keep(reg);
    loaded = scene->resume(reg);
#endif
    if (!loaded && !scene->load(path, problem)) {
        _error = path + ": " + problem;
#ifdef SOLYPENGINE_EDITOR_TOOLS
        // They stay open after all.
        if (auto drafts = reg.resource<ecs::SceneDraft>(); drafts.is_valid())
            for (Open const& open : _open)
                drafts->drafts.erase(open.scene->path);
#endif
        return false;
    }

    if (request.kind == Request::Kind::Open) {
        delete_entities(reg, [](ecs::entity) { return true; });
        _open.clear();
#ifdef SOLYPENGINE_EDITOR_TOOLS
        _active = name;
#endif
    }
    ecs::Scene::Filter accept;
    std::function<void(ecs::registry&, std::string const&)> opened;
    if (auto settings = reg.resource<Settings>(); settings.is_valid()) {
        accept = settings->accept;
        opened = settings->opened;
    }
    for (std::string const& line : scene->instantiate(reg, accept))
        std::fprintf(stderr, "scenes: %s: %s\n", path.c_str(), line.c_str());
    _open.push_back({ name, std::move(scene) });
    if (opened)
        opened(reg, name);
    return true;
}

void Scenes::delete_entities(ecs::registry& reg, std::function<bool(ecs::entity)> const& goes)
{
    auto& persistent = reg.register_component<Persistent>();
    auto& globals = reg.register_component<ecs::GlobalTransform>();
    std::size_t const limit = reg.entity_id_limit();

    // All decided before the first one goes: its children follow it.
    std::vector<bool> gone(limit, false);
    std::vector<ecs::entity> staying;
    for (std::size_t id = 0; id < limit; ++id) {
        ecs::entity const entity = reg.entity_from_index(id);
        if (!reg.is_entity_valid(entity))
            continue;
        // Itself, then its parents: no more than there are entities, they may
        // go in circles.
        bool going = false;
        bool kept = false;
        std::optional<ecs::entity> at = entity;
        for (std::size_t steps = 0; at && !kept && reg.is_entity_valid(*at) && steps <= limit; ++steps) {
            kept = persistent.contains(*at);
            going = going || goes(*at);
            at = globals.contains(*at) ? globals[*at]->_parent : std::nullopt;
        }
        gone[id] = going && !kept;
        if (!gone[id])
            staying.push_back(entity);
    }
    for (std::size_t id = 0; id < limit; ++id)
        if (gone[id])
            reg.delete_entity(reg.entity_from_index(id));
    ++_changes;

    // Numbers are given again: nobody may point to one that is gone.
    auto const is_gone = [&](std::optional<ecs::entity> const& target) { return target && *target < limit && gone[*target]; };
    auto& transforms = reg.register_component<ecs::Transform>();
    for (ecs::entity const entity : staying)
        if (globals.contains(entity) && is_gone(globals[entity]->_parent)) {
            globals[entity]->_parent.reset();
            // For its place in the world to be computed again.
            if (transforms.contains(entity))
                transforms[entity]->set_local_position(transforms[entity]->get_local_position());
        }
    for (ecs::ComponentInfo const *info : reg.component_infos())
        for (ecs::FieldInfo const& field : info->fields) {
            if (!field.is_entity || !field.set)
                continue;
            for (ecs::entity const entity : staying)
                if (void *component = info->find(reg, entity))
                    if (is_gone(std::get<std::optional<ecs::entity>>(field.get(component))))
                        field.set(component, std::optional<ecs::entity>{});
        }
}

#ifdef SOLYPENGINE_EDITOR_TOOLS

std::vector<Scenes::Open> const& Scenes::all() const { return _open; }

ecs::Scene *Scenes::of(ecs::registry& reg, ecs::entity const& entity) const
{
    for (Open const& open : _open)
        if (open.scene->contains(reg, entity))
            return open.scene.get();
    return nullptr;
}

ecs::Scene *Scenes::active() const
{
    auto const found = std::ranges::find(_open, _active, &Open::name);
    if (found != _open.end())
        return found->scene.get();
    return _open.empty() ? nullptr : _open.front().scene.get();
}

std::string Scenes::active_name() const { return is_open(_active) ? _active : current(); }
void Scenes::activate(std::string const& name) { _active = name; }

bool Scenes::modified(ecs::registry& reg, std::string const& name) const
{
    auto const found = std::ranges::find(_open, name, &Open::name);
    if (found != _open.end())
        return found->scene->modified();
    auto drafts = reg.resource<ecs::SceneDraft>();
    if (!drafts.is_valid())
        return false;
    auto const draft = drafts->drafts.find(path_of(name));
    return draft != drafts->drafts.end() && draft->second.modified;
}

bool Scenes::save(ecs::registry& reg, std::string& error)
{
    for (Open const& open : _open)
        if (open.scene->modified() && !open.scene->save(error))
            return false;
    auto drafts = reg.resource<ecs::SceneDraft>();
    if (!drafts.is_valid())
        return true;
    for (std::string const& name : _names) {
        if (is_open(name) || !modified(reg, name))
            continue;
        ecs::Scene closed;
        closed.path = path_of(name);
        if (!closed.resume(reg))
            continue;
        if (!closed.save(error)) {
            closed.keep(reg);
            return false;
        }
    }
    return true;
}

bool Scenes::create(std::string const& name, bool copy, std::string& error)
{
    if (name.empty() || !std::ranges::all_of(name, [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
        })) {
        error = "a name is letters, digits, - and _";
        return false;
    }
    read_names();
    if (std::ranges::find(_names, name) != _names.end()) {
        error = name + " exists already";
        return false;
    }
    ecs::Scene made;
    if (ecs::Scene const *from = active(); copy && from && !made.parse(from->to_json(), error))
        return false;
    made.path = path_of(name);
    if (!made.save(error))
        return false;
    read_names();
    return true;
}

void Scenes::edit(std::optional<std::string> name) { _edited = std::move(name); }

#endif

}
