#pragma once

#include "RenderId.hpp"
#include "Color.hpp"
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <cmath>
#include <cstdint>
#include <functional>
#include <initializer_list>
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
    // Whether it is drawn a second time, for its shadow (Environment::shadows).
    bool shadow = true;
    // Not drawn from further than that, world units. 0: from anywhere.
    float draw_distance = 0.0f;
};

// Next to a MeshRenderer: other colors for the first materials of its glTF
// file, in the file's order, on the one model everybody shares (a team's
// clothes, a painted weapon). MeshRenderer::tint still multiplies them. Drawn
// alone, not in a batch. Seen with the raylib renderer only.
struct MaterialColors {
    std::vector<renderer::Color> colors;
};

// Next to a MeshRenderer: its shape over everything, walls included, in one
// color whatever the light. No alpha: not shown. Seen with the raylib renderer
// only.
struct Highlight {
    renderer::Color color = renderer::Color::White;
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
    // Seconds a change of clip takes to go from one to the other, for an
    // entity with a Pose (animation/Pose.hpp). 0: at once.
    float fade = 0.0f;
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

    // Of a point or a spot: what is solid in the renderer::LightGrid stops it.
    // Else, or without a grid, it goes through walls.
    bool stopped = false;

    // Of a point or a spot: everything drawn casts its true shadow, whatever its
    // shape, nothing asked of the game. Costs little while nothing moves around it,
    // up to six drawings of what is in its range when the lamp itself does. At most
    // 8 at once (the closest to what the camera looks at; the others shine through).
    // A model around the lamp itself: MeshRenderer::shadow off, or it is in the
    // dark. Surface::Glow casts none.
    bool shadows = false;
};

// Draws the entity's 3d component (Cuboid, Sphere3D, Plane or
// MeshRenderer) with a game-provided shader instead of the engine's lit
// one: register an assets::ShaderAsset, put its id in `shader`. Without a
// Material (or with shader 0), the lit shader is used as usual. It can
// also just give the surface a texture (`texture`, below).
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
    // Replaces the surface's texture (the shader's texture0, multiplied by
    // the component's color as usual): a TextureAsset, or a
    // RenderTargetAsset to show what a camera or a canvas draws into it —
    // a screen on a wall. Works without a custom shader too (shader 0:
    // the lit one). On a Cuboid every face shows the whole texture; on a
    // MeshRenderer it replaces every material's diffuse texture.
    renderer::AssetId texture{0};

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

// What a Cuboid or a Plane looks made of: joints, grain, dents, over its
// color, with no texture (graphics/shaders/surface.glsl). At the world's
// scale in centimeters, and in its place: what is in contact lines up.
enum class Surface : std::uint8_t {
    Flat,
    Brick,
    Concrete,
    Wood,
    Fabric,
    Metal,
    Tiles,
    // Boards, which move with it: for what doesn't stay in place.
    Planks,
    Grass,
    Asphalt,
    Carpet,
    Plaster, // painted
    Panels, // of sheet metal, screwed on
    Stone, // cut blocks
    Rubble, // the inside of a broken wall
    Glow, // gives its color whatever the light: a lamp, a screen in the dark
    // No more than 15: renderers keep it in 4 bits.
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
    Surface surface = Surface::Flat;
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
    Surface surface = Surface::Flat;
};

// Scenery made of many boxes (dungeon walls, a level's blocks),
// drawn and culled as one: the renderers test the chunk's bounds against
// the view once, then draw its boxes in the same instanced batches as
// Cuboids, and SceneOccluders counts each of them. A box follows the
// Cuboid conventions (size in render axes, bottom face on its position),
// at `position` (gameplay axes) in the entity's space.
// Rebuilt at every tick, it is still far cheaper than an entity for each box.
// shortcut: boxes take no Material; add one per chunk when scenery needs it.
// Fill it with add(): it keeps the bounds and the revision (what
// renderers compare to know the boxes changed) up to date.
struct CuboidChunk {
    struct Box {
        glm::vec3 position{ 0.0f };
        glm::vec3 size{ 1.0f, 1.0f, 1.0f };
        renderer::Color color = renderer::Color::White;
        float specular = 1.0f; // see MeshRenderer::specular
        Surface surface = Surface::Flat;
        // Around `position`, in gameplay axes.
        glm::quat rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
    };

