#pragma once

#include "animation/Pose.hpp"
#include "ascii/Terminal.hpp"
#include "components/GlobalTransform.hpp"
#include "components/components2d.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/EngineState.hpp"
#include "graphics/CameraView.hpp"
#include "graphics/SceneOccluders.hpp"
#include "graphics/Environment.hpp"
#include "graphics/DrawOrder.hpp"
#include "graphics/WindowInfo.hpp"
#include "graphics/components3d.hpp"
#include <chrono>
#include <unordered_map>
#include <vector>

namespace renderer {

// The models the AssetStore named so far; one that can't be read isn't there.
using ModelMap = std::unordered_map<AssetId, std::shared_ptr<anim::Model const>>;

// Draws a frame in the terminal. Same camera, placement and lighting
// rules as RaylibRenderSystem; see AsciiRenderer for what it leaves out.
//
// The 3D world is rendered as an image of kSubX x kSubY samples per cell:
// one ray per sample against every Plane, Cuboid and Sphere3D, and the
// triangles of every MeshRenderer rasterized into the same samples, the
// closest surface winning. Each sample is then lit. Each cell becomes the
// ASCII character, text color and background color that reproduce its
// samples best (least squares over the characters' shapes, see
// Glyphs.hpp): a flat area is a colored space, an edge or a detail picks
// the character drawing it. The 2D components are then laid over it, in
// WindowInfo pixels scaled to cells.
class AsciiRenderSystem : public ecs::BaseSystem<
    ecs::Components<
        ecs::GlobalTransform,
        components2d::Rect,
        components2d::Circle,
        components2d::Text,
        components2d::Visibility,
        components2d::Layer,
        components2d::Camera2D,
        components2d::WorldAnchor,
        components2d::CanvasTarget,
        components3d::Cuboid,
        components3d::CuboidChunk,
        components3d::Sphere3D,
        components3d::Camera,
        components3d::MeshRenderer,
        components3d::SkeletalAnimation,
        components3d::Pose,
        components3d::Light,
        components3d::Plane,
        components3d::Billboard,
        components3d::Text3D,
        components3d::NotOccluding
    >,
    ecs::Resources<ecs::EngineState, WindowInfo, Environment, CameraView, SceneOccluders>
> {
public:
    AsciiRenderSystem(Terminal& terminal, ModelMap const& models);
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Graphics; }

    // A cell is about twice as tall as wide: 2 x 4 samples are square.
    static constexpr int kSubX = 2;
    static constexpr int kSubY = 4;

    // The closest surface along a sample's ray, before lighting; distance
    // is infinite where the ray hit nothing.
    struct Sample {
        float distance;
        glm::vec3 normal;
        glm::vec3 albedo;
        float specular;
        // Billboards: the albedo as is, no lighting (fog still applies).
        bool unlit = false;
    };

private:
    using Clock = std::chrono::steady_clock;

    // A terminal can't take a new picture every few milliseconds the way
    // a window does; the frame rate is capped instead of waiting on vsync.
    static constexpr std::chrono::microseconds kFrameTime{ 1'000'000 / 30 };

    Terminal& _terminal;
    ModelMap const& _models;
    anim::LocalPose _pose;
    std::vector<glm::mat4> _bones;
    std::vector<glm::mat4> _skin;
    // Per sample, rebuilt every frame: its ray's world-space direction, the
    // closest hit, and its lit color. Then what each cell prints.
    std::vector<glm::vec3> _rays;
    std::vector<Sample> _samples;
    std::vector<glm::vec3> _colors;
    std::vector<Cell> _cells;
    // This frame's 2D, in the order it is drawn.
    std::vector<Drawn2D> _drawn_2d;
    // A model's posed vertices, reused from one entity to the next.
    std::vector<glm::vec3> _positions;
    std::vector<glm::vec3> _normals;
    Clock::time_point _next_frame{};
    // This frame's, swapped into the SceneOccluders resource once the
    // frame is drawn: what comes back is last frame's, refilled next
    // frame in its storage.
    SceneOccluders _occluders;
    // Boxes that did not move are not recomputed, see collect_occluders.
    OccluderCache _occluder_cache;
};

}
