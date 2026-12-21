#pragma once

#include "graphics/CameraView.hpp"
#include "graphics/Environment.hpp"
#include "graphics/raylibrenderer/ShaderLibrary.hpp"

namespace renderer {

// What is done to the screen's 3D world as a picture: the sky behind it, then
// over it ambient occlusion, smoothed edges and darker corners (sky.fs,
// occlusion.fs, post.fs). Only what Environment asks for; without its shaders
// or its textures, the world is drawn straight to the screen as before.
//
// Only ever used from the render thread, while the window exists.
class ScreenEffects {
public:
    void init(ShaderLibrary const &library);
    void shutdown();

    // The 3D world is to be drawn after this; true: into a texture, and
    // finish() puts it on the screen.
    bool begin(Environment const &environment, ::Color clear);
    void draw_sky(Environment const &environment, SceneUniforms const &scene, CameraView const &view);
    void finish(Environment const &environment, CameraView const &view);

private:
    bool ensure_targets(int width, int height);
    void release_targets();

    Shader _sky{};
    Shader _occlusion{};
    Shader _post{};
    RenderTexture2D _world{}; // its depth is a texture
    RenderTexture2D _hidden{};
};

}
