// Headless tests of models and skeletons (engine/includes/animation), on the
// file given: bullethell's robot.

#include "animation/Pose.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include "ecs/Registry.hpp"
#include "graphics/AssetStore.hpp"
#include "graphics/SceneOccluders.hpp"
#include "systems/PoseSystem.hpp"
#include "systems/SkeletalAnimationSystem.hpp"
#include "systems/TransformSystem.hpp"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <glm/gtc/matrix_transform.hpp>
#include <iterator>
#include <string>

namespace {

int g_checks = 0;
int g_failures = 0;

#define CHECK(condition, ...)                                   \
    do {                                                        \
        ++g_checks;                                             \
        if (!(condition)) {                                     \
            ++g_failures;                                       \
            std::printf("%s:%d: ", __func__, __LINE__);         \
            std::printf(__VA_ARGS__);                           \
            std::printf("\n");                                  \
        }                                                       \
    } while (0)

std::string g_robot;

bool near(glm::vec3 a, glm::vec3 b, float by = 1e-3f) { return glm::length(a - b) < by; }
bool near(glm::mat4 const& a, glm::mat4 const& b, float by = 1e-3f)
{
    for (int c = 0; c < 4; ++c)
        if (glm::length(a[c] - b[c]) > by)
            return false;
    return true;
}
bool same_turn(glm::quat const& a, glm::quat const& b) { return std::abs(glm::dot(a, b)) > 0.99999f; }

std::vector<glm::mat4> bones_at(anim::Model const& model, int clip, float time, bool looping = true)
{
    anim::LocalPose pose;
    std::vector<glm::mat4> bones;
    anim::sample_clip(model, clip, time, looping, pose);
    anim::place_bones(model, pose, bones);
    return bones;
}

float furthest(std::vector<glm::mat4> const& a, std::vector<glm::mat4> const& b)
{
    float most = 0.0f;
    for (std::size_t i = 0; i < a.size(); ++i)
        most = std::max(most, glm::length(glm::vec3(a[i][3]) - glm::vec3(b[i][3])));
    return most;
}

void test_robot(anim::Model const& robot)
{
    CHECK(robot.bones.size() == 58 && robot.joints.size() == 43, "%zu bones, %zu joints", robot.bones.size(), robot.joints.size());
    CHECK(robot.inverse_binds.size() == 43 && robot.inverse_rests.size() == 43, "matrices missing");
    CHECK(robot.clips.size() == 14 && robot.find_clip("Robot_Running") == 6, "clips");
    CHECK(robot.find_clip("Nothing") == -1 && robot.find_bone("Nothing") == -1, "found what isn't");
    // Its mesh is named the same, further in the file.
    CHECK(robot.find_bone("Head") == 1, "the head is %d", robot.find_bone("Head"));
    CHECK(robot.triangles.size() > 1000 && robot.positions.size() == robot.vertex_weights.size(), "geometry");
    CHECK(glm::all(glm::lessThan(robot.low, robot.high)), "no size");

    // At rest, nothing is out of shape: a joint is where its vertices are bound.
    auto const rest = bones_at(robot, -1, 0.0f);
    std::vector<glm::mat4> skin;
    anim::skin_matrices(robot, rest, skin);
    for (auto const& matrix : skin)
        CHECK(std::isfinite(matrix[3][0]), "a joint nowhere");

    auto const under = anim::bones_under(robot, robot.find_bone("Torso"));
    auto const is_under = [&](char const *name) { return static_cast<bool>(under[static_cast<std::size_t>(robot.find_bone(name))]); };
    CHECK(is_under("Torso") && is_under("Palm1.R") && is_under("Head") && !is_under("Hips") && !is_under("UpperLeg.L"), "under the torso");
}

// What place_bones and blend_pose shorten, against glm's long way.
void test_shortcuts(anim::Model const& robot)
{
    anim::LocalPose from;
    anim::LocalPose to;
    for (float const apart : { 0.0f, 1.0f / 60.0f, 0.3f }) {
        anim::sample_clip(robot, 6, 0.2f, true, from);
        anim::sample_clip(robot, 6, 0.2f + apart, true, to);
        from[3].scale = { 1.0f, 2.0f, 0.5f };
        to[4].rotation = -to[4].rotation; // the same turn, said the other way
        anim::LocalPose blended = from;
        anim::blend_pose(blended, to, 0.4f);
        std::vector<glm::mat4> bones;
        anim::place_bones(robot, blended, bones);
        std::vector<glm::mat4> expected(bones.size());
        for (int const index : robot.parents_first) {
            auto const i = static_cast<std::size_t>(index);
            glm::mat4 const local = glm::translate(glm::mat4(1.0f), glm::mix(from[i].translation, to[i].translation, 0.4f))
                * glm::mat4_cast(glm::normalize(glm::slerp(from[i].rotation, to[i].rotation, 0.4f)))
                * glm::scale(glm::mat4(1.0f), glm::mix(from[i].scale, to[i].scale, 0.4f));
            int const parent = robot.bones[i].parent;
            expected[i] = parent < 0 ? local : expected[static_cast<std::size_t>(parent)] * local;
            for (int column = 0; column < 4; ++column)
                CHECK(glm::distance(bones[i][column], expected[i][column]) < 1e-4f, "bone %d, %f apart", index, apart);
        }
    }
}

void test_clips(anim::Model const& robot)
{
    int const run = robot.find_clip("Robot_Running");
    float const duration = robot.clips[static_cast<std::size_t>(run)].duration;
    auto const start = bones_at(robot, run, 0.1f);
    CHECK(furthest(start, bones_at(robot, run, 0.1f + duration)) < 1e-3f, "not the same a lap later");
    CHECK(furthest(start, bones_at(robot, run, 0.1f - duration)) < 1e-3f, "not the same a lap before");
    CHECK(furthest(start, bones_at(robot, run, 0.1f + duration * 0.5f)) > 0.05f, "it doesn't run");
    CHECK(furthest(bones_at(robot, run, duration, false), bones_at(robot, run, duration + 5.0f, false)) < 1e-6f, "not held at the end");
    CHECK(furthest(bones_at(robot, 99, 1.0f), bones_at(robot, -1, 0.0f)) == 0.0f, "a clip that isn't isn't at rest");
}

components3d::MeshRenderer robot_mesh(assets::AssetStore& store)
{
    components3d::MeshRenderer mesh;
    mesh.model = store.register_asset<assets::ModelAsset>(g_robot);
    mesh.rotation = { 0.0f, 180.0f, 0.0f };
    mesh.scale = 5.0f;
    return mesh;
}

// The whole of it, as Core runs it.
struct World {
    ecs::registry reg;
    ecs::entity robot = prepare();

