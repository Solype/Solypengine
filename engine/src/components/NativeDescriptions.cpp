#include "components/NativeDescriptions.hpp"
#include "components/AudioSource.hpp"
#include "animation/Pose.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Hierarchy.hpp"
#include "components/MusicSource.hpp"
#include "components/Name.hpp"
#include "components/Transform.hpp"
#include "components/components2d.hpp"
#include "graphics/components3d.hpp"
#include "input/PlayerInput.hpp"

namespace {

constexpr float kHuge = 1.0e6f;

void describe_common(ecs::registry& reg)
{
    reg.describe_component<ecs::Name>()
        .field("value", &ecs::Name::value);

    // Through the setters: they mark it dirty, for TransformSystem.
    reg.describe_component<ecs::Transform>()
        .property("position", [](ecs::Transform const& t) { return t.get_local_position(); },
            [](ecs::Transform& t, glm::vec3 v) { t.set_local_position(v); })
        .property("rotation", [](ecs::Transform const& t) { return t.get_local_rotation(); },
            [](ecs::Transform& t, glm::quat v) { t.set_local_rotation(v); })
        .property("scale", [](ecs::Transform const& t) { return t.get_local_scale(); },
            [](ecs::Transform& t, glm::vec3 v) { t.set_local_scale(v); }).step(0.01f);

    // The matrix comes from Transform: nothing to edit there.
    reg.describe_component<ecs::GlobalTransform>()
        .select_entity("parent", &ecs::GlobalTransform::_parent)
#ifdef SOLYPENGINE_EDITOR_TOOLS
        // Changed alone, the entity would jump.
        .refuse_if(ecs::parent_refusal)
        .assign_with(ecs::set_parent)
#endif
        ;

    reg.describe_component<audio::AudioSource>()
        .field("sound", &audio::AudioSource::sound)
        .field("play_requested", &audio::AudioSource::play_requested)
        .field("stop_requested", &audio::AudioSource::stop_requested)
        .field("looping", &audio::AudioSource::looping)
        .read_only("is_playing", &audio::AudioSource::is_playing)
        .property("volume", [](audio::AudioSource const& s) { return s.playback.volume; },
            [](audio::AudioSource& s, float v) { s.playback.volume = v; }).range(0.0f, 10.0f).step(0.01f)
        .property("pitch", [](audio::AudioSource const& s) { return s.playback.pitch; },
            [](audio::AudioSource& s, float v) { s.playback.pitch = v; }).range(0.01f, 10.0f).step(0.01f)
        .property("spatial", [](audio::AudioSource const& s) { return s.playback.spatial; },
            [](audio::AudioSource& s, bool v) { s.playback.spatial = v; })
        .property("min_distance", [](audio::AudioSource const& s) { return s.playback.min_distance; },
            [](audio::AudioSource& s, float v) { s.playback.min_distance = v; }).range(0.0f, kHuge).step(1.0f)
        .property("max_distance", [](audio::AudioSource const& s) { return s.playback.max_distance; },
            [](audio::AudioSource& s, float v) { s.playback.max_distance = v; }).range(0.0f, kHuge).step(1.0f)
        .property("linear", [](audio::AudioSource const& s) { return s.playback.rolloff == audio::Rolloff::Linear; },
            [](audio::AudioSource& s, bool v) { s.playback.rolloff = v ? audio::Rolloff::Linear : audio::Rolloff::Natural; });
    reg.describe_component<audio::AudioListener>()
        .field("volume", &audio::AudioListener::volume).range(0.0f, 1.0f).step(0.01f);

    reg.describe_component<audio::MusicSource>()
        .field("music", &audio::MusicSource::music)
        .field("play_requested", &audio::MusicSource::play_requested)
        .field("stop_requested", &audio::MusicSource::stop_requested)
        .field("looping", &audio::MusicSource::looping)
        .read_only("is_playing", &audio::MusicSource::is_playing);

    // Written every frame by whoever drives it.
    reg.describe_component<input::PlayerInput>()
        .read_only("buttons", &input::PlayerInput::buttons).mask()
        .read_only("tick", &input::PlayerInput::tick);
}

void describe_2d(ecs::registry& reg)
{
    using namespace components2d;

    reg.describe_component<Sprite>()
        .field("texture", &Sprite::texture)
        .field("origin", &Sprite::origin)
        .field("tint", &Sprite::tint)
        .field("size", &Sprite::size).range(0.0f, kHuge).step(1.0f);

    reg.describe_component<SpriteFrame>()
        .field("offset", &SpriteFrame::offset)
        .field("size", &SpriteFrame::size);

    reg.describe_component<SpriteAnimation>()
        .field("frame_size", &SpriteAnimation::frame_size)
        .field("frame_count", &SpriteAnimation::frame_count).range(1.0f, kHuge)
        .field("columns", &SpriteAnimation::columns).range(1.0f, kHuge)
        .field("frame_duration", &SpriteAnimation::frame_duration).range(0.001f, 60.0f).step(0.005f)
        .field("looping", &SpriteAnimation::looping)
        .read_only("current_frame", &SpriteAnimation::current_frame);

    reg.describe_component<Rect>()
        .field("size", &Rect::size)
        .field("color", &Rect::color);

    reg.describe_component<RectStyle>()
        .field("radius", &RectStyle::radius).range(0.0f, kHuge).step(0.5f)
        .enumeration("gradient", &RectStyle::gradient, { "None", "Down", "Across" })
        .field("end_color", &RectStyle::end_color)
        .field("border", &RectStyle::border).range(0.0f, kHuge).step(0.1f)
        .field("border_color", &RectStyle::border_color)
        .field("shadow", &RectStyle::shadow).range(0.0f, kHuge).step(0.5f)
        .field("shadow_color", &RectStyle::shadow_color)
        .field("shadow_offset", &RectStyle::shadow_offset).step(0.5f);

    reg.describe_component<Circle>()
        .field("radius", &Circle::radius).range(0.0f, kHuge)
        .field("color", &Circle::color);

    reg.describe_component<Text>()
        .field("content", &Text::content)
        .field("font", &Text::font)
        .field("size", &Text::size).range(1.0f, 1000.0f)
        .field("color", &Text::color)
        .enumeration("align", &Text::align, { "Left", "Center", "Right" });

    reg.describe_component<Visibility>()
        .field("visible", &Visibility::visible);

    reg.describe_component<Opacity>()
        .field("value", &Opacity::value).range(0.0f, 1.0f).step(0.01f);

    reg.describe_component<Clip>()
        .field("position", &Clip::position)
        .field("size", &Clip::size).range(0.0f, kHuge);

    reg.describe_component<Layer>()
        .field("order", &Layer::order);

    reg.describe_component<WorldAnchor>()
        .field("world_offset", &WorldAnchor::world_offset)
        .field("screen_offset", &WorldAnchor::screen_offset)
        .field("max_distance", &WorldAnchor::max_distance).range(0.0f, kHuge)
        .field("reference_distance", &WorldAnchor::reference_distance).range(0.0f, kHuge)
        .field("min_scale", &WorldAnchor::min_scale).range(0.0f, 100.0f).step(0.01f)
        .field("max_scale", &WorldAnchor::max_scale).range(0.0f, 100.0f).step(0.01f)
        .field("occluded", &WorldAnchor::occluded);

    reg.describe_component<CanvasTarget>()
        .field("target", &CanvasTarget::target);

    reg.describe_component<Camera2D>()
        .field("rotation", &Camera2D::rotation)
        .field("zoom", &Camera2D::zoom).range(0.001f, 1000.0f).step(0.01f)
        .field("active", &Camera2D::active);
}

void describe_3d(ecs::registry& reg)
{
    using namespace components3d;
    std::vector<std::string> const facings{ "Camera", "Upright", "Fixed" };

    reg.describe_component<MeshRenderer>()
        .field("model", &MeshRenderer::model)
        .field("tint", &MeshRenderer::tint)
        .field("offset", &MeshRenderer::offset)
        .field("rotation", &MeshRenderer::rotation).step(1.0f)
        .field("scale", &MeshRenderer::scale).step(0.01f)
        .field("specular", &MeshRenderer::specular).range(0.0f, 100.0f).step(0.01f);

    reg.describe_component<SkeletalAnimation>()
        .field("clip", &SkeletalAnimation::clip).range(0.0f, kHuge)
        .field("time", &SkeletalAnimation::time).range(0.0f, kHuge).step(0.01f)
        .field("speed", &SkeletalAnimation::speed).step(0.01f)
        .field("looping", &SkeletalAnimation::looping)
        .field("playing", &SkeletalAnimation::playing)
        .field("fade", &SkeletalAnimation::fade).range(0.0f, 10.0f).step(0.01f);

    // Layers and turned bones are lists, which a FieldValue can't hold:
    // they are made by code.
    reg.describe_component<Pose>();
    reg.describe_component<AttachToBone>()
        .field("bone", &AttachToBone::bone);

    reg.describe_component<Light>()
        .enumeration("type", &Light::type, { "Ambient", "Directional", "Point", "Spot" })
        .field("color", &Light::color)
        .field("intensity", &Light::intensity).range(0.0f, 1000.0f).step(0.01f)
        .field("direction", &Light::direction).step(0.01f)
        .field("range", &Light::range).range(0.0f, kHuge).step(1.0f)
        .field("inner_angle", &Light::inner_angle).range(0.0f, 90.0f)
        .field("outer_angle", &Light::outer_angle).range(0.0f, 90.0f);

    // Its shader params aren't listed: a FieldValue holds no list.
    reg.describe_component<Material>()
        .field("shader", &Material::shader)
        .field("texture", &Material::texture);

    std::vector<std::string> const surfaces{ "Flat", "Brick", "Concrete", "Wood", "Fabric", "Metal", "Tiles", "Planks", "Grass", "Asphalt", "Carpet" };
    reg.describe_component<Plane>()
        .field("size", &Plane::size).step(1.0f)
        .field("color", &Plane::color)
        .field("checker_color", &Plane::checker_color)
        .field("tile_size", &Plane::tile_size).range(0.0f, kHuge)
        .field("infinite", &Plane::infinite)
        .field("specular", &Plane::specular).range(0.0f, 100.0f).step(0.01f)
        .enumeration("surface", &Plane::surface, surfaces);

    reg.describe_component<Cuboid>()
        .field("size", &Cuboid::size)
        .field("color", &Cuboid::color)
        .field("specular", &Cuboid::specular).range(0.0f, 100.0f).step(0.01f)
        .enumeration("surface", &Cuboid::surface, surfaces);

    reg.describe_component<Sphere3D>()
        .field("radius", &Sphere3D::radius).range(0.0f, kHuge)
        .field("color", &Sphere3D::color)
        .field("specular", &Sphere3D::specular).range(0.0f, 100.0f).step(0.01f);

    reg.describe_component<Camera>()
        .field("fov", &Camera::fov).range(1.0f, 179.0f)
        .field("near_plane", &Camera::near_plane).range(0.001f, kHuge).step(0.01f)
        .field("far_plane", &Camera::far_plane).range(0.01f, kHuge).step(1.0f)
        .field("distance", &Camera::distance).range(0.0f, kHuge)
        .field("roll", &Camera::roll).range(-180.0f, 180.0f)
        .field("pitch", &Camera::pitch).range(-89.0f, 89.0f)
        .field("active", &Camera::active)
        .field("target", &Camera::target);

    reg.describe_component<Billboard>()
        .field("texture", &Billboard::texture)
        .field("size", &Billboard::size)
        .field("tint", &Billboard::tint)
        .enumeration("facing", &Billboard::facing, facings)
        .field("pivot", &Billboard::pivot).step(0.01f)
        .field("offset", &Billboard::offset)
        .field("cast_shadows", &Billboard::cast_shadows);

    reg.describe_component<Particles>()
        .field("texture", &Particles::texture)
        .enumeration("shape", &Particles::shape, { "Square", "Soft" })
        .field("frames", &Particles::frames).range(1.0f, 64.0f).step(1.0f)
        .field("count", &Particles::count).range(0.0f, 2000.0f)
        .field("seed", &Particles::seed)
        .field("life", &Particles::life)
        .field("over", &Particles::over).range(0.0f, 600.0f).step(0.05f)
        .field("looping", &Particles::looping)
        .field("removes", &Particles::removes)
        .field("box", &Particles::box)
        .field("direction", &Particles::direction)
        .field("spread", &Particles::spread).range(0.0f, 1.0f).step(0.01f)
        .field("speed", &Particles::speed)
        .field("drag", &Particles::drag).range(0.0f, 100.0f).step(0.1f)
        .field("gravity", &Particles::gravity)
        .field("wind", &Particles::wind)
        .field("floor", &Particles::floor)
        .field("size", &Particles::size)
        .field("grows", &Particles::grows).range(0.0f, 100.0f).step(0.1f)
        .field("stretch", &Particles::stretch).range(0.0f, 1.0f).step(0.005f)
        .field("spin", &Particles::spin)
        .field("from", &Particles::from)
        .field("middle", &Particles::middle)
        .field("middle_at", &Particles::middle_at).range(0.0f, 1.0f).step(0.01f)
        .field("to", &Particles::to)
        .field("glows", &Particles::glows)
        .read_only("age", &Particles::age);

    reg.describe_component<Text3D>()
        .field("content", &Text3D::content)
        .field("font", &Text3D::font)
        .field("size", &Text3D::size).range(0.01f, kHuge)
        .field("color", &Text3D::color)
        .enumeration("facing", &Text3D::facing, facings)
        .enumeration("align", &Text3D::align, { "Left", "Center", "Right" })
        .field("offset", &Text3D::offset);

    reg.describe_component<NotOccluding>();
}

}

void describe_native_components(ecs::registry& reg)
{
    describe_common(reg);
    describe_2d(reg);
    describe_3d(reg);
}
