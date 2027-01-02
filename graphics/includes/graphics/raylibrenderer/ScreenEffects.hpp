#pragma once

#include "graphics/CameraView.hpp"
#include "graphics/Environment.hpp"
#include "graphics/raylibrenderer/ShaderLibrary.hpp"

namespace renderer {

// What is done to the screen's 3D world as a picture: the sky behind it, then
// over it ambient occlusion, the sun's rays, bloom, smoothed edges, other colors
// and darker corners (sky.fs, occlusion.fs, bloom.fs, post.fs). Drawn smaller than the
// screen if it is asked to (upscale.fs). Only what Environment asks for; without its shaders
// or its textures, the world is drawn straight to the screen as before.
//
// Only ever used from the render thread, while the window exists.
class ScreenEffects {
public:
    void init(ShaderLibrary const &library);
    void shutdown();

    // The 3D world is to be drawn after this; true: into a texture, and
    // finish() puts it on the screen. `scale`: its size, 1 as the screen.
    bool begin(Environment const &environment, ::Color clear, float scale = 1.0f);
    void draw_sky(Environment const &environment, SceneUniforms const &scene, CameraView const &view);
    void finish(Environment const &environment, CameraView const &view);

private:
    bool ensure_targets(int width, int height);
    void release_targets();

    Shader _sky{};
    Shader _occlusion{};
    Shader _post{};
    Shader _bloom{};
    Shader _upscale{};
    RenderTexture2D _world{}; // its depth is a texture
    RenderTexture2D _done{};  // smaller than the screen: what is left to bring to its size
    RenderTexture2D _hidden{};
    RenderTexture2D _bright[2]{};
    // Of the sun, for its rays: as the last draw_sky was given.
    unsigned int _shadow_map = 0;
    Matrix _light_view_projection{};
};

}