    ecs::entity prepare()
    {
        reg.register_component<ecs::Transform>();
        reg.register_component<ecs::GlobalTransform>();
        reg.register_component<components3d::MeshRenderer>();
        reg.register_component<components3d::SkeletalAnimation>();
        reg.register_component<components3d::Pose>();
        reg.register_component<components3d::AnimationLayers>();
        reg.register_component<components3d::BoneRotations>();
        reg.register_component<components3d::AttachToBone>();
        reg.emplace_resource<anim::Models>();
        auto& store = reg.emplace_resource<assets::AssetStore>();
        auto clocks = reg.systems().add_system(std::make_unique<SkeletalAnimationSystem>());
        auto poses = reg.systems().add_system(std::make_unique<PoseSystem>());
        poses.depends_on(clocks);
        reg.systems().add_system(std::make_unique<TransformSystem>()).depends_on(poses);
        reg.systems().build_dependencies();

        auto const entity = reg.create_entity();
        reg.emplace_component<ecs::Transform>(entity).set_local_position({ 100.0f, 50.0f, 0.0f });
        reg.emplace_component<ecs::GlobalTransform>(entity);
        reg.emplace_component<components3d::MeshRenderer>(entity, robot_mesh(store));
        reg.emplace_component<components3d::SkeletalAnimation>(entity);
        reg.emplace_component<components3d::Pose>(entity);
        return entity;
    }
    template<typename T>
    T& get(ecs::entity e) { return *reg.get_components<T>()[e]; }
    components3d::Pose& pose() { return get<components3d::Pose>(robot); }
    void tick(float dt = 1.0f / 60.0f) { reg.run_tick(dt); }
};

void test_pose()
{
    World world;
    auto& animation = world.get<components3d::SkeletalAnimation>(world.robot);
    animation.clip = 6;
    world.tick();
    auto& pose = world.pose();
    CHECK(pose.model != nullptr, "the model wasn't read");
    if (!pose.model)
        return;
    anim::Model const& model = *pose.model;
    CHECK(furthest(pose.bones, bones_at(model, 6, 1.0f / 60.0f)) < 1e-5f, "not the clip's pose");

    // Drawn between the last two ticks.
    auto const before = pose.bones;
    world.tick();
    auto& poses = world.reg.get_components<components3d::Pose>();
    anim::draw_poses(poses, 0.0f);
    CHECK(furthest(pose.drawn, before) < 1e-5f, "0 isn't the previous tick");
    anim::draw_poses(poses, 1.0f);
    CHECK(furthest(pose.drawn, pose.bones) < 1e-5f, "1 isn't the last tick");
    anim::draw_poses(poses, 0.5f);
    CHECK(furthest(pose.drawn, before) > 1e-5f && furthest(pose.drawn, pose.bones) > 1e-5f, "nothing in between");

    // Once in a while: it holds, drawn the same whenever it is, then is where it would have been.
    world.reg.emplace_component<components3d::AnimationLayers>(world.robot).every = 4;
    int moved = 0;
    for (int i = 0; i < 8; ++i) {
        auto const last = pose.bones;
        std::uint32_t const revision = pose.revision;
        world.tick();
        anim::draw_poses(poses, 1.0f);
        bool const same = furthest(last, pose.bones) == 0.0f;
        moved += !same;
        if (same)
            CHECK(furthest(pose.drawn, pose.bones) < 1e-5f, "a held pose drawn elsewhere");
        else
            CHECK(pose.revision != revision && furthest(pose.bones, bones_at(model, 6, animation.time)) < 1e-5f, "late once worked out again");
    }
    CHECK(moved == 2, "worked out %d times in 8 ticks", moved);
    anim::draw_poses(poses, 0.3f);
    std::uint32_t const settled = pose.revision;
    world.tick();
    anim::draw_poses(poses, 0.0f);
    anim::draw_poses(poses, 0.6f);
    CHECK(pose.revision <= settled + 2, "drawn again though it holds");
    world.get<components3d::AnimationLayers>(world.robot).every = 1;
    world.tick();
    CHECK(furthest(pose.bones, bones_at(model, 6, animation.time)) < 1e-5f, "not at every tick again");

    // A change of clip without a fade: at once.
    animation.clip = 2;
    animation.time = 0.0f;
    world.tick();
    CHECK(furthest(pose.bones, bones_at(model, 2, 1.0f / 60.0f)) < 1e-5f, "a cut isn't one");

    // With one: from where it was, to the other, with no jump on the way.
    animation.clip = 6;
    animation.time = 0.0f;
    animation.fade = 0.2f;
    float most = 0.0f;
    float whole = furthest(pose.bones, bones_at(model, 6, 0.1f));
    for (int i = 0; i < 12; ++i) {
        auto const last = pose.bones;
        world.tick();
        most = std::max(most, furthest(last, pose.bones));
    }
    CHECK(most < whole * 0.5f, "jumped by %f of %f", most, whole);
    world.tick();
    CHECK(furthest(pose.bones, bones_at(model, 6, animation.time)) < 1e-4f, "still fading");

    // Paused: the same pose.
    auto const held = pose.bones;
    world.tick(0.0f);
    CHECK(furthest(held, pose.bones) < 1e-6f, "moved while paused");
}

void test_layers()
{
    World world;
    world.get<components3d::SkeletalAnimation>(world.robot).clip = 6;
    auto& layers = world.reg.emplace_component<components3d::AnimationLayers>(world.robot).layers;
    layers.push_back({ .clip = 12, .from_bone = "Torso" });
    world.tick();
    auto& pose = world.pose();
    anim::Model const& model = *pose.model;
    float const time = 1.0f / 60.0f;
    anim::LocalPose legs;
    anim::LocalPose arms;
    anim::sample_clip(model, 6, time, true, legs);
    anim::sample_clip(model, 12, time, true, arms);
    auto const turn = [&](char const *name, anim::LocalPose const& of) {
        auto const bone = static_cast<std::size_t>(model.find_bone(name));
        return same_turn(pose.local[bone].rotation, of[bone].rotation);
    };
    CHECK(turn("UpperLeg.L", legs) && turn("Hips", legs), "the legs don't run");
    CHECK(turn("UpperArm.R", arms) && turn("LowerArm.R", arms), "the arms don't wave");
    CHECK(!turn("UpperArm.R", legs), "nothing to tell them apart");

    layers[0].weight = 0.0f;
    world.tick();
    CHECK(furthest(pose.bones, bones_at(model, 6, 2 * time)) < 1e-5f, "seen without weight");
    CHECK(std::abs(layers[0].time - 2 * time) < 1e-5f, "its clock is stopped");
    // Nothing has that name: nothing plays, rather than everywhere.
    layers[0].weight = 1.0f;
    layers[0].from_bone = "Nothing";
    world.tick();
    CHECK(furthest(pose.bones, bones_at(model, 6, 3 * time)) < 1e-5f, "a missing bone took the whole body");
    layers[0].from_bone.clear();
    world.tick();
    CHECK(furthest(pose.bones, bones_at(model, 12, 4 * time)) < 1e-4f, "not the whole body");
}

void test_bone_rotations()
{
    World world;
    world.get<components3d::SkeletalAnimation>(world.robot).playing = false;
    world.tick();
    auto& pose = world.pose();
    auto const& mesh = world.get<components3d::MeshRenderer>(world.robot);
    auto const& global = world.get<ecs::GlobalTransform>(world.robot);
    auto where = [&](char const *bone) { return *anim::bone_placement(pose, mesh, global, bone); };
    auto const torso = where("Torso");
    auto const head = where("Head");
    auto const foot = where("Foot.L");
    CHECK(head[3].z > torso[3].z && torso[3].z > foot[3].z, "not standing");
    CHECK(std::abs(head[3].x - 100.0f) < 1.0f && std::abs(head[3].y - 50.0f) < 5.0f, "not where the entity is");

    // Bent forward (-y), around the sideways axis: the head goes with it, by
    // exactly that rotation around the torso.
    glm::quat const bend = glm::angleAxis(glm::radians(40.0f), Vec3{ 1.0f, 0.0f, 0.0f });
    world.reg.emplace_component<components3d::BoneRotations>(world.robot).turns = { { "Torso", bend }, { "Nothing", bend } };
    world.tick();
    glm::vec3 const expected = glm::vec3(torso[3]) + bend * glm::vec3(head[3] - torso[3]);
    CHECK(near(glm::vec3(where("Torso")[3]), glm::vec3(torso[3])), "the torso moved");
    CHECK(near(glm::vec3(where("Head")[3]), expected), "the head isn't where the bend puts it");
    CHECK(where("Head")[3].y < head[3].y - 0.5f, "bent backward");
    CHECK(near(where("Foot.L"), foot), "the foot moved");

    CHECK(!anim::bone_placement(pose, mesh, global, "Nothing"), "a bone that isn't is somewhere");
}

void test_attached()
{
    World world;
    world.get<components3d::SkeletalAnimation>(world.robot).clip = 6;
    auto const weapon = world.reg.create_entity();
    world.reg.emplace_component<ecs::Transform>(weapon).set_local_position({ 0.0f, 0.0f, 2.0f });
    world.reg.emplace_component<ecs::GlobalTransform>(weapon)._parent = world.robot;
    world.reg.emplace_component<components3d::AttachToBone>(weapon).bone = "Palm1.R";
    auto const sight = world.reg.create_entity();
    world.reg.emplace_component<ecs::Transform>(sight).set_local_position({ 1.0f, 0.0f, 0.0f });
    world.reg.emplace_component<ecs::GlobalTransform>(sight)._parent = weapon;

    // Wherever the robot goes and turns, the same tick.
    glm::vec3 last(0.0f);
    for (int i = 0; i < 20; ++i) {
        auto& transform = world.get<ecs::Transform>(world.robot);
        if (i > 5) {
            transform.set_local_position({ 100.0f + static_cast<float>(i), 50.0f, 3.0f });
            transform.set_local_rotation(glm::angleAxis(static_cast<float>(i) * 0.2f, Vec3{ 0.0f, 0.0f, 1.0f }));
        }
        world.tick();
        auto const& global = world.get<ecs::GlobalTransform>(world.robot);
        auto const& mesh = world.get<components3d::MeshRenderer>(world.robot);
        auto const& pose = world.pose();
        auto const hand = *anim::bone_placement(pose, mesh, global, "Palm1.R");
        auto const& placed = world.get<ecs::GlobalTransform>(weapon);
        CHECK(near(placed.matrix, hand * world.get<ecs::Transform>(weapon).get_local_matrix()), "not in the hand at tick %d", i);
        CHECK(near(placed.get_scale(), glm::vec3(1.0f)), "the weapon has the model's scale");
        CHECK(near(glm::vec3(world.get<ecs::GlobalTransform>(sight).matrix[3]),
            glm::vec3(placed.matrix * glm::vec4(1.0f, 0.0f, 0.0f, 1.0f))), "the sight isn't on the weapon");
        // Where the renderers draw the bone.
        glm::mat4 const drawn = renderer::mesh_render_matrix(global, mesh)
            * pose.bones[static_cast<std::size_t>(pose.model->find_bone("Palm1.R"))];
        CHECK(near(renderer::swap_yz(glm::vec3(drawn[3])), glm::vec3(hand[3])), "not where it is drawn");
        CHECK(i == 0 || !near(last, glm::vec3(hand[3]), 1e-4f), "the hand doesn't move");
        last = glm::vec3(hand[3]);
    }

    // No such bone, then no skeleton: on the parent as usual.
    world.get<components3d::AttachToBone>(weapon).bone = "Nothing";
    world.tick();
    CHECK(near(world.get<ecs::GlobalTransform>(weapon).matrix, world.get<ecs::GlobalTransform>(world.robot).matrix
        * world.get<ecs::Transform>(weapon).get_local_matrix()), "not on its parent");
    world.get<components3d::AttachToBone>(weapon).bone = "Palm1.R";
    world.tick();
    world.reg.remove_component<components3d::Pose>(world.robot);
    world.tick();
    CHECK(near(world.get<ecs::GlobalTransform>(weapon).matrix, world.get<ecs::GlobalTransform>(world.robot).matrix
        * world.get<ecs::Transform>(weapon).get_local_matrix()), "still in a hand that is gone");
    world.reg.delete_entity(world.robot);
    world.tick();
}

// Files that are wrong: refused, with a reason, and nothing read out of them.
void test_bad_files()
{
    std::string error;
    CHECK(!anim::load_model("./nothing.glb", error) && !error.empty(), "read what isn't");
    std::ifstream in(g_robot, std::ios::binary);
    std::string const good{ std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
    CHECK(anim::parse_model(good, "", error) != nullptr, "%s", error.c_str());
    for (std::size_t const length : { std::size_t{ 0 }, std::size_t{ 3 }, std::size_t{ 11 }, std::size_t{ 20 }, std::size_t{ 5000 }, good.size() / 2, good.size() - 1 }) {
        error.clear();
        CHECK(!anim::parse_model(std::string_view(good).substr(0, length), "", error) && !error.empty(), "cut at %zu accepted", length);
    }

    // A triangle, its data in the text. Then the same, each time one thing off.
    std::string const triangle = R"({"asset":{"version":"2.0"},"scene":0,
        "nodes":[{"name":"up","translation":[0,2,0],"children":[1]},{"mesh":0}],
        "meshes":[{"primitives":[{"attributes":{"POSITION":0},"material":0}]}],
        "materials":[{"pbrMetallicRoughness":{"baseColorFactor":[1,0,0,1]}}],
        "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"}],
        "bufferViews":[{"buffer":0,"byteLength":36}],
        "buffers":[{"byteLength":36,"uri":"data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAA"}]})";
    auto const model = anim::parse_model(triangle, "", error);
    CHECK(model != nullptr, "%s", error.c_str());
    if (model) {
        CHECK(model->triangles.size() == 1 && model->triangles[0].color == glm::vec3(1.0f, 0.0f, 0.0f), "not a red triangle");
        CHECK(near(model->low, { 0.0f, 2.0f, 0.0f }) && near(model->high, { 1.0f, 3.0f, 0.0f }), "not where its node puts it");
        // Nothing to animate: still a pose, for what follows its nodes.
        CHECK(near(glm::vec3(bones_at(*model, 0, 1.0f)[1][3]), { 0.0f, 2.0f, 0.0f }), "its node isn't placed");
    }
    struct { char const *what, *from, *to; } const cases[] = {
        { "too many vertices", "\"count\":3", "\"count\":4" },
        { "a huge count", "\"count\":3", "\"count\":4611686018427387904" },
        { "a negative count", "\"count\":3", "\"count\":-1" },
        { "a huge offset", "\"byteLength\":36}]", "\"byteLength\":36,\"byteOffset\":18446744073709551600}]" },
        { "a huge stride", "\"byteLength\":36}]", "\"byteLength\":36,\"byteStride\":9223372036854775807}]" },
        { "an accessor that isn't", "\"POSITION\":0", "\"POSITION\":7" },
        { "a child that isn't", "\"children\":[1]", "\"children\":[9]" },
        { "nodes in a loop", "{\"mesh\":0}", "{\"mesh\":0,\"children\":[0]}" },
        { "a mesh that isn't", "\"mesh\":0", "\"mesh\":3" },
        { "a wrong type", "[0,2,0]", "\"up\"" },
        { "a short vector", "[0,2,0]", "[0,2]" },
    };
    for (auto const& test : cases) {
        std::string text = triangle;
        auto const found = text.find(test.from);
        CHECK(found != std::string::npos, "nothing to change for %s", test.what);
        text.replace(found, std::strlen(test.from), test.to);
        error.clear();
        CHECK(!anim::parse_model(text, "", error) && !error.empty(), "%s accepted", test.what);
    }
}

}

int main(int argc, char **argv)
{
    if (argc != 2 || !std::strcmp(argv[1], "--help") || !std::strcmp(argv[1], "-h")) {
        std::printf("usage: %s <Robot.glb>\nChecks the models and skeletons of the engine, without a window.\n"
                    "Example: ctest --test-dir build-tests -R animation\n", argv[0]);
        return argc == 2 ? 0 : 1;
    }
    g_robot = argv[1];
    std::string error;
    auto const robot = anim::load_model(g_robot, error);
    CHECK(robot != nullptr, "%s", error.c_str());
    if (robot) {
        test_robot(*robot);
        test_shortcuts(*robot);
    test_clips(*robot);
        test_pose();
        test_layers();
        test_bone_rotations();
        test_attached();
    }
    test_bad_files();
    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
