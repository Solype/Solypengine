#pragma once

#include "RenderId.hpp"
#include "Color.hpp"
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace components3d {

// Draws a model loaded from an assets::ModelAsset (register it on the
// AssetStore, put the returned id here), static or skinned — add a
// SkeletalAnimation next to it to play one of the file's animations.
//
// Placement follows the other 3d components: the model's origin sits at
// the entity's ground position and altitude (Transform z), yawed by its
// gameplay-plane rotation. The model is expected Y-up (glTF convention);
// the entity's forward (gameplay -local Y, see e.g. bullethell's
// PlayerControlSystem) comes out as model-space -Z.
//
// offset/rotation/scale are an import fix-up applied in model space
// before the entity's own transform — for assets authored at another
// scale, facing another way, or with their origin off-center. glTF
// characters usually face +Z, so they want rotation = {0, 180, 0} to
// face the entity's forward.
struct MeshRenderer {
    renderer::AssetId model{0};
    renderer::Color tint = renderer::Color::White;
    glm::vec3 offset{0.0f, 0.0f, 0.0f};
    glm::vec3 rotation{0.0f, 0.0f, 0.0f}; // degrees, applied X then Y then Z
    float scale = 1.0f;
    // Scales renderer::Environment's specular highlights on this surface:
    // 0 = matte, 1 = the scene default.
    float specular = 1.0f;
};

// Plays animation `clip` (index into the model file's animations) of the
// entity's MeshRenderer. SkeletalAnimationSystem advances `time` by
// dt * speed while `playing`; the renderer turns it into a frame, looping
// or holding the last frame depending on `looping`. Switching clips is up
// to the game — reset `time` to 0 when doing so to start from the top.
struct SkeletalAnimation {
    int clip = 0;
    float time = 0.0f;
    float speed = 1.0f;
    bool looping = true;
    bool playing = true;
};

// A light for the 3D pass (every 3d component is lit: Cuboid, Sphere3D,
// Plane, MeshRenderer — Lambert diffuse plus Blinn-Phong highlights, see
// renderer::Environment for their strength).
//
// - Ambient: flat light added everywhere, whatever the surface faces.
//   Several ambient lights add up.
// - Directional: a sun — parallel rays traveling along `direction`. Its
//   position doesn't matter. The first directional light found casts the
//   scene's shadows, when renderer::Environment::shadows is on.
// - Point: shines from the entity's position (z = altitude) in every
//   direction, fading smoothly to nothing at `range`.
// - Spot: a point light restricted to a cone along `direction`: full
//   strength within `inner_angle` of it, fading out by `outer_angle`
//   (half-angles, degrees).
//
// `direction` is in the entity's own space — turned by its rotation, so a
// spot parented to something (a flashlight on a character) sweeps along
// with it. On an entity without a transform (or unrotated), it's just the
// world direction: gameplay axes, x/y on the ground, z up — e.g.
// {0.4, 0.3, -1} comes down at an angle.
//
// `color * intensity` is what gets added. Up to 8 non-ambient lights are
// used (the first ones found). With no Light at all, the scene renders
// fully lit (as if a white ambient light of intensity 1 were there) —
// i.e. exactly as unlit.
struct Light {
    enum class Type { Ambient, Directional, Point, Spot };

    Type type = Type::Directional;
    renderer::Color color = renderer::Color::White;
    float intensity = 1.0f;
    glm::vec3 direction{ 0.0f, 0.0f, -1.0f };
    float range = 300.0f;
    float inner_angle = 20.0f;
    float outer_angle = 30.0f;
};

// Draws the entity's 3d component (Cuboid, Sphere3D, Plane or
// MeshRenderer) with a game-provided shader instead of the engine's lit
// one: register an assets::ShaderAsset, put its id in `shader`. Without a
// Material (or with shader 0), the lit shader is used as usual.
//
// The custom shader receives everything the lit one does, for whichever
// of these uniforms it declares — so it can be lit, skinned, fogged and
// shadowed like the rest of the scene just by keeping the lit shader's
// code (graphics/shaders/lit.vs / lit.fs are the reference to start
// from): raylib's own (mvp, matModel, matNormal, colDiffuse, texture0,
// boneMatrices), plus useSkinning, the light arrays, viewPosition, fog,
// shadow uniforms, and `time` (seconds since start, for animated effects).
//
// `params` are this entity's own values for the shader's other uniforms,
// set right before it's drawn: set("glow", 0.5f), set("tint",
// glm::vec3{...}). A uniform keeps its last value between draws, so set
// every param the shader uses on every Material that uses it.
//
// If the shader is missing or fails to compile, the entity is drawn with
// the lit shader instead (and the error is logged). Shader files are
// hot-reloaded when saved.
struct Material {
    struct Param {
        std::string name;
        int components = 1; // 1..4 floats
        glm::vec4 value{ 0.0f };
    };

    renderer::AssetId shader{0};
    std::vector<Param> params;

    void set(std::string const& name, float value) { set_raw(name, 1, glm::vec4{ value, 0.0f, 0.0f, 0.0f }); }
    void set(std::string const& name, glm::vec2 value) { set_raw(name, 2, glm::vec4{ value, 0.0f, 0.0f }); }
    void set(std::string const& name, glm::vec3 value) { set_raw(name, 3, glm::vec4{ value, 0.0f }); }
    void set(std::string const& name, glm::vec4 value) { set_raw(name, 4, value); }

private:
    void set_raw(std::string const& name, int components, glm::vec4 value)
    {
        for (Param& param : params) {
            if (param.name == name) {
                param.components = components;
                param.value = value;
                return;
            }
        }
        params.push_back({ name, components, value });
    }
};

// A flat rectangle lying on the ground (at the entity's altitude),
// centered on the entity — a floor. `size` spans gameplay x and y.
//
// tile_size > 0 paints a checkerboard of `color` / `checker_color` tiles
// that size, computed in world space: it stays put in the world even when
// the plane itself moves, which is what makes `infinite` work — the plane
// is recentered under the active 3D camera's view every frame, so it
// never runs out, and the tiles don't visibly slide along with it. Make
// `size` comfortably larger than what the camera can see.
struct Plane {
    glm::vec2 size{ 2000.0f, 2000.0f };
    renderer::Color color = renderer::Color::White;
    renderer::Color checker_color = renderer::Color::White;
    float tile_size = 0.0f;
    bool infinite = false;
    // Specular highlight scale (see MeshRenderer::specular) — matte by
    // default: a large flat floor catching the sun reads as glare.
    float specular = 0.0f;
};

// A box, placed from the entity's own GlobalTransform like every other 3d
// component: its bottom face sits at the entity's altitude (Transform z,
// 0 = resting on the ground — see RaylibRenderSystem's gameplay-to-render
// mapping), and it follows the entity's rotation. `size` is (width,
// height, depth) in render axes: x and z lie on the ground plane, y is
// height.
struct Cuboid {
    glm::vec3 size{1.0f, 1.0f, 1.0f};
    renderer::Color color = renderer::Color::White;
    float specular = 1.0f; // see MeshRenderer::specular
};

// A sphere, same convention as Cuboid: it sits on the entity's position,
// lifted by its radius along the entity's own up axis (so a rolling ball,
// with a physics::Collider3D offset of {0, 0, radius}, stays in place).
struct Sphere3D {
    float radius = 0.5f;
    renderer::Color color = renderer::Color::White;
    float specular = 1.0f; // see MeshRenderer::specular
};

// A third-person perspective camera orbiting this entity's own position
// (typically kept on a character by a camera-follow system): `distance`
// away from it, behind whichever way the entity faces, raised `pitch`
// degrees above the horizon (0 = level, 90 = straight down), always
// looking at the entity's ground position. Same "position is everything"
// convention as components2d::Camera2D. Only one Camera should be
// `active` at a time; RaylibRenderSystem uses the first active one it
// finds and falls back to the 2d pass (Camera2D, or plain screen space)
// if none is active. Nothing past far_plane is drawn.
struct Camera {
    float fov = 60.0f;
    float near_plane = 0.5f;
    float far_plane = 1500.0f;
    float distance = 212.0f;
    float pitch = 41.0f;
    bool active = true;
};

}
