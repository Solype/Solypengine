#pragma once

#include "../IRenderer.hpp"
#include "../AssetStore.hpp"
#include "ecs/ISystem.hpp"
#include <raylib.h>
#include <unordered_map>
#include <memory>
#include <raylib.h>

namespace renderer {

class RaylibRenderer : public IRenderer {
public:
    RaylibRenderer() = default;
    ~RaylibRenderer() override;

    std::unique_ptr<ecs::ISystem> get_render_system() const override;
    void load_assets(assets::AssetStore const& store) override;

    // Accès pour le RenderSystem (lecture seule)
    const Texture2D* get_texture(AssetId id) const;
    const Font* get_font(AssetId id) const;

private:
    void unload_all();

    std::unordered_map<AssetId, Texture2D> _textures;
    std::unordered_map<AssetId, Font> _fonts;
    std::unordered_map<AssetId, Sound> _sounds;
    std::unordered_map<AssetId, Music> _musics;
    std::unordered_map<AssetId, Shader> _shaders;
};


class RaylibRenderSystem : public ecs::ISystem {
public:
    explicit RaylibRenderSystem(RaylibRenderer const& renderer);

    void run(float dt, ecs::SystemContext& sys_con) override;

private:
    RaylibRenderer const& _renderer;
};


} // namespace renderer