    void add(Box const& box)
    {
        glm::vec3 const half{ box.size.x * 0.5f, box.size.z * 0.5f, 0.0f };
        glm::vec3 low = box.position - half;
        glm::vec3 high = box.position + half + glm::vec3(0.0f, 0.0f, box.size.y);
        // Turned, no corner is further than that.
        if (box.rotation != glm::quat(1.0f, 0.0f, 0.0f, 0.0f)) {
            low = box.position - glm::length(box.size);
            high = box.position + glm::length(box.size);
        }
        _low = _boxes.empty() ? low : glm::min(_low, low);
        _high = _boxes.empty() ? high : glm::max(_high, high);
        _boxes.push_back(box);
        for (float const v : { box.position.x, box.position.y, box.position.z, box.size.x, box.size.y, box.size.z,
                 box.color.r(), box.color.g(), box.color.b(), box.color.a(), box.specular, static_cast<float>(box.surface),
                 box.rotation.w, box.rotation.x, box.rotation.y, box.rotation.z })
            _revision = (_revision ^ std::hash<float>{}(v)) * 1099511628211ull;
    }

    std::vector<Box> const& boxes() const { return _boxes; }
    // Around every box, in the entity's space (gameplay axes, z up).
    // Meaningless while there is none.
    glm::vec3 low() const { return _low; }
    glm::vec3 high() const { return _high; }
    // Changes with every add (a hash of the boxes).
    std::uint64_t revision() const { return _revision; }

private:
    std::vector<Box> _boxes;
    glm::vec3 _low{ 0.0f };
    glm::vec3 _high{ 0.0f };
    std::uint64_t _revision = 14695981039346656037ull;
};

// A surface of triangles of any shape, for what no box looks like: a hill, a
// cave. In the entity's space, gameplay axes. Drawn as one, so cut a large one
// in pieces for those out of view to cost nothing. It hides nothing from
// SceneOccluders, and is not for what changes at every frame: the renderer
// keeps its copy until `revision` is another: one that no surface had before, even on a new
// entity, that may have the number of one deleted.
struct Relief {
    std::vector<glm::vec3> points;
    std::vector<glm::vec3> normals; // one a point, 1 long
    std::vector<renderer::Color> tints; // times `color`, one a point; or none
    // Three a triangle, counterclockwise from where it is seen: from one side only.
    std::vector<std::uint16_t> corners;
    renderer::Color color = renderer::Color::White;
    float specular = 1.0f; // see MeshRenderer::specular
    Surface surface = Surface::Flat;
    std::uint32_t revision = 0;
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
//
// distance 0 makes it a first-person camera instead: at the entity's own
// position (altitude included), looking the way it faces, `pitch`
// degrees down.
//
// With a `target` (an assets::RenderTargetAsset), the camera renders into
// that texture instead of the screen, every frame while `active`, with
// the target's aspect ratio — a security camera feeding an in-world
// monitor, a mirror, a minimap. Any number of those; the screen still
// uses the first active camera without a target. A surface showing the
// very target being rendered is drawn without it in that render.
struct Camera {
    float fov = 60.0f;
    float near_plane = 0.5f;
    float far_plane = 1500.0f;
    float distance = 212.0f;
    float pitch = 41.0f;
    bool active = true;
    renderer::AssetId target{0};
    // Degrees, the head tilted to the right.
    float roll = 0.0f;
};

// Which way a Billboard or Text3D faces.
enum class Facing {
    // Always the camera, square to the screen (a sprite in the world:
    // particles, markers, labels).
    Camera,
    // Turns toward the camera around the vertical only, staying upright
    // (a tree, a sign on a post).
    Upright,
    // The entity's own rotation: a fixed panel in the world, its front
    // toward the entity's forward (gameplay -local Y), seen from behind
    // mirrored. A screen on a wall, a poster.
    Fixed,
};

// A textured rectangle in the 3D world — diegetic UI that is part of the
// scene: it's hidden behind what's in front of it, fogged with it, and
// gets smaller with distance. Unlit (it reads the same in the dark); it
// casts a shadow where its texture (times `tint`) is mostly opaque —
// alpha over one half — unless `cast_shadows` is off. Drawn after the
// opaque world, farthest first, so translucent textures blend over
// what's behind them.
//
// `size` is in world units, times the entity's scale (x for the width,
// z for the height). `pivot` is the point of the rectangle sitting on the
// entity's position, in texture coordinates ((0, 0) top-left, (1, 1)
// bottom-right): bottom-center by default, so it stands on the ground
// like the other 3d components.
struct Billboard {
    // A TextureAsset or a RenderTargetAsset; 0 draws a plain `tint`
    // rectangle.
    renderer::AssetId texture{0};
    glm::vec2 size{ 10.0f, 10.0f };
    renderer::Color tint = renderer::Color::White;
    Facing facing = Facing::Camera;
    glm::vec2 pivot{ 0.5f, 1.0f };
    // Gameplay units added to the entity's position (not turned by its
    // rotation): {0, 0, 30} floats it 30 units above, over a head say.
    glm::vec3 offset{ 0.0f, 0.0f, 0.0f };
    bool cast_shadows = true;
};

// Sparks, dust, smoke, fire: many small pictures thrown at once, or without
// end, from one entity. Drawn in one go with the Billboards (depth, fog,
// unlit, farthest entity first), without shadows nor physics. Where each one
// is comes from `age` and `seed` alone (graphics/ParticleMotion.hpp): nothing
// to keep, nor to send over a network. They go with the entity; its rotation
// and scale don't count.
//
// Pairs are the least and the most: each particle has its own in between.
// Distances in gameplay units, times in seconds. Once over, nothing is drawn;
// `removes` deletes the entity, or whoever made it does.
//
// graphics/ParticleEffects.hpp has some ready to use (sparks, smoke, fire...),
// to change as one likes. What isn't set here changes nothing.
struct Particles {
    enum class Shape {
        Square,
        // A soft round spot, without any file: smoke, dust, glows.
        Soft,
    };

