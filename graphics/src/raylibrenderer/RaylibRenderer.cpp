#include "graphics/raylibrenderer/RaylibRenderer.hpp"
#include "graphics/raylibrenderer/RaylibRenderSystem.hpp"
#include "graphics/raylibrenderer/RaylibInitWindowSystem.hpp"
#include "graphics/raylibrenderer/RaylibCloseWindowSystem.hpp"
#include "graphics/raylibrenderer/RaylibInputSystem.hpp"
#include "graphics/raylibrenderer/RaylibAudioSystem.hpp"
#include "graphics/raylibrenderer/RaylibLoadAssetsSystem.hpp"
#include "raylib.h"
#include "raymath.h"

namespace renderer {

RaylibRenderer::~RaylibRenderer()
{
    unload_all();
}

void RaylibRenderer::load_assets(std::vector<std::pair<AssetId, assets::AssetVariant>> const& pending)
{
    // Incremental: loads exactly what AssetStore::take_pending() handed
    // over, not the whole store — called every Graphics frame, so it must
    // never touch already-loaded, possibly-in-use entries (a sound
    // mid-playback, a texture mid-draw).
    for (auto const& [id, variant] : pending)
    {
        std::visit([this, id](auto const& asset)
        {
            using T = std::decay_t<decltype(asset)>;

            if constexpr (std::is_same_v<T, assets::TextureAsset>)
            {
                _textures.emplace(id, LoadTexture(asset.get_path().c_str()));
            }
            else if constexpr (std::is_same_v<T, assets::FontAsset>)
            {
                _fonts.emplace(id, LoadFont(asset.get_path().c_str()));
            }
            else if constexpr (std::is_same_v<T, assets::SoundAsset>)
            {
                _sounds.emplace(id, LoadSound(asset.get_path().c_str()));
            }
            else if constexpr (std::is_same_v<T, assets::MusicAsset>)
            {
                _musics.emplace(id, LoadMusicStream(asset.get_path().c_str()));
            }
            else if constexpr (std::is_same_v<T, assets::ShaderAsset>)
            {
                _shaders.emplace(id, LoadShader(
                    asset.get_vertex_path().c_str(),
                    asset.get_fragment_path().c_str()));
            }
        }, variant);
    }
}

std::unique_ptr<ecs::ISystem> RaylibRenderer::get_init_window_system() const
{
    return std::make_unique<RaylibInitWindowSystem>(*this);
}

std::unique_ptr<ecs::ISystem> RaylibRenderer::get_close_window_system() const
{
    return std::make_unique<RaylibCloseWindowSystem>(*this);
}

std::unique_ptr<ecs::ISystem> RaylibRenderer::get_render_system() const
{
    return std::make_unique<RaylibRenderSystem>(*this);
}

std::unique_ptr<ecs::ISystem> RaylibRenderer::get_input_system() const
{
    return std::make_unique<RaylibInputSystem>();
}

std::unique_ptr<ecs::ISystem> RaylibRenderer::get_audio_system() const
{
    return std::make_unique<RaylibAudioSystem>(*this);
}

std::unique_ptr<ecs::ISystem> RaylibRenderer::get_load_assets_system()
{
    return std::make_unique<RaylibLoadAssetsSystem>(*this);
}

const Texture2D* RaylibRenderer::get_texture(AssetId id) const
{
    auto it = _textures.find(id);
    return it != _textures.end() ? &it->second : nullptr;
}

const Font* RaylibRenderer::get_font(AssetId id) const
{
    auto it = _fonts.find(id);
    return it != _fonts.end() ? &it->second : nullptr;
}

const Sound* RaylibRenderer::get_sound(AssetId id) const
{
    auto it = _sounds.find(id);
    return it != _sounds.end() ? &it->second : nullptr;
}

const Music* RaylibRenderer::get_music(AssetId id) const
{
    auto it = _musics.find(id);
    return it != _musics.end() ? &it->second : nullptr;
}

void RaylibRenderer::unload_all()
{
    for (auto& [id, tex] : _textures) UnloadTexture(tex);
    for (auto& [id, font] : _fonts) UnloadFont(font);
    for (auto& [id, sound] : _sounds) UnloadSound(sound);
    for (auto& [id, music] : _musics) UnloadMusicStream(music);
    for (auto& [id, shader] : _shaders) UnloadShader(shader);

    _textures.clear();
    _fonts.clear();
    _sounds.clear();
    _musics.clear();
    _shaders.clear();
}

void RaylibRenderer::init_window(int width, int height, const std::string& title) const
{
    InitWindow(width, height, title.c_str());
    InitAudioDevice();

    // 8x8 is plenty for the small, distant spheres this draws (bullets
    // seen from a chase camera) — and it's a one-time GPU upload, so
    // tessellation no longer costs anything per frame anyway.
    _sphere_mesh = GenMeshSphere(1.0f, 8, 8);
    _mesh_material = LoadMaterialDefault();
    _meshes_loaded = true;
}

void RaylibRenderer::draw_sphere(Vector3 center, float radius, ::Color color) const
{
    if (!_meshes_loaded)
        return;

    // DrawMesh takes the Material by value, but its maps array is shared
    // — setting the color here is what this draw call uses. Safe: only
    // ever called from the render thread, one draw at a time.
    _mesh_material.maps[MATERIAL_MAP_DIFFUSE].color = color;
    Matrix transform = MatrixMultiply(
        MatrixScale(radius, radius, radius),
        MatrixTranslate(center.x, center.y, center.z));
    DrawMesh(_sphere_mesh, _mesh_material, transform);
}

void RaylibRenderer::set_cursor_mode(WindowInfo::CursorMode mode) const
{
    switch (mode) {
        case WindowInfo::CursorMode::Visible: EnableCursor(); break;
        case WindowInfo::CursorMode::Hidden:  HideCursor(); break;
        case WindowInfo::CursorMode::Locked:  DisableCursor(); break;
    }
}

void RaylibRenderer::close_window() const
{
    if (_meshes_loaded) {
        UnloadMesh(_sphere_mesh);
        UnloadMaterial(_mesh_material);
        _meshes_loaded = false;
    }
    CloseAudioDevice();
    CloseWindow();
}

bool RaylibRenderer::should_close() const
{
    return WindowShouldClose();
}

} // namespace renderer
