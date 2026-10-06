# Solypengine

Little game engine to see if I can do more than the shitty engine I had to do in 3rd year.

A C++20 engine built around a parallel ECS, with the renderer and the game
both loaded at runtime as plugins (`.so`). The showcase game, **bullethell**,
is a third-person arena shooter: animated robots drop from the sky, crates
topple, everything runs on the engine's own 3D rigid-body physics.

> This README is also the working reference for the codebase (architecture,
> conventions, pitfalls). Keep it up to date when one of those changes.

---

## Features

- **ECS**: sparse-array components, typed resources (each behind its own
  mutex), per-frame event queues, deferred `Command`s, and a scheduler that
  layers `Game` systems into parallel batches from the components they
  declare.
- **Plugin architecture**: the engine executable knows nothing about raylib
  or the game. It scans `./renderers` and `./games`, `dlopen`s them and calls
  their `extern "C" starter()`.
- **3D rendering** (raylib backend): glTF/OBJ/IQM models, GPU skinning with
  merged meshes and precomputed poses, up to 8 dynamic lights (ambient,
  directional, point, spot), Blinn-Phong, shadow mapping with PCF, distance
  fog, an infinite checkerboard floor, custom game shaders
  (`#include "lighting.glsl"`), and shader hot reload.
- **2D rendering**: sprites, sprite animations, text, rects, circles. With a
  3D camera active, every 2D component becomes a screen-space overlay
  (HUD and menus).
- **In-house 3D physics**: boxes, spheres and infinite planes; dynamic,
  kinematic and static bodies; a sequential-impulse solver (friction,
  restitution, stacking, warm starting), sub-steps of at most 1/120 s, a
  sorted 3D grid broadphase, sleeping, raycast and overlap queries, contact
  and landing events. Covered by headless tests.
- **2D physics** (legacy, for 2D games): `Collider2D`, `SpatialGrid`
  broadphase, `Velocity`, gravity.
- **Input / audio / assets**: key and mouse `ButtonInput` resources, input
  events, a locked cursor for mouse-look, sounds and music, and an
  `AssetStore` that games can register into at any time.

## Building

Requirements: CMake ≥ 3.20, a C++20 compiler (GCC or Clang), and the
system libraries raylib needs on Linux (X11/Wayland, OpenGL). raylib 5.5 and
glm 1.0.1 are downloaded automatically by `FetchContent`.

```bash
./build.sh            # Debug  -> build/          (-O0, AddressSanitizer)
./build.sh release    # Release -> build-release/  (-O3, no ASan)
./build.sh test       # headless tests -> build-tests/ (Debug + ASan, no raylib)
./solypengine         # run from the repo root
```

- `-DSOLYPENGINE_GRAPHICS=OFF` builds **without the graphics library**:
  raylib is neither downloaded nor compiled, and the renderer plugin is
  skipped. You get the engine, the games and the tests, but no renderer to
  run a game with. `./build.sh test` uses it.

- The two build types use separate directories, so switching between them
  never needs a clean rebuild.
- **Never judge performance on a Debug build.** ASan combined with `-O0` is
  about 20× slower on the ECS and physics hot paths.
- Outputs land in the source tree: `./solypengine` (engine),
  `./renderers/libgraphics.so` (and `shaders/`),
  `./games/libbullethell.so` (with `Robot.glb` and `shaders/`). All of them
  are git-ignored.
- Windows is **not supported yet**. `build.bat` (MinGW) is outdated; see the
  "Compatibilité Windows" section of `TODO.md`.

### Tests

```bash
./build.sh test                     # build + run all headless tests under ASan
ctest --test-dir build-release      # or build/, once built
```

Both suites run with no window and no plugin:
- `engine/tests/physics3d_tests.cpp` covers the 3D physics core (no ECS);
- `engine/tests/ecs_tests.cpp` covers the ECS registry (components, entity
  id recycling including concurrent reserves, resources, events).

### Profiling systems (Debug only)

Debug builds print a table every 5 s on stdout: the average and max time
of each frame phase (Input, Game wall time, Graphics, command flush) and of
every system, sorted by cost. For the Game phase, the sum of its systems'
times is also shown next to its wall time. A ratio below 1 means
dispatching systems to the thread pool costs more than running them in
parallel saves. `SOLYPENGINE_PROFILE=0` turns it off and
`SOLYPENGINE_PROFILE=<seconds>` changes the interval. Release builds
compile it out (`NDEBUG`).

