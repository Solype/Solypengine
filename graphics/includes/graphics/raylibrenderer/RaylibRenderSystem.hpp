#pragma once
#include "RaylibRenderer.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Command.hpp"
#include "ecs/EngineState.hpp"
#include "animation/Pose.hpp"
#include "components/GlobalTransform.hpp"
#include "components/components2d.hpp"
#include "graphics/components3d.hpp"
#include "graphics/CameraView.hpp"
#include "graphics/SceneOccluders.hpp"
#include "graphics/Environment.hpp"
#include "graphics/HiddenBoxes.hpp"
#include "graphics/LightGrid.hpp"
#include "graphics/UiOverlay.hpp"
#include "graphics/DrawOrder.hpp"
#include "graphics/WindowInfo.hpp"
#include "graphics/RenderScale.hpp"
#include "graphics/raylibrenderer/CardClock.hpp"
#include <memory>
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <unordered_map>
#include <vector>

namespace renderer {

class RaylibRenderSystem : public ecs::BaseSystem<
    ecs::Components<ecs::RdComp<ecs::GlobalTransform, components2d::Rect, components2d::RectStyle, components2d::Opacity, components2d::Clip, components2d::Circle,
        components2d::Sprite, components2d::SpriteFrame, components2d::Text, components2d::Visibility, components2d::Layer, components2d::Camera2D, components2d::WorldAnchor,
        components2d::CanvasTarget, components3d::Cuboid, components3d::CuboidChunk, components3d::Relief, components3d::Sphere3D, components3d::Camera,
        components3d::MeshRenderer, components3d::SkeletalAnimation, components3d::Pose, components3d::MaterialColors, components3d::Highlight, components3d::Light,
        components3d::Plane, components3d::Material, components3d::Billboard, components3d::Particles, components3d::Text3D, components3d::NotOccluding>,
        ecs::RWComp<>>,
    ecs::Resources<
#ifdef SOLYPENGINE_EDITOR_TOOLS
        UiOverlay,
#endif
        ecs::EngineState, WindowInfo, Environment, LightGrid, CameraView, SceneOccluders>
> {

public:
    explicit RaylibRenderSystem(RaylibRenderer const& renderer);
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Graphics; }

private:
    RaylibRenderer const& _renderer;
    // Last WindowInfo::effective_cursor_mode() actually applied to the backend, so it
    // only gets re-applied when a system changes it (empty until the
    // first frame applies the initial one).
    std::optional<WindowInfo::CursorMode> _applied_cursor_mode;
    // The same, of WindowInfo::fullscreen.
    bool _fullscreen = false;
    bool _vsync = false;
    // This frame's 2D, in the order it is drawn. Its storage is kept.
    std::vector<Drawn2D> _drawn_2d;
    // This frame's, swapped into the SceneOccluders resource once the
    // frame is drawn: what comes back is last frame's, refilled next
    // frame in its storage.
    SceneOccluders _occluders;
    // Boxes that did not move are not recomputed, see collect_occluders.
    OccluderCache _occluder_cache;
    // Every light this frame, kept for its storage (see select_lights).
    std::vector<SceneUniforms::Light> _all_lights;
    // The LightGrid as a picture, of which revision, and how many of its layers
    // are side by side in it.
    void show_light_grid(LightGrid const& grid, SceneUniforms& scene);
    Texture2D _light_grid{};
    std::uint32_t _light_grid_revision = 0;
    std::vector<LightGrid::Cell> _light_grid_picture;
    // Cuboids and spheres waiting for their instanced draw, by look
    // (color and specular packed), kept for their storage.
    using BatchMap = std::unordered_map<std::uint64_t, std::vector<Matrix>>;
    BatchMap _cube_batches;
    std::vector<Matrix> _solid_cubes;
    // The boxes of each CuboidChunk, by entity, ready for those batches: only
    // made again when the chunk moves or its boxes change.
    struct ChunkBoxes {
        glm::mat4 placement{ 0.0f };
        std::uint64_t revision = 0;
        std::uint32_t last_drawn = 0;
        std::uint64_t made = 0; // another number each time it is
        glm::mat4 around{ 1.0f }; // the box all of them are in
        std::vector<glm::mat4> walls; // those one doesn't see through
        std::vector<std::pair<std::uint64_t, std::vector<Matrix>>> looks;
    };
    std::vector<std::unique_ptr<ChunkBoxes>> _chunk_boxes; // by entity
    // Each Relief on the graphics card, by entity, and the ones in view.
    struct ReliefMesh {
        Mesh mesh{};
        std::uint32_t revision = 0;
        std::uint32_t last_drawn = 0;
        glm::vec3 low{ 0.0f }, high{ 0.0f }; // render axes, of the entity's space
    };
    std::unordered_map<std::size_t, ReliefMesh> _relief_meshes;
    struct ReliefInView {
        float away;
        ecs::entity entity;
        ReliefMesh const* ready;
        glm::mat4 placement;
    };
    std::vector<ReliefInView> _reliefs;
    static void load_relief(ReliefMesh& ready, components3d::Relief const& relief);
    std::uint32_t _frames_drawn = 0;
    std::uint64_t _chunks_made = 0;
    // What the walls hide from a view, and the chunks they don't.
    struct InView {
        struct Chunk {
            float away;
            ChunkBoxes const* boxes;
            bool hides;
        };
        HiddenBoxes hidden;
        std::vector<Chunk> chunks;
        // The view and the chunks it was made for.
        glm::mat4 to_clip{ 0.0f };
        std::uint64_t made_for = 0;
    };
    InView _in_view;
    // The sun's: most often the same from one frame to the next, and longer to
    // make, as it is of the whole level.
    InView _in_sun;
    std::vector<InView::Chunk> _chunks_around;
    // The shadows of what doesn't move (RaylibRenderer::begin_still_shadows): what
    // makes them, and what the ones kept were made for.
    struct Resting {
        std::size_t model;
        glm::mat4 placement;
        std::uint32_t since;
        std::uint32_t seen;
    };
    std::unordered_map<std::size_t, Resting> _resting;
    std::vector<Matrix> _still_cubes;
    std::map<std::size_t, std::vector<RaylibRenderer::ModelInstance>> _still_models;
    std::vector<ecs::entity> _alone;
    // Environment::render_fps: how long the card takes, and the size that goes with it.
    CardClock _card;
    RenderScale _scale;

