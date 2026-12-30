#include "ascii/AsciiRenderer.hpp"
#include "ascii/AsciiInputSystem.hpp"
#include "ascii/AsciiRenderSystem.hpp"
#include "audio/SoundQueue.hpp"
#include "ecs/BaseSystem.hpp"
#include "graphics/AssetStore.hpp"

namespace renderer {

namespace {

class OpenTerminalSystem : public ecs::BaseSystem<ecs::Components<ecs::RdComp<>, ecs::RWComp<>>> {
public:
    explicit OpenTerminalSystem(Terminal& terminal) : _terminal(terminal) {}
    void execute(float, Accessor, ecs::Command&) override { _terminal.open(); }
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Startup; }

private:
    Terminal& _terminal;
};

class CloseTerminalSystem : public ecs::BaseSystem<ecs::Components<ecs::RdComp<>, ecs::RWComp<>>> {
public:
    explicit CloseTerminalSystem(Terminal& terminal) : _terminal(terminal) {}
    void execute(float, Accessor, ecs::Command&) override { _terminal.close(); }
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Shutdown; }

private:
    Terminal& _terminal;
};

// Loads the models; the other assets (textures, fonts, sounds, shaders)
// have no use here and are only drained.
class LoadModelsSystem : public ecs::BaseSystem<ecs::Components<ecs::RdComp<>, ecs::RWComp<>>, ecs::Resources<assets::AssetStore, anim::Models>> {
public:
    explicit LoadModelsSystem(ModelMap& models) : _models(models) {}
    void execute(float, Accessor sys_con, ecs::Command&) override
    {
        std::vector<std::pair<AssetId, assets::AssetVariant>> pending;
        if (auto store = sys_con.resource<assets::AssetStore>(); store.is_valid())
            pending = store->take_pending();
        auto models = sys_con.resource<anim::Models>();
        if (!models.is_valid())
            return;
        for (auto const& [id, asset] : pending)
            if (auto const* model = std::get_if<assets::ModelAsset>(&asset))
                if (auto loaded = models->load(model->get_path()))
                    _models[id] = std::move(loaded);
    }
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Graphics; }

private:
    ModelMap& _models;
};

// No sound: requests are consumed as if played.
class SilentAudioSystem : public ecs::BaseSystem<ecs::Components<ecs::RdComp<>, ecs::RWComp<audio::AudioSource>>, ecs::Resources<audio::SoundQueue>> {
public:
    void execute(float, Accessor sys_con, ecs::Command&) override
    {
        for (auto [entity, source] : sys_con.query<audio::AudioSource>())
            source.play_requested = source.stop_requested = false;
        if (auto queue = sys_con.resource<audio::SoundQueue>(); queue.is_valid())
            queue->take();
    }
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Graphics; }
};

}

std::unique_ptr<ecs::ISystem> AsciiRenderer::get_init_window_system() const
{
    return std::make_unique<OpenTerminalSystem>(*_terminal);
}

std::unique_ptr<ecs::ISystem> AsciiRenderer::get_close_window_system()
{
    return std::make_unique<CloseTerminalSystem>(*_terminal);
}

std::unique_ptr<ecs::ISystem> AsciiRenderer::get_render_system() const
{
    return std::make_unique<AsciiRenderSystem>(*_terminal, *_models);
}

std::unique_ptr<ecs::ISystem> AsciiRenderer::get_input_system() const
{
    return std::make_unique<AsciiInputSystem>(*_terminal);
}

std::unique_ptr<ecs::ISystem> AsciiRenderer::get_audio_system() const
{
    return std::make_unique<SilentAudioSystem>();
}

std::unique_ptr<ecs::ISystem> AsciiRenderer::get_load_assets_system()
{
    return std::make_unique<LoadModelsSystem>(*_models);
}

}