Debug timings are inflated by ASan and `-O0`, and not evenly across
systems: read them as relative weights and spikes, then confirm in Release.

## Playing bullethell

| Input | Action |
|---|---|
| Mouse | Turn (yaw) / camera pitch |
| ZQSD on AZERTY (WASD on QWERTY, physical keys) | Move relative to the camera |
| Space | Jump (only when grounded) |
| Left mouse button (hold) | Fire |
| Escape | Pause / resume |
| Arrows + Enter | Navigate menus |
| F3 | Debug overlay (FPS, ms/frame, entities, physics stats) |

---

## Repository layout

```
engine/       Executable: Core loop, ECS, physics, native systems, plugin interfaces
  includes/
    ecs/          registry, SparseArray, BaseSystem, SystemAccessor, Command, Event, Resource, scheduler
    components/   Transform, GlobalTransform, Collider2D/3D, RigidBody(3D), Velocity, Audio...
    systems/      Movement, Transform, Collision, Gravity, PhysicsSystem3D, Sprite/SkeletalAnimation
    physics/      PhysicsWorld3D, Narrowphase3D, events (Collision, Contact3D, Landed)
    graphics/     IRenderer, AssetStore, components3d, Color, WindowInfo, Environment
    input/        KeyCode, MouseButton, ButtonInput, InputEvents
    game/         GameInterface (contract for game plugins)
  tests/        headless physics tests
graphics/     Renderer plugin (raylib): render, input, audio, asset loading systems
  shaders/      lit.vs/.fs, depth.fs, lighting.glsl (single source; copied + embedded at build)
bullethell/   Game plugin: systems, components, Robot.glb, shaders/dissolve.fs
unused/       (git-ignored) old 2D demo game, sprite packs, unreferenced assets
TODO.md       (git-ignored) personal roadmap, in French
```

## Architecture

### Startup (`engine/src/Core.cpp`)

1. Scan `./renderers` and `./games` for `.so` files. If there are several,
   pick one through a numbered prompt on stdin.