    // The lamps' shadows (RaylibRenderer::begin_lamp_shadows): whose each row is, and
    // what each of its sides was made of. What may cast some, kept for its storage.
    struct LampRow {
        std::size_t lamp = 0;
        bool taken = false;
        std::array<std::uint64_t, 6> made_of{};
        std::array<std::uint64_t, 6> still_of{}; // what was still around it, the last time
        // What is on it under what moves, if it is kept apart, and where that is.
        std::array<std::uint64_t, 6> under{};
        std::array<RaylibRenderer::LampPart, 6> moved{};
    };
    std::array<LampRow, static_cast<std::size_t>(SceneUniforms::kMaxLampShadows)> _lamp_rows{};
    struct Caster {
        enum class Kind { Box, Chunk, Ball, Relief, Model } kind;
        ecs::entity entity;
        glm::vec3 center;
        float radius;
        Matrix placement;
        std::uint64_t look; // another number when it changes in any way
        bool still; // the same for some frames
    };
    std::vector<Caster> _casters;
    // The look of each at the frame before and for how many it is the same, by entity and kind.
    struct LastLook {
        std::uint64_t look = 0;
        std::uint32_t same = 0;
    };
    std::vector<std::array<LastLook, 5>> _last_looks;
    // Sides of lamps with only what is still: what they are made of, and when each was last of use.
    struct LampStill {
        std::uint64_t made_of = 0, used = 0;
    };
    std::array<LampStill, static_cast<std::size_t>(RaylibRenderer::kLampStills)> _lamp_stills{};
    bool _still_made = false;
    glm::mat4 _still_to_clip{ 0.0f };
    std::uint64_t _still_for = 0;
    std::array<BatchMap, RaylibRenderer::kBallDetails> _sphere_batches; // one for each ball_detail
    // Models waiting for their instanced draw, by model and specular
    // (its bits).
    std::map<std::pair<std::size_t, std::uint32_t>, std::vector<RaylibRenderer::ModelInstance>> _model_batches;
};
}