    // A TextureAsset, instead of `shape`. With `stretch`, along the line.
    renderer::AssetId texture{0};
    Shape shape = Shape::Square;
    // The texture is a grid of pictures, columns then rows: each particle goes
    // through them over its life. {1, 1}: only one.
    glm::vec2 frames{ 1.0f, 1.0f };
    std::uint16_t count = 16;
    std::uint32_t seed = 1;
    // Since it began: ParticleSystem makes it go on.
    float age = 0.0f;
    glm::vec2 life{ 0.5f, 1.0f };
    // Born one after the other over that long; 0: all at once.
    float over = 0.0f;
    // Each starts again, for ever.
    bool looping = false;
    // Once over, its entity goes away by itself. Never, looping.
    bool removes = false;
    // Born anywhere in it: half its sides.
    glm::vec3 box{ 0.0f };
    glm::vec3 direction{ 0.0f, 0.0f, 1.0f };
    // 0: all straight along `direction`; 0.5: the half of a ball; 1: everywhere.
    float spread = 0.25f;
    glm::vec2 speed{ 50.0f, 100.0f };
    // Slowed down by the air: of its speed, each second.
    float drag = 0.0f;
    // Down, units a second each second; negative: it rises.
    float gravity = 0.0f;
    // Carried along, units a second: the wind, a draught.
    glm::vec3 wind{ 0.0f };
    // None goes under that height, in the world.
    float floor = -1e9f;
    glm::vec2 size{ 5.0f, 10.0f };
    // Times its size, at its end.
    float grows = 1.0f;
    // Drawn as a line over its last so many seconds, `size` wide: a spark.
    float stretch = 0.0f;
    // Turns on itself: at most so many degrees a second, one way or the other.
    float spin = 0.0f;
    renderer::Color from = renderer::Color::White;
    renderer::Color to = renderer::Color(1.0f, 1.0f, 1.0f, 0.0f);
    // Another color on the way, at that part of its life: fire that turns into
    // smoke. 0: none.
    renderer::Color middle = renderer::Color::White;
    float middle_at = 0.0f;
    // Added to what is behind, as light is: fire, sparks.
    bool glows = false;
};

// Text in the 3D world, same rules as a Billboard (depth, fog, unlit,
// facing), but it casts no shadow. `size` is the height of a line in world units (times the
// entity's z scale). The text block's bottom sits on the entity's
// position; `align` picks which of its points: left end, center or right
// end. Lines split on '\n'.
struct Text3D {
    enum class Align { Left, Center, Right };

    std::string content;
    renderer::AssetId font{0};
    float size = 10.0f;
    renderer::Color color = renderer::Color::White;
    Facing facing = Facing::Camera;
    Align align = Align::Center;
    // Same as Billboard::offset.
    glm::vec3 offset{ 0.0f, 0.0f, 0.0f };
};

// A tag: this entity's Cuboid, Sphere3D, Plane or MeshRenderer doesn't hide
// anything — not a components2d::WorldAnchor's element, not a pick (see
// renderer::SceneOccluders). For what is small, quick or see-through:
// bullets, effects.
struct NotOccluding {};

}