2. Load the renderer (fatal if there is none).
3. Register native components, resources (`WindowInfo`, `Environment`,
   `EngineState`, `ButtonInput`s, `AssetStore`, `SpatialGrid`,
   `PhysicsWorld3D`…), events, and systems (the renderer's systems plus the
   engine's own).
4. Load the game and call `GameInterface::on_init(reg)`. The game registers
   its own components, resources, entities and systems there.
5. `build_dependencies()`, run Startup systems once, then each frame call
   `run_systems(dt * EngineState::time_scale)` until `EngineState::should_stop`,
   then run Shutdown systems.

The `DLLoader`s are declared before everything they loaded in `Core`, so
they are destroyed last. The code of the loaded plugins (systems, vtables)
must stay mapped as long as anything references it.

### Frame order (`SystemCategory`)

| Category | When | Threading |
|---|---|---|
| `Startup` | once, before the loop | sequential |
| `Input` | every frame, first | sequential, on the main thread (raylib) |
| `Game` | every frame | **parallel** on the thread pool, layered |
| `Graphics` | every frame, after Game | sequential, on the main thread (raylib) |
| `Shutdown` | once, after the loop | sequential |

After Graphics, deferred `Command`s are flushed and every event queue is
cleared.

### Writing a system

```cpp
class MySystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, physics::RigidBody3D>,   // drives parallel layering
    ecs::Resources<bullethell::GameFlow>,                    // access only, NOT used for ordering
    ecs::Events<physics::Contact3DEvent>                     // access only, NOT used for ordering
> {
public:
    void execute(float dt, Accessor sys, ecs::Command &cmd) override
    {
        for (auto [e, transform, body] : sys.query<ecs::Transform, physics::RigidBody3D>()) { ... }
        auto flow = sys.resource<bullethell::GameFlow>();   // check is_valid()
        cmd.create_entity(...);                             // deferred to end of frame
    }
};
// in on_init:
auto id = reg.systems().add_system(std::make_unique<MySystem>());
if (auto physics = reg.systems().find_system<PhysicsSystem3D>())
    id.depends_on(*physics);
```

Rules worth remembering:

- **Only components feed the scheduler.** Two systems that share only a
  resource or an event can run in any order, even concurrently. If a system
  consumes what another one produces this frame (events especially), add an
  explicit `depends_on` (`find_system<T>()` gives you native systems).
- `SystemAccessor` `static_assert`s that you only touch what you declared.
- `sys.get<T>(e)` looks the component array up by type (a hash of the type
  name) **on every call**. In a loop over many entities, fetch
  `sys.components<T>()` once and index it (`contains(id)` then `[id]`).
- Each `resource<T>()->` call takes that resource's lock for **one** call.
  Producers that emit several events should build a local vector and publish
  it with `replace()` / `append()`.
- Mid-frame entity creation, deletion and component add/remove go through
  `Command` (deferred). `registry::create_entity(comps...)` is for setup code
  only (`on_init`, Startup).
- Use `dt` for simulation (it is 0 while paused) and
  `EngineState::unscaled_delta_time` for UI and FPS counters.

### Coordinates

Gameplay space is **z-up**: `(x, y)` is the ground plane and
`Transform.z` is altitude. The renderer maps it onto raylib's y-up world as
gameplay `(x, y, z)` → render `(x, z, y)`. As a consequence,
`Cuboid::size` is given in render axes (width, height, depth). An entity's
forward direction is local **−Y**. Cuboid, sphere, mesh and collider origins
sit at the **bottom** of the shape, so colliders use `offset = {0, 0, half_height}`.

### Transforms

`Transform` is local. `TransformSystem` computes `GlobalTransform` through
the `GlobalTransform::_parent` chain (for example, the barrel and the lights
are children of the player). 3D physics only handles **root** entities and
ignores `Transform` scale.

### Physics 3D

Add `physics::Collider3D` (`box`, `sphere`, `plane`, plus `offset`,
`friction`, `restitution`, `channels`, `is_trigger`) and, for anything that
moves, `physics::RigidBody3D`. A collider without a body is static.
`PhysicsSystem3D` keeps one `Body3D` per collider entity alive in
`PhysicsWorld3D` from frame to frame. Each frame it refreshes the bodies in
place from the components, adds new ones and removes those that are gone
(through `remove_body()`, which wakes sleeping bodies). It then steps the
simulation, writes the results back, and publishes `Contact3DEvent` and
`LandedEvent`.

The broad phase uses two uniform grids. Resting bodies (static or asleep)
go in a grid that is kept across substeps and frames, and only rebuilt
when one of them changes: it falls asleep or wakes, appears or disappears,
or is moved or reshaped by game code (detected by comparing against a
snapshot). Moving bodies go in a small grid rebuilt every substep, tested
against each other, then looked up in the resting grid. A settled scene
therefore costs almost nothing. `PhysicsWorld3D::stats.resting_rebuilds`
counts the rebuilds. Queries and impulses go
through the `PhysicsWorld3D` resource (`raycast`, `overlap_sphere`,
`apply_impulse`).

### Rendering and shaders

- 3D pass when a `components3d::Camera` is `active`, otherwise 2D.
  `renderer::Environment` holds the fog, shadow and specular settings.
- Engine shaders: `graphics/shaders/` is the single source. CMake copies it
  to `./renderers/shaders` and embeds it as a fallback header. Debug builds
  read the source files directly and hot-reload them; a broken shader keeps
  the last working one and logs the GLSL error.
- Game shaders: `components3d::Material{shader, params}` with an
  `assets::ShaderAsset`. They can `#include "lighting.glsl"` (`solyShade`,
  `solyFog`, `solyShadow`) and engine uniforms are bound automatically.

### Adding a game

Create a `SHARED` library target (see `bullethell/CMakeLists.txt`) that
links `game_headers` and outputs to `${CMAKE_SOURCE_DIR}/games`. Implement
`GameInterface::on_init`, export
`extern "C" std::unique_ptr<GameInterface> starter()`, and copy your
assets to `./games` at build time. The engine then prompts for a choice
when more than one game is present.

## Performance notes

Measured in Release with an in-game stress test (bullethell 3D):

| Entities | ms/frame |
|---|---|
| ~400 | 4.0 |
| ~500 | 4.9 |
| ~1000 | 10–14 |
| ~1500 | ~20 |

The 3D physics on its own handles 200 bodies at about 0.2 ms and 500 bodies
at about 1 ms, and sleeping bodies cost almost nothing. Animated robots cost
about 7.4 ms per frame at 400 of them, which makes animation instancing the
next lever.

## Roadmap

Highlights (details in `TODO.md`): finishing 3D (instancing, cascaded
shadows, more lights, capsules/CCD), polishing the bullethell showcase
(particles, sound, waves), Windows support, then networking (authoritative
UDP server as an `INetwork` plugin).

## License

GPL-3.0, see `LICENSE`.
