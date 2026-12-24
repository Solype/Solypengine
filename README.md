# Solypengine

Little game engine to see if I can do more than the shitty engine I had to do in 3rd year.

A C++20 engine built around a parallel ECS, with the renderer and the game
both loaded at runtime as plugins (`.so`, `.dll` on Windows). The showcase
game, **bullethell**, is a third-person arena shooter: animated robots drop
from the sky, crates topple, everything runs on the engine's own 3D
rigid-body physics. A second one, **tactical**, is the solo beginning of a
tactical FPS, in a building made from a seed whose walls break.

> This README is also the working reference for the codebase (architecture,
> conventions, pitfalls). Keep it up to date when one of those changes.

---

## Features

- **ECS**: sparse-array components, typed resources (each behind its own
  mutex), per-frame event queues, deferred `Command`s, and a scheduler that
  layers `Game` systems into parallel batches from the components they
  declare.
- **Plugin architecture**: the engine executable knows nothing about raylib
  or the game. It scans `./renderers` and `./games`, `dlopen`s (or
  `LoadLibrary`s) them and calls their `extern "C" starter()`. Extra
  plugins in `./plugins` are all loaded, in dependency order, and can link
  against each other.
- **3D rendering** (raylib backend): glTF/OBJ/IQM models, GPU skinning with
  merged meshes and precomputed poses, any number of lights (ambient,
  directional, point, spot; each view is lit by the 8 that matter most to
  it: directional ones, then the point and spot lights closest to what it
  looks at), Blinn-Phong, shadow mapping with PCF (one shadow map a frame,
  shared by render targets), distance fog, an infinite checkerboard floor,
  custom game shaders (`#include "lighting.glsl"`), and shader hot reload.
  Frustum culling of cuboids, spheres, models and blob shadows; cuboids
  and spheres without a `Material` are drawn instanced, one draw call per
  color, and so are models, one draw call per mesh for all the entities
  showing that model (`lit_instanced.vs`, falling back to one draw each if
  it can't be compiled). Animated models stay instanced: every precomputed
  pose of their clips is uploaded once, at load, into a float texture the
  vertex shader reads each instance's bones from, so no bone matrices are
  sent per entity.
- **Skeletons in the engine**: glTF models read without a renderer, poses
  evaluated at every tick, on a dedicated server too: animation layers,
  fades, bones turned by the game, weapons in hands, hitboxes on limbs. See
  "Skeletons" below.
- **2D rendering**: sprites, sprite animations, text, rects, circles. With a
  3D camera active, every 2D component becomes a screen-space overlay
  (HUD and menus). `components2d::Layer` says what is over what.
- **Menus and HUD as scenes** (`plugins/ui`): boxes, stacks, buttons, texts
  showing the game's values, put together in the editor. See "Screens"
  below.
- **Diegetic UI**: 2D pinned to 3D points, billboards and 3D text,
  render targets (cameras and 2D canvases drawn into textures shown on
  in-world screens), and mouse picking on those screens. See "Diegetic UI"
  below.
- **Terminal rendering** (second renderer plugin, ncurses or the Windows
  console, no raylib): the 3D world, animated glTF models included,
  rendered on the CPU at 2 x 4
  samples per character cell with the same lights, fog and specular, then
  printed as the ASCII character and 24-bit colors closest to each cell,
  plus the 2D overlay. See "The ASCII renderer" below.
- **In-house 3D physics**: boxes, spheres and infinite planes; dynamic,
  kinematic and static bodies; a sequential-impulse solver (friction,
  restitution, stacking, warm starting), sub-steps of at most 1/120 s, a
  sorted 3D grid broadphase, sleeping, raycast and overlap queries, contact
  and landing events. Covered by headless tests. A plugin
  (`plugins/physics`), like the 2D one below.
- **2D physics** (legacy, for 2D games): `Collider2D`, `SpatialGrid`
  broadphase, `Velocity`, gravity.
- **Input / audio / assets**: key and mouse `ButtonInput` resources, input
  events, a locked cursor for mouse-look, sounds and music, and an
  `AssetStore` that games can register into at any time.
- **Networking** (`plugins/network`, first stage): UDP transport on
  standalone Asio, acks, an unreliable and a reliable ordered channel,
  sessions (handshake with version check, heartbeats, timeouts), RTT and
  loss measurement, a bad-network simulator, and replication by full
  snapshots, with inputs sent to an authoritative server. `--server` /
  `--connect`. bullethell plays online in coop: the server simulates the
  whole game and replicates it. See "Networking" below.

- **In-game editor** (`plugins/editor`, F1, raylib renderer only): the
  entities as a tree, an inspector editing their components live, saved to
  the game's scene file, pause and step. See "The editor" below.

## Use of AI

The engine's architecture and its core were designed and written by hand:
the ECS (`sparse_array`, `registry`, `Query`, resources, `Command`,
`SystemManager`, the thread pool), the transform hierarchy, the `IRenderer`
interface and the plugin loader.

An AI assistant (Claude, through Claude Code) was used for three things:

- **Benchmarking**: stress tests, profiling and the measurements in
  [Performance notes](#performance-notes), to find where frame time goes
  before changing anything.
- **Writing the current shared libraries**: most of the code in today's
  `.so` plugins (the raylib 3D renderer, the ASCII renderer, the physics,
  network and stats plugins, and the bullethell game) was written in sessions
  with the assistant, on design decisions made by the project owner.
- **Optimization**: the performance passes on the ECS, the physics and the
  rendering, each one checked against a measurement.


## Building

Requirements: CMake ≥ 3.20, a C++20 compiler (GCC or Clang), and the
system libraries raylib needs on Linux (X11/Wayland, OpenGL). raylib 5.5,
glm 1.0.1 and standalone Asio 1.30.2 (the network plugin's UDP sockets) are
downloaded automatically by `FetchContent`, like nlohmann/json 3.11.3
(scene files). The
ASCII renderer also needs the wide ncurses headers (Fedora:
`ncurses-devel`, Debian/Ubuntu: `libncurses-dev`); without them it is
skipped with a message.

```bash
./build.sh            # Debug  -> build/          (-O1, AddressSanitizer)
./build.sh release    # Release -> build-release/  (-O3, no ASan, no editor): to ship
./build.sh editor     # editor  -> build-editor/   (-O2): opens in the editor, see "The editor"
./build.sh package    # one executable -> dist/bullethell: to hand out (below)
./build.sh test       # headless tests -> build-tests/ (Debug + ASan, no raylib)
./solypengine         # run from the repo root
./solypengine --headless   # no renderer, no window: the simulation alone
./solypengine --headless --server   # dedicated server (see "Networking")
```

- `--headless` skips the renderer entirely (no raylib, no Input/Graphics
  systems from it) and paces the loop at the tick rate. `EngineState::headless`
  tells the game, from `on_init` on. Ctrl+C stops it cleanly (Shutdown
  systems run). This is what a dedicated server will run.

- `--renderer=<name>` and `--game=<name>` pick a plugin without the
  prompt, by file name or bare name (`--renderer=graphics` for
  `libgraphics.so`/`.dll`). Without them, when stdin has no input (no
  console), the first plugin found is used instead of prompting.

- `-DSOLYPENGINE_GRAPHICS=OFF` builds **without the graphics library**:
  raylib is neither downloaded nor compiled, and the raylib renderer plugin
  is skipped. You get the engine, the games, the tests and the ASCII
  renderer. `./build.sh test` uses it. `-DSOLYPENGINE_ASCII=OFF` skips the
  ASCII renderer. `-DSOLYPENGINE_EDITOR=OFF` leaves out the editor (and Dear
  ImGui's download), as Release does.

- `./build.sh package` makes **one executable**, `dist/bullethell`: the
  engine, the raylib renderer, the game, the plugins it uses and the files
  they read (`Robot.glb`, shaders, the scene). It runs from any directory,
  `--headless --server` included, and looks at none of `./games`,
  `./renderers` and `./plugins`. No editor, as in Release.
  - `cmake/Package.cmake` does it: the libraries become object libraries
    linked into the engine, which opens them as if they were files
    (`DLLdr::add_builtin`).
  - A new file the game reads goes in `BULLETHELL_ASSETS`
    (`bullethell/CMakeLists.txt`), a new plugin in `BULLETHELL_PLUGINS`.
  - What a plugin declares with `COMPONENT`/`SYSTEM` is registered with the
    game's there, so after the plugin's `on_init`.
  - It needs the system's OpenGL, and a Linux at least as recent as the one
    that built it: build on the oldest one to support. The C++ library is
    built in if its static version is installed (Fedora:
    `libstdc++-static`).
  - `cmake --build build-package -j4 --target package_tests`, then
    `ctest --test-dir build-package -R package`, check that nothing is
    missing.

- `./build.sh debug tactical` builds one game only, with the engine and the
  renderer: no other game, nor the tests.
- `build.sh` compiles as many files at once as the free RAM allows (2 to 8),
  `build.bat` 4; `JOBS=8 ./build.sh` for another number.
  Never `cmake --build <dir> -j` without one: make then starts every file
  together and fills the RAM.

- Each build has its own directory, so switching between them never needs
  a clean rebuild: what lands in the source tree (below) is only linked
  again. `.built-by/` remembers which build each output comes from.
- **Never judge performance on a Debug build.** With ASan, even at
  `-O1`, the ECS and the systems stay several times slower.
  `-DSOLYPENGINE_FAST_DEBUG=OFF` gives `-O0` back, to step line by line.
- Outputs land in the source tree: `./solypengine` (engine),
  `./renderers/libgraphics.so` (and `shaders/`), `./renderers/libascii.so`,
  `./games/libbullethell.so` (with `Robot.glb` and `shaders/`). All of them
  are git-ignored.
- **Windows**: MinGW-w64 only (for example MSYS2's
  `mingw-w64-x86_64-toolchain` and `cmake`, or WinLibs, which ships both:
  `winget install BrechtSanders.WinLibs.POSIX.UCRT`). `build.bat` takes the
  same modes as `build.sh`, with the same directories, works from any
  directory and says which tool is missing from `PATH`. It gives
  `solypengine.exe`, `libgraphics.dll`, `libascii.dll` and
  `libbullethell.dll` at the same places. `run.bat` starts the engine with
  the raylib renderer (arguments replace that default, e.g.
  `run.bat --headless`), or run `solypengine.exe` from the repo root, with
  MinGW's `bin` on `PATH` (`libstdc++-6.dll`...).
  Differences: no ASan in Debug, the ASCII renderer needs no ncurses (see
  below), and no MSVC (the plugins link against `solypengine.exe`'s import
  library, which needs GNU ld's auto-import for the engine's data).

### Tests

```bash
./build.sh test                     # build + run all headless tests under ASan
ctest --test-dir build-release      # or build/, once built
```

The suites run with no window and no plugin loading:
- `plugins/physics/tests/physics3d_tests.cpp` covers the 3D physics core
  (no ECS);
- `engine/tests/ecs_tests.cpp` covers the ECS registry (components, entity
  id recycling including concurrent reserves, resources, events,
  unloading what an owner registered, single systems and components).
- `plugins/network/tests/network_tests.cpp` covers the network layer: the
  wire format, acks, both channels under 30 % loss with jitter and
  duplicates, the handshake and its refusals, heartbeats, timeouts,
  disconnection, RTT and loss measurement, launch options, and 20,000
  random or damaged datagrams.
  Replication between two registries is covered too: copies, updates,
  deletion, binding to the LocalAvatar, snapshots split into parts and
  arriving out of order, damaged snapshots, deltas (every kind of
  change, lost ticks, a baseline too old or unknown), the compact
  transform encoding, and the playback (blending, lost ticks, jitter,
  stalls). All of it runs on the
  in-memory transport and a fake clock, so the results are the same on
  every run, plus one round trip through real UDP sockets on loopback.
  Built with the ECS core sources.
- `engine/tests/render_tests.cpp` covers the renderers' shared parts: the
  occluders' grid raycast against a plain walk on random scenes, the
  cache that skips boxes that didn't move, the camera frustum, and the order
  the 2D is drawn in.

- `engine/tests/audio_tests.cpp` covers what is heard, without a sound card:
  distance, left and right, loops, entities that go, too many sounds.
- `engine/tests/animation_tests.cpp` covers models and skeletons on the
  robot: clips, fades, layers, turned bones, a weapon in a hand, damaged
  files.
- `bullethell/tests/scene_tests.cpp` covers the real scene files: each
  loads without a problem and writes back byte for byte, the simulation
  stays out of it, editing, two at once, filters, bad files.
- `bullethell/tests/game_tests.cpp` opens the real game and its plugins,
  without a window, and goes from its menu through every level and back.
  It needs them built: `ctest` in `build/`, `build-editor/` or
  `build-release/`, not `./build.sh test`.
- `plugins/scenes/tests` covers going from one scene to another: what is
  kept, what is deleted, errors, saving.
- `plugins/ui/tests` covers the screens: where boxes go, the mouse, the
  keyboard, typing, the values shown.
- `bullethell/tests/dungeon_tests.cpp` covers the dungeon generator on
  2000 seeds: everything can be reached, the walls have no hole, and one
  seed's checksum is fixed, so that a compiler giving another dungeon is
  noticed.

- `tactical/tests/building_tests.cpp` covers the building of the tactical
  game: every room can be reached, shots, charges, what falls, ways through.
  `tactical_tests.cpp` plays the real game without a window, in parts
  (`ctest -R tactical`), in the same builds as `game_tests`.

### Profiling systems (Debug only)

Debug builds print a table every 5 s on stdout: the average and max time
of each frame phase (Input, Game wall time, Graphics, command flush) and of
every system, sorted by cost. For the Game phase, the sum of its systems'
times is also shown next to its wall time. A ratio below 1 means
dispatching systems to the thread pool costs more than running them in
parallel saves. `SOLYPENGINE_PROFILE=0` turns it off and
`SOLYPENGINE_PROFILE=<seconds>` changes the interval. Release builds
compile it out (`NDEBUG`).

Debug timings are inflated by ASan and `-O1`, and not evenly across
systems: read them as relative weights and spikes, then confirm in Release.

## Playing tactical

`./solypengine --game=tactical` (without `--game`, the engine asks which
one) opens on a menu: play alone, host, join by address, and the settings
(robots or not, hitboxes shown or not), also on the pause screen. The robots
come or go with the building started over, on leaving the menu.
`--no-enemies` starts without them; `--seed=<n>` goes straight into a given
building. Bring every robot down: one
bullet in the head, three in the body; in the legs, it stays down on
them. They shoot back, and 100 points of health have to last the whole building.

| Input | Action |
|---|---|
| Mouse, left / right click | Look, shoot / aim through the sight: one speed, whatever else is held, and half the mouse's (`kAimedSpeed`, `Controls.hpp`), less when it zooms |
| ZQSD (WASD) | Move: heard from close |
| Shift, held | Sprint, forward only, the gun down; shooting stops it: heard from far |
| A (Q) | Slow and silent walk, on or off |
| E | Climb through a window or over low furniture, or jump |
| Fn, Ctrl or C | Crouch: slower, silent, hidden behind a counter. Few keyboards send Fn: ThinkPads do, on Linux, but keep some keys pressed with it to themselves (Fn Space, Fn S) |
| Left Alt / Space | Lean to the left, to the right, from the hips: only the head shows, a bit lower. Held: let go, one stands back up |
| R | Reload |
| 1 / 2 | Take the primary, the secondary weapon |
| V | Strike: a hole in a brick wall or a light floor, a barricade in two blows, or half a robot's health; from behind one that knows nothing, take it down without a noise |
| F | Stick a charge on a wall that isn't concrete, a barricade, a wood or carpet floor, a trapdoor (from under too). 1.5 s later, a window if it is high, a way through for somebody crouched if it is low |
| B / N | The same building again / another one |
| Escape | Pause: the settings, the main menu, quit |

The HUD (`tactical/src/Hud.cpp`, `HudSystem`) is laid out as in the
well-known tactical shooters: the clock at the top, the team on its left and
the robots still up on its right, what they know of you under it; health on
the bottom left, the rifle and the charges on the bottom right, who brought
down whom on the top right. The crosshair opens as you move or shoot, an X on
it tells a hit (red: down), red dots around it where you were hurt from. The
keys are on the pause screen.

A seed gives a building of two or three storeys within 36 x 28 m
(`tactical/src/Plan.cpp`), in L, T or U: the same footprint, corridors and
windows on each floor, the inner walls and the rooms its own. On each, a main
corridor, narrower ones that cross it up to the outside walls, and big rooms
between them, each for something (`RoomKind`: offices, kitchen, meeting room,
servers, long archives and locker rooms...) with its furniture, made of the same blocks as the walls. A
piece that would leave less than 1.25 m to go through isn't put there, and those in
the middle of a room keep to themselves (`Builder::put`). Wood, fabric and ceramic
break; metal (dark) doesn't. `building_tests --plan <seed>` prints one, floor by floor.

Two stairwells link the floors. No physics there: `Building::stairs_under`
gives the height under the feet, that players and robots are held to. A place
to walk on is (x, y, storey), and `Building::path` goes from one floor to
another. A lamp is lit only for who is on its floor (`Lamp`), as light goes
through them.

Wood and carpet floors (`light_floor`) break, tiles and concrete ones don't.
Boards take four bullets, a blow or a charge, from over or under, but steel
beams hold them: one sees and shoots between two, and doesn't fall
(`Building::footing`). Most of those rooms have a trapdoor: a charge opens all
of it, and who is on it falls to the floor below, unhurt; robots go around the
hole (`Building::lay_floors`).

Few openings: one cell of the outside walls in four or five has a window. Of the
doors, those it takes to walk everywhere from the way in stay open, whatever
the seed; the others are walled up, or two in three barricaded
(`Builder::close_doors`), as are all the ways in but one, and one window in two. A barricade
(`Material::Barricade`) is 8 cm of boards in the middle of a wall of 25
(`solid_of`), to be known as a way through: four bullets a block, two blows, or
a charge for all of it; one good blow for a window. Robots go around, until it is open.

Most walls are reinforced: only a charge opens them. One in five is brick. Some
are hard up to the height of a window's sill, or in some cells. Each has
one of four finishes, painted or not (`color_of`), and tiles or wood at the
bottom in some rooms: what tells whether it breaks is its surface, brick,
concrete or metal plates, never its color.

1 unit is 1 cm. A bullet leaves a hole on both sides of a light wall
(`Material::Soft`, brick) and goes on weaker, through two of them at most; a
block breaks at the fourth (`kWallStrength`; `Gun::punch` says what a bullet does, to one block or
several). Reinforced walls (`Material::Reinforced`, metal plates)
stop bullets and blows: only a charge opens them. Nothing breaks the hard
ones (concrete). `Building` (`tactical/includes/Building.hpp`) holds the blocks, knows
nothing of entities, and answers bullets itself (`trace`): no physics body
per block. `BuildingSystem` shows it as a few boxes per square of 8 x 8
blocks, put together again when one changes. What no longer holds to the
ground or to a hard block falls (`take_loose`); a picture, with the first
block gone behind it. `build_level` (`Level.hpp`) starts another
building over: everything in it has a `LevelPiece`.

`EnemySystem` is the robots' side: each sees in front of it as far as the
walls and crates let it, hears shots, charges, steps and sprinting (not the
slow walk: `Level::noises`), turns there and, after half a second or so, shoots. Its
bullets break brick and barricades too. One that nothing alerted looks around, and
takes a while to notice somebody: longer from far away, twice as long if
they are crouched. Calm, each holds an angle on a door of its room
(`Building::post_in`): in sight of it but not facing it, from afar, behind
something or back to a wall, 3 m or more from any other robot (`angle_on`). One in
four at most is on its way to another room, where nobody is. After a noise, or
once they lose somebody, one runs there and looks around (`Target::leads`), two
more go and cover the place from elsewhere, and the others watch the door of
their room one would come by. They go by the
doors and by what was blown up high enough to stand in (`Building::path`),
not through hatches. Hit in the legs, one doesn't walk any more. They look
like three of `tactical/models/`, the other players like `player.glb`: both
hands on the rifle, which points where they look.

What is seen over the blocks is thinner than they are: `Building::details`
(`Detail`, made by `tactical/src/Decor.cpp`) gives the boxes of the furniture,
frames, skirting boards and pictures, each part of them held by a block and
gone with it, as one `CuboidChunk` per square. Blocks alone stop people and
bullets, so a piece of furniture must show something in each of its own
(`building_tests` checks it). The rest is in `tactical/src/Grounds.cpp`: the
floors, ceilings and lamps of the rooms, the edge of the roof, and outside a street, trees and cars,
the same for every seed. Bullets stop on those, which don't break.

The menus are boxes of the `ui` plugin (`add_menus`, `Hud.cpp`), and
`MenuSystem` does what their buttons say.

**Personnaliser**, in the main menu, picks what the player goes in with
(`tactical/includes/Arsenal.hpp`) and its colors (`Style.hpp`): one line per
choice there, to add others or to balance them.

| Choice | |
|---|---|
| Primary | Assault rifle; submachine gun, lighter and faster but weaker; shotgun, 8 pellets that open brick walls; precision rifle, with a scope: one bullet goes through brick |
| Secondary | Pistol, or compact submachine gun |
| Sight, on each | Red dot, holographic, ×2 with a chevron, or ×3 scope: a gun comes with one, any goes on any |
| Equipment | 4 charges; a heavy vest, a third less hurt but slower, with 1 charge; or light, faster, with 2 |

The screen shows what the two guns are worth side by side (`show_stats`,
`MenuSystem.cpp`), from the same table the game plays with. Whatever the gun, a
bullet in the head kills, through a vest or a wall too (`damage_to`); robots'
bullets hurt the same everywhere.

The others see what each does (`SoldierState`, `AppearanceSystem.cpp`): which way
it goes, in eight, its feet as fast as the ground; the gun at the hip or at its
eye, reloaded, changed, kicking at each shot; jumping. Its hitbox follows its
arms when it aims (`SoldierShape.hpp`). Everybody must play the same version: a
client of another one goes back to the menu, which says so (`kVersion`, `Net.cpp`).

A client sends its `Style`, `Loadout` included; the server checks it, equips the
player and puts it in the `SoldierState` everybody receives. Kept in
`games/tactical/player.cfg`, or in the file `--profile=<path>` names (two games
started from the same directory share the first). The colors are
`components3d::MaterialColors`: next to a `MeshRenderer`, it replaces those of
its glTF materials, for that entity only (raylib renderer only).

Several can play the same building (`tactical/includes/Net.hpp`), 4 clients
at most unless `--max-clients` says more. From the menu, the host's pause
screen gives the address to type on the others (UDP port 27015, to open in
its firewall if they get no answer). Or from the command line:

```bash
./solypengine --game=tactical --server                  # plays, and hosts
./solypengine --headless --game=tactical --server       # hosts only
./solypengine --game=tactical --connect=192.168.1.10    # joins
```

The server alone plays the robots, bullets, charges and walls, and gives the
seed. Each client moves its own player at once and is corrected from what the
server says of it (`net::InputBuffer`, `NetReceiveSystem`). The server
believes where a client says it is when that can be, so a slow host pulls
nobody back; the blocks broken
are sent one by one, all of them to who joins later. One who falls waits for
the next building; `B` and `N` are the host's, or anybody's once it is over.
Bullets, blows and charges hurt the other players as they do the robots, but
a charge spares whoever placed it.

Lag compensation: a client sees the others late, and says which of the
server's ticks it had on its screen (`Replication::presented_tick`,
`Moved::seen`). The server judges its bullets and blows on where the other
players were then (`Soldier::past`, `as_seen`), a quarter of a second back at
most. Not the robots nor the walls, taken as they are when the shot comes.

## Playing bullethell

| Input | Action |
|---|---|
| Mouse | Turn (yaw) / camera pitch |
| ZQSD on AZERTY (WASD on QWERTY, physical keys) | Move relative to the camera |
| Space | Jump (only when grounded) |
| Left mouse button (hold) | Fire |
| Right mouse button (hold) | Use the in-world terminal (free cursor, left-click an entry) |
| Escape | Pause / resume |
| Mouse (hover, left click), or Z/S / arrows + Enter | Navigate menus |
| F1 | Open / close the editor (F2: back into the game, and out) |
| F3 | Debug overlay (FPS, ms/frame, entities, physics stats, network when online) |

The main menu also hosts and joins network games: **Héberger une
partie** makes this window a server (UDP 27015) and starts playing,
**Rejoindre une partie** asks for the server's address (`host` or
`host:port`, typed on the keyboard) and connects. Paused online, **Quitter
la partie** goes back to solo. A client that loses its server, or never
reaches it (5 s), comes back to the main menu with the reason. Each of
these restarts `net::Network` (`Network::restart`) and reloads the game,
which builds the world for its new role.

---

## Repository layout

```
engine/       Executable: Core loop, ECS, native systems, plugin interfaces
  includes/
    ecs/          registry, SparseArray, BaseSystem, SystemAccessor, Command, Event, Resource, scheduler
    components/   Transform, GlobalTransform, Audio...
    systems/      Transform, PlayerInput, Sprite/SkeletalAnimation, Pose
    audio/        SoundQueue, Mixer (what is heard, from where)
    animation/    Model (glTF files), Pose (skeletons)
    graphics/     IRenderer, AssetStore, components3d, Color, WindowInfo, Environment
    input/        KeyCode, MouseButton, ButtonInput, InputEvents
    scene/        Scene (levels as JSON)
    game/         GameInterface, PluginInterface (contracts for games and ./plugins libraries)
  tests/        headless ECS tests
graphics/     Renderer plugin (raylib): render, input, audio, asset loading systems
ascii/        Renderer plugin (ncurses, Win32 console): the same systems, drawn as ASCII in the terminal
  shaders/      lit.vs/.fs, depth.fs, lighting.glsl, surface.glsl, sky/occlusion/post.fs (single source; copied + embedded at build)
bullethell/   Game plugin: systems, components, Robot.glb, shaders/dissolve.fs, scenes/*.json, tests/
tactical/     Game plugin: Building (the blocks), Decor (what they look like), Grounds, Level, systems, sounds/ (made by make_sounds.py), tests/
plugins/      Plugins loaded before the game, one per subdirectory; their .so/.dll land here too
  physics/      2D and 3D physics: Collider2D/3D, RigidBody(3D), Velocity, PhysicsWorld3D, SpatialGrid,
                Movement/Collision/Gravity/PhysicsSystem3D, events (Collision, Contact3D, Landed), tests/
  scenes/       Opening, adding and leaving scenes, scenes::Persistent, tests/
  ui/           Screens: ui::Box, Stack, Button, Label, Bar, Field, ui::Values, ui::Clicks, tests/
  network/      UDP transport, acks, channels, sessions, net::Network resource, replication, tests/
  editor/       The in-game editor (Dear ImGui)
  stats/, stats_report/  examples (one plugin depending on another)
unused/       (git-ignored) old 2D demo game, sprite packs, unreferenced assets
TODO.md       (git-ignored) personal roadmap, in French
```

## Architecture

### Startup (`engine/src/Core.cpp`)

1. Scan `./renderers` and `./games` for `.so` files (`.dll` on Windows). If
   there are several, pick one through a numbered prompt on stdin.
2. Load the renderer (fatal if there is none), unless `--headless`.
3. Register native components, resources (`WindowInfo`, `Environment`,
   `EngineState`, `ButtonInput`s, `AssetStore`…), events, and systems (the
   renderer's systems plus the engine's own). Physics isn't among them: it
   is a plugin.
4. Load every plugin in `./plugins` and call their `on_init(reg)`, each
   after its dependencies (see "Plugins" below).
5. Load the game and call `GameInterface::on_init(reg)`. The game registers
   its own components, resources, entities and systems there.
6. `build_dependencies()`, run Startup systems once, then run frames (Input,
   N fixed ticks of PreTick and Game, Update, Graphics — see below) until
   `EngineState::should_stop`, then run Shutdown systems.

The `DLLoader`s are declared before everything they loaded in `Core`, so
they are destroyed last. The code of the loaded plugins (systems, vtables)
must stay mapped as long as anything references it.

### Frame order (`SystemCategory`)

The simulation runs at a **fixed step** (`EngineState::fixed_delta_time`,
1/60 s by default; 0 restores the old one-tick-per-frame variable step).
Frames are capped at `EngineState::max_fps` (120 by default, 0 for no
limit), whatever the renderer; the tick rate doesn't depend on it.
Each frame, Core works out how many ticks real time calls for (zero on a
fast frame, several on a slow one, at most 5) and runs:

| Category | When | Threading |
|---|---|---|
| `Startup` | once, before the loop | sequential |
| `Input` | every frame, first | sequential, on the main thread (raylib) |
| `PreTick` | every **tick**, right before Game, same dt | sequential, on the main thread |
| `Game` | every **tick**, dt = `fixed_delta_time * time_scale` | **parallel** on the thread pool, layered |
| `Update` | every frame, after the ticks | sequential, on the main thread |
| `Graphics` | every frame, after Update | sequential, on the main thread (raylib) |
| `Shutdown` | once, after the loop | sequential |

Ticks keep running while paused (`time_scale` 0, so dt 0): menus are Game
systems and still need their keys. `EngineState::tick` counts ticks,
`EngineState::tick_alpha` is how far real time is into the next one.

Rendering is interpolated with it: Core keeps every `GlobalTransform`'s
matrix as a tick starts (`previous`), and while Graphics runs, `matrix`
holds a placement `tick_alpha` of the way from that one to the last
tick's (position and scale lerped, rotation slerped), put back right
after. Motion is smooth at any frame rate, drawn one tick behind the
simulation; Game and Update systems only ever see the ticks' own
placements. Only what TransformSystem places, and what moved, is blended.
Use `Transform::teleport` for a respawn: it is drawn there at once, with its
children, instead of crossing what is in between, on network clients too.

A player's view can't wait for the tick: `ecs::DrawnRotation`, set every
frame by an `Update` system, is the rotation its entity is drawn with, and
its children (camera, weapon) turn with it. bullethell's
`CameraFollowSystem` sets it from the mouse: at 120 fps the aim follows
every frame, the position stays blended between ticks. On a network client
the two blends don't add up to a wrong place: the playback gives each tick
its position (`net-interp`, about a tick and a quarter late), rendering
blends between those ticks, one more tick late.

Each phase flushes its deferred `Command`s when it ends, so what a tick
creates is there for the next tick. Events are cleared by scope
(`register_event<T>(EventScope)`): `Tick` events (the default — contacts,
landings, gameplay) after every tick, `Frame` events (raw input:
`KeyEvent`, `CursorMovedEvent`, `MouseButtonEvent`, and `TextEvent`, the
characters typed as the keyboard layout gives them, for text fields)
after Graphics.

Input for the simulation:

- `ButtonInput<T>::just_pressed/just_released` mean "since the last
  tick": Core clears them after the first tick of a frame, so a Game system
  sees every edge exactly once. Per-frame systems wanting this frame's
  edges read the input events instead.
- Player control goes through the `input::PlayerInput` component: button
  bits and a few analog axes (absolute values, not deltas), whose meaning
  the game picks, plus the tick number. Nothing in it assumes a genre.
  Simulation systems read only it, never the keyboard. Core copies
  `buttons` into `previous_buttons` after every tick, which is what
  `PlayerInput::just_pressed` compares against.
- Add `input::InputBindings` next to it to drive it from this machine's
  keyboard and mouse: key/button → bits, mouse motion (added) or cursor
  position (set) → axis with a scale, a clamp range per axis, and
  `enabled` (off on menus). bullethell binds motion to a yaw and a pitch
  axis; a top-down game would bind the cursor position instead. The engine's
  `PlayerInputSystem` (Input category, after the renderer's) does the rest
  once per frame. Without bindings, something else fills `PlayerInput` —
  the network on a server, or a bot.
- `WindowInfo::width` and `height` follow the window, which the player can
  resize (`resizable`, on by default).
- When `WindowInfo::cursor_mode` changes, the renderer drops mouse motion
  for two frames: locking the cursor recenters it, which would otherwise
  read as a big mouse movement.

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
- An `ecs::entity` is an index plus a **generation**, bumped when the
  entity is deleted: a handle kept past its entity's deletion
  (`GlobalTransform::_parent`, a target) stays invalid
  (`is_entity_valid`) even once the index is reused, and deleting it is a
  no-op. It still converts to its index for the component arrays. Turn a
  bare index (from `used_indices()`, a physics body id, a scene) into a
  handle with `entity_from_index` (registry, `SystemContext` or a system's
  accessor), never `ecs::entity(index, 0)`.
- Use `dt` for simulation (it is 0 while paused) and
  `EngineState::unscaled_delta_time` (per frame) for UI and FPS counters,
  ideally from an `Update` system: a Game system runs once per tick, not
  once per frame.

### Code on one entity (`ecs::TickBehavior`)

The equivalent of Unreal's "Event Tick", for what doesn't deserve a system:

```cpp
reg.emplace_component<ecs::TickBehavior>(coin,
    [angle = 0.0f](ecs::registry& reg, ecs::entity self, float dt, ecs::Command& command) mutable {
        angle += dt;
        reg.get_components<ecs::Transform>()[self]->set_local_rotation(glm::angleAxis(angle, glm::vec3(0, 0, 1)));
    });
```

It's called every tick, before the Game systems (so before the physics),
and not while paused. Nothing else runs meanwhile: it may read and write any
component or resource. Creating, deleting, adding and removing still go
through `command`. It isn't saved in scenes nor replicated. Many entities
doing the same: write a system, it runs in parallel.

### Coordinates

Gameplay space is **z-up**: `(x, y)` is the ground plane and
`Transform.z` is altitude. The renderer maps it onto raylib's y-up world as
gameplay `(x, y, z)` → render `(x, z, y)`. As a consequence,
`Cuboid::size` is given in render axes (width, height, depth). An entity's
forward direction is local **−Y**. Cuboid, sphere, mesh and collider origins
sit at the **bottom** of the shape, so colliders use `offset = {0, 0, half_height}`.

### Transforms

`Transform` is local. `TransformSystem` computes `GlobalTransform` through
the `GlobalTransform::_parent` chain (for example, the barrel, the lights
and the camera are children of the player). 3D physics ignores
`Transform` scale. A collider under a parent is simulated where it is in
the world: without a `RigidBody3D` it follows its parent (under a dynamic
one, as a solid part that doesn't weigh on it), with a dynamic one it goes
its own way (see `PhysicsSystem3D.hpp`).

To make something follow an entity, parent it rather than copying its
`Transform` in a system: `TransformSystem` runs right after the physics, so
a copy made later in the tick is only drawn one tick late — a visible jolt
whenever the followed entity starts or stops.

### Skeletons

`SkeletalAnimation` alone is played by the renderer, from poses computed at
load: the cheapest, right for crowds. Add `components3d::Pose`
(`animation/Pose.hpp`) and the engine evaluates the skeleton itself, at
every tick, renderer or not (`PoseSystem`, then drawn blended between
ticks like everything else):

```cpp
reg.emplace_component<components3d::Pose>(soldier);
reg.emplace_component<components3d::SkeletalAnimation>(soldier) = { .clip = run, .fade = 0.2f };
// The arms reload while the legs run.
reg.emplace_component<components3d::AnimationLayers>(soldier).layers = { { .clip = reload, .from_bone = "Torso" } };
// Aiming up: the back bends, in the entity's axes.
reg.emplace_component<components3d::BoneRotations>(soldier).turns = { { "Torso", pitch } };
// The weapon is the soldier's child, in its hand.
reg.emplace_component<ecs::GlobalTransform>(weapon)._parent = soldier;
reg.emplace_component<components3d::AttachToBone>(weapon).bone = "Palm1.R";
```

- A clip changes over `SkeletalAnimation::fade` seconds (0: at once).
- A child with a `Collider3D` and an `AttachToBone` is a hitbox that follows
  its limb. A concave one: `Collider3D::hollow(physics::make_mesh(points,
  triangles))`, for rays only, nothing collides with it. `anim::bone_placement` gives a bone's place in the world.
- Bones have the names of the file's nodes, empties included. A name that
  doesn't exist is said once on stderr, and changes nothing.
- The files are read by the engine (`animation/Model.hpp`, no library but
  the JSON one): `.glb` and `.gltf`, the first skin; no Draco nor meshopt
  compression, no sparse data, no morph targets; cubic keys are played as
  straight lines. They are read at the first tick that needs them.
- With raylib, an entity with a `Pose` is drawn on its own rather than
  instanced.

### Sound

```cpp
// From an entity, following it. Looping: an engine, a lamp humming.
reg.emplace_component<audio::AudioSource>(drone) = { .sound = hum, .play_requested = true, .looping = true,
    .playback = { .spatial = true, .min_distance = 30.0f, .max_distance = 400.0f } };
// Once, from a place, as many as needed in a tick, from any system.
sys.resource<audio::SoundQueue>()->play(shot, position, { .volume = 0.8f });
// The ears.
reg.emplace_component<audio::AudioListener>(player);
```

- Spatial sounds get quieter with distance and come from the left or the
  right. Without an `AudioListener`, the camera on screen listens.
- `Playback::occlusion` (0 to 1) muffles a sound behind a wall: the game
  sets it, from a raycast for example.
- Stereo only: ahead and behind sound the same. Use mono files.
- At most 48 sounds at once, the faintest gives way; a loop out of reach
  costs nothing.
- `audio::Mixer` decides all that in the engine; a renderer only implements
  `audio::Speaker`. The ASCII renderer and servers stay silent.

### Physics 3D

Physics is the `physics` plugin (`plugins/physics`): a game using it links
against it and lists it in `GameInterface::plugins` (see "Plugins" below).
Its `on_init` registers its components, resources and events, and orders
its systems around the engine's `TransformSystem`.

Add `physics::Collider3D` (`box`, `sphere`, `capsule`, `plane`, plus `offset`,
`friction`, `restitution`, `channels`, `is_trigger`) and, for anything that
moves, `physics::RigidBody3D`. A collider without a body is static.
`PhysicsSystem3D` keeps one `Body3D` per collider entity alive in
`PhysicsWorld3D` from frame to frame. Each frame it refreshes the bodies in
place from the components, adds new ones and removes those that are gone
(through `remove_body()`, which wakes sleeping bodies). It then steps the
simulation, writes the results back, and publishes `Contact3DEvent` and
`LandedEvent`.

A capsule stands along the entity's local z; `half_height` is half of its
whole height, round ends included. For a character, give its `RigidBody3D`
`lock_rotation`, or it falls over.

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
  `renderer::Environment` holds the fog, shadow and specular settings. Off
  unless a game asks (`tactical` does): `filmic` (light added up as light,
  film-like tones), `sky` (gradient, sun, clouds), `ambient_occlusion`,
  `antialias` and `vignette`, the last three on the screen's picture only
  (`ScreenEffects`). A `Cuboid` or a `Plane` can have a `Surface` (brick,
  concrete, wood, fabric, metal, tiles, planks), computed, no texture.
- Engine shaders: `graphics/shaders/` is the single source. CMake copies it
  to `./renderers/shaders` and embeds it as a fallback header. Debug builds
  read the source files directly and hot-reload them; a broken shader keeps
  the last working one and logs the GLSL error.
- Game shaders: `components3d::Material{shader, params}` with an
  `assets::ShaderAsset`. They can `#include "lighting.glsl"` (`solyShade`,
  `solyFog`, `solyShadow`) and engine uniforms are bound automatically.
- Static scenery made of many boxes goes in a `components3d::CuboidChunk`
  (one entity, boxes added with `add()`) rather than one `Cuboid` entity
  per box: the renderers test the chunk's bounds against the view (or the
  shadow area) once, then draw its boxes in the same instanced batches as
  Cuboids. Its boxes count as occluders, cached until the chunk moves or
  gets a box (`revision()`). Boxes don't turn and take no `Material`;
  collisions stay separate (`physics::Collider3D` entities). bullethell
  draws its dungeon walls this way, by squares of 8 cells
  (`dungeon_wall_chunks`).

### Screens (`plugins/ui`)

Menus and HUD, made of components: edited in the editor, saved as scenes,
added over a level with `scenes->add("ui_pause")`.

| Component | |
|---|---|
| `ui::Box` | A place: anchored in its parent's box or the window, sized in pixels, in % or as its content |
| `ui::Stack` | Lines its children up, in a column or a row |
| `ui::Button` | Clicked or chosen with the keyboard, sends its `action` |
| `ui::Label` | Its `Text`, with values in it: `"Kills : {kills}"`, `{time:1}` for one decimal |
| `ui::Bar` | As wide as a value says, from 0 to 1 |
| `ui::Field` | A line typed by the player, into a value |

What the game does, whatever the screens look like:

```cpp
values->set("kills", stats->kills);        // ui::Values
for (auto const& click : clicks->take())   // ui::Clicks
    if (click.action == "play")
        scenes->open("arena");
```

- What is drawn is the usual `Rect`, `Text` or `Circle` on the same entity:
  one thing per box. A button with a title is two entities, the text in the
  rectangle. Their `Transform`, `Visibility`, `Layer` and size are the
  plugin's to write, every frame, so a resized window is followed.
- Only the screen in front (the outermost box's `layer`) gets the mouse and
  the keyboard: arrows, W / S by position (Z / S on AZERTY), Enter.
- The size of a text comes from `renderer::TextMetrics`, which each renderer
  fills in.

### Diegetic UI

UI that lives in the game world rather than on a flat HUD, at four levels:

1. **Plain geometry**: any `Cuboid`, `Sphere3D` or model *is* UI if the game
   says so (a door's color, a pickup's glow).
2. **2D pinned to the world**, `components2d::WorldAnchor`: the entity's 2D
   components (Sprite, Rect, Circle, Text) are drawn on the HUD where its
   world position appears through the 3D camera (`world_offset`,
   `screen_offset`, optional distance scaling and cut-off). Health bars,
   name tags, objective markers. They stay the same pixel size, and are
   hidden while something solid stands in front of their point
   (`occluded`, on by default).
3. **In the 3D pass**, `components3d::Billboard` (a textured or plain
   rectangle) and `components3d::Text3D`: depth-tested, fogged, unlit,
   sorted back to front. Billboards cast shadows where their texture is
   mostly opaque (`cast_shadows`). `Facing::Camera` (square to the screen),
   `Upright` (turns around the vertical only) or `Fixed` (the entity's own
   orientation: a sign, a screen on a wall).
4. **Render targets**, `assets::RenderTargetAsset(name, width, height)`:
   a texture the renderer draws into each frame. A `components3d::Camera`
   with `target` set renders the world into it (`distance = 0` makes it
   first-person: a security camera, a mirror); 2D components with a
   `components2d::CanvasTarget` are drawn into it in its own pixels (a
   menu, a scoreboard), over the camera's picture if there is one. Its id
   works anywhere a texture id does: a `Sprite`, a `Billboard`, or
   `components3d::Material::texture` on any surface (no custom shader
   needed). On a `Cuboid`, every face shows it upright and unmirrored.

**Interaction**: `renderer::CameraView` (a resource, the screen camera of
the last frame) gives `world_to_screen` and `screen_to_direction`;
`graphics/Picking.hpp` turns the mouse into a canvas pixel on a billboard
(`pick_billboard`, `raycast_panel`, hit `uv` in [0, 1]). Both renderers
build billboards with the same `billboard_panel`, so what is clicked is
exactly what is drawn. Given the `renderer::SceneOccluders` resource
(the boxes, spheres and floors drawn last frame, with a `raycast`),
`pick_billboard` won't pick through a wall. Tag what shouldn't hide
anything (bullets, effects) with `components3d::NotOccluding`. Its rays
walk a grid on the ground plane (32-unit cells, nearest first, stopping at
the first hit), so their cost follows their length, not the scene's size.
The render system hands it over by swap, not copy, and only recomputes the
boxes whose entity moved.

The ASCII renderer has no render targets (target cameras and canvases are
skipped, textured billboards show their tint); WorldAnchor, Billboard and
Text3D work there too.

In bullethell (`DiegeticSystem`, `TerminalSystem`): a panning security
camera whose feed, with a REC/kill-count overlay, plays on a monitor and
on the top crate of the pyramid; floating signs; a marker over each
robot; and a terminal left of the start. Hold the right mouse button to
use it (the cursor is freed and the player stops), then left-click an
entry: day/night, the camera's pan, a heal on a cooldown, or robots
dropping in on their own (a switch, `ArenaControls::auto_spawn`, off at
start: no robot comes until it's on).

### The ASCII renderer (`ascii/`)

Pick `libascii.so` (`libascii.dll`) at the renderer prompt. Best in a 24-bit color terminal
(`COLORTERM=truecolor`, set by GNOME Terminal, Konsole, kitty, Alacritty,
WezTerm...): the colors are printed exactly, through escape sequences
written directly. Otherwise ncurses prints them in the 256-color palette
(`TERM=xterm-256color`), or in the default colors below that. Bigger
terminal = more cells = finer picture, and slower.

On Windows (`libascii.dll`), no ncurses: the console itself, in Windows
Terminal, cmd or PowerShell (Windows 10 1809 or later), always in 24-bit
colors. Not in mintty (MSYS2, Git Bash): it gives pipes, not a console.
The keyboard and mouse are better there, see below.

- **Image**: each cell is 2 x 4 samples (cells are about twice as tall as
  wide, so samples are square). Planes, Cuboids and Sphere3Ds are ray
  cast, MeshRenderer models rasterized (CPU skinning, their `Pose` or the clip
  and time of their `SkeletalAnimation`, material base colors), then every sample is
  lit like the raylib renderer (minus shadows).
- **Characters**: for each cell, the character, text color and background
  color that reproduce its 8 samples best (least squares over each
  character's shape: `ascii/includes/ascii/Glyphs.hpp`, measured on
  Liberation Mono). A flat area is a plain colored space; a character is
  only used where it draws an edge or a detail, from strokes and dots
  (`` .,:;'`"-_~=^+*/\|()<>[] ``), never letters or digits.
- **Not drawn**: Sprites (no textures), custom Material shaders (dying
  robots don't dissolve), shadows; no sound. 2D: no rotation or parallax,
  one row per line of text whatever its size (big text is bold).
- **Frame rate**: capped at 30 fps by sleeping in `AsciiRenderSystem`, so
  the profiler counts that wait in its time. The per-sample loops (rays,
  floor, lighting, fitting) run on up to 8 threads (the engine's workers
  are idle during Graphics): 30 fps at 200 x 60, 26 at 300 x 90 in
  Release. Objects are
  drawn on the main thread. The plugin is built `-O2` even in Debug.
- **Terminal throughput**: a pty buffers only a few KB, so writing a frame
  waits until the terminal has parsed it, and a heavy frame is input lag.
  Only changed cells are sent, colors rounded to 6 bits a channel, and a
  space carries no text color (about 50 KB a frame at 200 x 60 while
  turning).
- **Keyboard**: a terminal sends presses and auto-repeats, never releases
  (the kitty keyboard protocol would, but VTE-based terminals don't have
  it). A key is held until its repeats stop (about 0.5 s after a single
  tap), and only the last key pressed repeats, so two held keys at once
  don't work. Keys are mapped back to physical positions on AZERTY:
  `SOLYPENGINE_KEYBOARD=azerty|qwerty`, else the system layout
  (`XKB_DEFAULT_LAYOUT`, or `XKBLAYOUT` in `/etc/vconsole.conf`, set by
  `localectl`), else `LANG`. On Windows, the console reports releases and
  scan codes: keys are held until released, several at once, at their
  physical position on any layout (plus Shift, Ctrl, Alt and the keypad).
- **Mouse**: clicks and motion in cells, scaled to `WindowInfo` pixels. The
  cursor can't be locked, and isn't reported once it leaves the terminal.
  While `cursor_mode` is Locked, the outer 8 % of the window on each side
  keeps turning or tilting the view (faster closer to the edge, and on
  after the pointer left through that side), and the arrow keys do too. A
  pointer coming back in elsewhere doesn't snap the view.
- **Output**: stdout goes to `./renderers/ascii.log` while the terminal is
  in use (the Debug profiler table ends up there). Ctrl+C quits cleanly; if
  the engine crashes instead, `reset` restores the terminal (on Windows,
  close the tab).

### Adding a game

Create a `SHARED` library target (see `bullethell/CMakeLists.txt`) that
links `game_headers` and outputs to `${CMAKE_SOURCE_DIR}/games`. Implement
`GameInterface::on_init`, export
`extern "C" std::unique_ptr<GameInterface> starter()`, and copy your
assets to `./games` at build time. The engine then prompts for a choice
when more than one game is present. To use a plugin's components (physics
especially), link against it: see "Games" under "Plugins" below.

### Plugins (`plugins/`)

Shared libraries loaded before the game, all of them, whatever the game:
features several games could share, or that build on each other. Each
subdirectory of `plugins/` with a `CMakeLists.txt` is one, laid out like a
game (`src/`, `includes/`):

```cmake
solypengine_add_plugin(stats_report DEPENDS stats)
```

builds `src/*.cpp` into `plugins/libstats_report.so` (`.dll`), with
`includes/` as its public headers. `DEPENDS` links it against other
plugins, so it can use their types and functions (`stats::describe` in
the example). The plugin implements `PluginInterface` and exports
`extern "C" std::unique_ptr<PluginInterface> starter()`, like a game.

- **Names**: a plugin is its file's bare name, `libstats.so` → `stats`,
  i.e. its CMake target.
- **Order**: `PluginInterface::dependencies` lists the plugins whose
  `on_init` must run first (to register a resource this one reads, say).
  `DEPENDS` only links, so list them in both places. A plugin whose
  dependency is missing, failed or part of a cycle is skipped with a
  message, and so are the plugins depending on it.
- **Finding linked plugins at load time**: plugins carry an `$ORIGIN`
  RPATH on Linux; on Windows the engine adds `./plugins` to the DLL search
  path (`SetDllDirectory`, PATH is still searched) before loading
  anything. A plugin whose linked plugin is missing fails to load
  (`LoadLibrary error 126` on Windows).
- **Games**: link a plugin with `target_link_libraries(<game> PRIVATE
  <plugin>)` (plus `BUILD_RPATH "$ORIGIN/../plugins"` on Linux): its
  `includes/` (components, systems, resources) come along, as in
  `bullethell/CMakeLists.txt` with `physics`. List it in
  `GameInterface::plugins` too: the game isn't started if one of them
  wasn't initialized, and unloading the plugin unloads the game first.

`stats` (counts ticks and frames in a `stats::TickStats` resource) and
`stats_report` (prints them at shutdown, through `stats::describe`) are
examples; delete their folders to drop them.

#### Declaring components and systems

`ecs/Declare.hpp` declares a component or a system and registers it, in one
place: nothing to add to `on_init`.

```cpp
COMPONENT(Gun) {
    FIELD(float, cooldown, 0.2f, range(0.0f, 10.0f).step(0.01f))
    FIELD(int, ammo, 30)
    ENUM_FIELD(Mode, mode, Mode::Single, "Single", "Burst")
    int hidden = 0; // works, but the editor and the scenes don't know it
};

SYSTEM(GunSystem, ecs::Components<Gun>, ecs::Resources<Stats>) {
    static void setup(ecs::SystemSetup& setup) { setup.after<PhysicsSystem3D>().only_if(is_server); }
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};
```

- Core registers a library's declared components just before its `on_init`
  and adds its systems just after, both in the order of their names. What
  `on_init` registers by hand still works, and runs alongside.
- `setup` is optional: `after<T>()`, `before<T>()` (Game systems only) and
  `only_if(condition)`, checked once `on_init` is done.
- `Gun{ .ammo = 3 }` makes one, `Gun{ 0.2f, 3 }` doesn't compile: the macro
  gives it an empty base.
- A value with commas goes in parentheses: `glm::vec3(1, 2, 3)`.
- A field behind functions goes in an optional
  `static void describe(ecs::ComponentDescription<Gun>&)`.
- A system whose constructor takes arguments is still a class added in
  `on_init`.
- In the two games, only `src/Components.cpp` registers the components, for the
  other files to compile 2 to 5 times faster: a new header with a `COMPONENT`
  must be included there. Forgotten, the game stops with "Cannot retrieve
  unregistered component". Another game does without unless its
  `CMakeLists.txt` calls `solypengine_components_in`.
- One `SYSTEM` per file of its own, `src/systems/<its name>.cpp`, lets the
  editor's build replace it while the game runs (below).

#### Unloading and reloading

What a plugin's or the game's `on_init` registers is recorded as theirs
(`registry::begin_owner`/`end_owner`, which Core wraps around each
`on_init`): component types and event types it creates, resources it
emplaces (the last one to emplace a resource owns it), systems it adds.

- `registry::unload_owner(name)` removes all of it: the systems (dropped
  from the other systems' dependencies, the rest laid out again), events,
  resources, and component types as `unload_component` does.
- `Core::unload_plugin(name, game)` unloads the plugins depending on it,
  then the plugin itself (`unload_owner`, its object, its library). If the
  game lists it, `game` decides: `GameUnload::Unload` (default) unloads
  the game first, `GameUnload::Keep` leaves it running without the
  plugin. Then the game's systems declaring the plugin's components go
  with them (named on stderr), its other systems keep running and must
  check the plugin's resources and events with `is_valid()`.
- `Core::unload_game()` also deletes every entity, since they're the
  game's world.
- `Core::load_plugin(name)` loads one plugin (its dependencies first),
  `Core::reload_plugin(name, game)` unloads it and loads it again with
  what it took along (dependent plugins, the game), `Core::reload_game()`
  reloads the game (or loads it back after `unload_game`). What a
  reloaded owner registered starts over empty; its Startup systems run
  again.

A single feature no longer needed:

- `registry::unload_system<T>()` removes every system of type `T`,
  `registry::unload_system(id)` one system (a `SystemId` from
  `add_system`/`find_system`).
- `registry::unload_component<T>()` unregisters `T`: every entity's `T`,
  and the systems declaring `T` (they couldn't query it anymore). The
  entities stay. `register_component<T>()` brings it back, empty.

All of this happens between frames, never while a system runs, and with
the library still loaded (unloading runs its destructors). From inside a
system:

- `command.unload_system<T>()` / `command.unload_component<T>()`, applied
  at the end of the phase like other commands (a system can unload
  itself);
- push an `ecs::LibraryRequest` (`LoadPlugin`, `UnloadPlugin`,
  `ReloadPlugin`, `UnloadGame`, `ReloadGame`, plus `keep_game`) to
  `EngineState::library_requests`: Core carries them out after Graphics.
  A game can ask for its own reload this way.

Core unloads everything after the Shutdown systems, the game first, then
the plugins latest first. A reload reads the same file again, so a game
rebuilt in the meantime comes back with its new code (Stop in the editor
reloads it too); `ctest` checks that libraries really leave the memory
(`engine/tests/reload_tests.cpp`, in
the full builds). Rebuild and reload everything that uses
a component whose members changed: they share it in memory. On Windows
a loaded `.dll` can't be overwritten, so to pick up a new build, unload,
rebuild, then load (and a plugin a running game links against stays
mapped: its code isn't replaced). Not undone: assets registered in the
`AssetStore`, and a `SystemId` kept on a removed system dangles.

#### Changing a system while the game runs

In the editor's build (Linux only), each file of the game's `src/systems/`
is a library of its own, `games/<game>.systems/<name>.so`
(`cmake/SplitSystems.cmake`; the other builds put them all in the game's
library). Leave the engine running, change the system, run
`./build.sh editor` in another terminal: only that one is compiled, and it
replaces the running one within half a second of being built. The terminal
says `Reloaded system: EnemyAISystem`.

- Entities, components, resources and the other systems stay as they are.
  The system's own members start over; its place among the others is kept,
  and its `setup` is read again.
- A file added to `src/systems/` is added to the game, one removed is
  removed from it.
- For the systems' code only. They share the components in memory with the
  game, so a system built from other headers than the running game's
  (`COMPONENT`s, the engine's, the plugins') is refused: the one running
  goes on, and the terminal says to reload the game (Stop). Any change to a
  shared header counts, even a comment; a system's own header doesn't,
  unless it declares a component.
- Code outside `src/systems/` (helpers, systems added in `on_init`) is the
  game's: it comes with the next Stop.
- A `static` or `inline` variable in a header, if it isn't constant, has one
  copy per library: share state through a resource instead.
- `engine/includes/game/SystemLibraries.hpp` does it,
  `engine/tests/split_systems_tests.cpp` tests it.

### The editor (`plugins/editor`)

Modelled on Unreal's. `./build.sh editor` makes an engine that opens in it,
on the level, with nothing running (`./solypengine --editor` does the same
with the other builds). The level is seen through a free camera, the keyboard
and mouse are the editor's, and the toolbar plays it:

| Button | Key | |
|---|---|---|
| Play | Alt P | Plays the level from its start, past the game's menus |
| Simulate | Alt S | The same, seen through the free camera |
| Pause / Resume | Pause | Freezes everything; Step then runs one tick |
| Eject / Possess | F8 | Out of the game with the free camera while it runs, and back |
| Stop | Esc | Back to the level as it was edited, whatever happened in it |
| | Shift F1 | Frees the mouse from the game; a click in the game gives it back |

Play starts the scene being edited. Stop reloads the game and comes back to
that scene, whichever the game went to, as it was in the editor, saved or
not. Changes made to the scene's objects while playing are edits like the
others: they are kept. The game's own "Quit" stops too.

**Release has no editor at all**: neither the plugin, nor what is there for
it in the engine, the renderer and the games (`#ifdef
SOLYPENGINE_EDITOR_TOOLS`, set by the CMake option `SOLYPENGINE_EDITOR`):
saving scenes, pausing, the free camera, the checks on edited fields. What
code only a tool needs goes under it too. For the editor at full speed:
`./build.sh editor`.

In Debug, F1 opens it over the running game, paused, and closes
it. F2 goes back into the game, and out of it again, paused.

In the world, as in Unreal (keys by position: WASD is ZQSD on AZERTY):

| Input | Action |
|---|---|
| Right button held | Look; WASD to fly, E / Q up and down, Shift faster, wheel: speed |
| Middle button held / wheel | Pan / go forward |
| Left click | Select (an object or an icon) |
| W, E, R (Z, E, R on AZERTY) | Move, turn, scale with the handles; Ctrl held: by steps |
| F | Go to the selection |

- **Invisible things** get icons: lights, cameras, sounds, hidden and empty
  entities. Colliders are outlined in green. Selected, a light shows its
  reach and a camera what it sees. The toolbar turns each off, and brings
  back the HUD and the fog. A light without a position is a button there.
- The handles turn with the selection: it moves, turns and scales along its
  own axes. The toolbar's `Own axes` button switches moving and turning to
  the world's.
- Scaling doesn't resize a `Collider3D` (physics ignores the scale): change
  its size in Details. Moving something wakes the
  bodies up: what nothing holds falls once the simulation runs.
- The free camera needs a game in 3D; a 2D one is shown as it is.
- **The 2D** (menus, HUD) is shown whole, smaller, between the panels, when
  the scene has some or with the toolbar's `HUD` button. Click an element to
  select it, again for the one below; pull it to move it (its `ui::Box`
  `offset`), Ctrl held: by steps of 10. What fills the screen is selected in
  the Outliner.

The panels:

- **Outliner**: every alive entity, children under their
  `GlobalTransform::_parent`. The filter takes a name, any component or
  `#id`. Right click or Del deletes, children included. Drop a row on
  another to attach it, below the rows to detach it: it stays where it is in
  the world. In a scene, the parent must be in the same one.
- **Details**: the selected entity's components, edited in place, added
  and removed. Naming an entity gives it an `ecs::Name`. A field
  pointing to another entity (a parent, a target) is a list, "Go" selects
  what it points to.
- They are hidden while the game has the mouse.

- **The scene** to edit is picked in the list next to Save, `*` on those
  changed; going to another one loses nothing. "New scene..." makes one,
  empty or a copy. The `Scenes` menu shows several at once, and says which
  one new objects go to. Not while the game is played.
- **Save** (Ctrl S): writes every scene changed, see "Scenes" below. Entities
  that aren't part of the scene are dimmed, and edits to them last until
  the game reloads; right click adds one to the scene or takes it out.
  "New" creates in the scene. `Save*` means there is something to save.

On a network client, the server's next snapshot overwrites what it
replicates.

How it fits:

- Pausing is `EngineState::frozen` and `frozen_steps`, apart from the game's
  own `time_scale`. Ticks keep running with dt 0, so an edited `Transform`
  still shows.
- Play sets `EngineState::start_level`, for the game to skip its menus
  (bullethell: `GameFlowSystem`). `EngineState::editing` is set while
  editing: the game adds no screen of its own then. Stop asks for a `ReloadGame`, after
  `Scene::keep`; the `scenes` plugin takes them back with `Scene::resume`.
- `registry::describe_component<T>()` lists a component's fields (see
  `ecs/ComponentInfo.hpp`); the engine's are in `NativeDescriptions.cpp`, a
  plugin or a game describes its own in `on_init`. A component nobody
  described still shows up, without fields. Systems computing a value
  every frame win over an edit: list those fields with `read_only`.
- `select_entity("target", &T::target)` describes a
  `std::optional<ecs::entity>`, saved in scenes as that entity's id there.
  What would lead back to the first entity is refused, unless it's followed
  by `.allow_recursion()`: for two entities to point to each other.
- `renderer::UiOverlay` is all the editor and the renderer share: raw input
  and captures one way, triangles and one texture the other. ImGui stays
  in the plugin, raylib in the renderer.
- `UiOverlay::camera` replaces the game's camera on the screen while set;
  `hide_2d` and `hide_fog` clear the view, `frame_2d` is where the 2D goes. The handles are ImGuizmo.
- `WindowInfo::cursor_override` frees the cursor whatever the game asks.
  Backends apply `effective_cursor_mode()`.

Panel positions are kept in `editor.ini` (git-ignored).

`plugins/editor/tests` drives the whole editor without a window, clicks and
drags included. `./build.sh test` builds without graphics, so it skips it:
run `ctest` in `build/` or `build-editor/`.

### Scenes (`engine/includes/scene/Scene.hpp`)

A level as data: `ecs::Scene` reads objects, their components and fields
from JSON (the format is in the header), and `instantiate()` makes the
entities, through the same descriptions as the inspector. Which ones are
open, and going from one to another, is the `scenes` plugin's.

```cpp
auto scenes = sys.resource<scenes::Scenes>();
scenes->open("arena");       // replaces everything
scenes->add("pause_menu");   // over it
scenes->remove("pause_menu");
```

- A name is a file of the game's scenes directory (`scenes::Settings`, set
  in `on_init`). The change happens between two frames
  (`EngineState::between_frames`), never while a system runs.
- Opening one deletes every entity but the `scenes::Persistent` ones and
  their children. `Settings::opened` is called once the new ones are there:
  for the game to start over what isn't an entity. A scene that can't be
  read changes nothing: `error()` says why.
- A scene holds how things **start**. Only editor edits change it, never
  the simulation: saving mid-game doesn't save the crates where they were
  shoved. Opening it again gives that start back.
- `ecs::SceneObject` marks the entities made from one: which scene, which
  object.
- bullethell's are in `bullethell/scenes/`: `main_menu` (behind the menu),
  `arena` and `entrepot`, the levels, and the screens, `ui_*`. Any other file
  there is one more level, in the menu's "Niveau" entry. A button's actions
  are those of `GameFlowSystem::activate`, the values those `HudSystem` sets.
  The player is still made in C++, and kept. What a level has besides its objects (the terminal, the
  dungeon, robots from the start) is its object with a `LevelRules`.
- **Debug** and **editor** builds read and save these files themselves.
  **Release** reads the copies in `./games/scenes`, a **package** those built
  in: rebuild after saving.
- Online, the arena only: the server doesn't tell which scene it is in.
- The sun and the fill light are found by name (`Sun`, `Ambient light`) to
  dim them at night.

Not saved: a component nobody described, `Material::params`, `Environment`
(fog, shadows). Online, clients draw a crate or a ball from its `PropLook`:
change its `size` along with the `Cuboid`'s, a new color won't show there.

### Networking (`plugins/network`)

Stages 1 to 3 of `NetworkPlan.md`, and part of stage 4: the **transport
and sessions**, **replication** with delta snapshots and a client that
plays them back blended, and bullethell in coop with an authoritative
server. A game can also start, change or stop the network while running
(`Network::restart`): bullethell's menu hosts and joins that way.

```bash
./solypengine --headless --game=bullethell --server        # dedicated server, UDP 27015
./solypengine --game=bullethell --server=4000              # same, hosting with a window
./solypengine --game=bullethell --connect=192.168.1.10     # join (host[:port])
./solypengine --game=bullethell --connect=localhost --net-latency=50 --net-jitter=10 --net-loss=5
```

| Option | Meaning |
|---|---|
| `--server[=port]` | serve on that UDP port (27015 by default), IPv4, all interfaces |
| `--connect=host[:port]` | join a server (resolved once, at startup) |
| `--max-clients=N` | refuse clients past N (4 by default) |
| `--net-latency=MS`, `--net-jitter=MS`, `--net-loss=PERCENT` | simulate a bad network, each way |
| `--net-interp=MS` | client: show the world that far behind the server (`auto`, the default, adapts it; `off` applies each snapshot as soon as it's whole, unblended) |

Without `--server` or `--connect` the plugin stays **offline**: no socket,
its systems return at once, solo is unchanged. An invalid option is
reported on stderr and leaves it offline. Core passes the whole command
line to plugins as `EngineState::arguments`. On screen, F3 adds a line
with the role, the peers, the RTT and the loss. The server logs
connections and disconnections on stdout.

Layers, from the bottom (everything under `net::`, headers in
`plugins/network/includes/net/`):

- **`Transport.hpp`**: `ITransport` moves datagrams to and from string
  addresses, nothing more. `UdpTransport` (standalone Asio) runs its
  socket on a thread of its own. Received datagrams wait in a locked queue
  until the main thread's `receive()`, and `send()` hands a copy to that
  thread, so the ECS never sees a network lock. `MemoryTransport`
  (in-process, for the tests), `NullTransport`, and `LinkSimulator`, which
  wraps any of them to add latency, jitter, loss and duplicates in both
  directions, on a clock it is given.
- **`Protocol.hpp`**: the wire format. Bounds-checked little-endian
  `ByteWriter`/`ByteReader` (a read past the end returns 0 and turns the
  reader `!ok()` for good) and the 18-byte header: protocol id `SOLY`,
  protocol version, packet type, flags, sequence, then `ack`, 32 `ack
  bits` (Glenn Fiedler's scheme: each packet acknowledges the 33 before
  it) and the `ack delay`, which is how long the sender held that ack and
  is taken off the RTT sample. Packets stay under 1200 bytes (MTU).
- **`Connection.hpp`**: one end of a link. It has sequence numbers and
  acks, drops duplicate and too-old packets, smooths RTT and loss (a packet
  unacked after 1 s counts as lost), and runs two **channels**:
  `Unreliable` (inputs and snapshots: may be lost, never duplicated) and
  `Reliable` (resent after max(100 ms, 1.5 RTT) until acked, delivered
  exactly once and in order, at most 256 in flight). A connected end sends
  at least one packet every 100 ms (a heartbeat). Messages are split
  across packets as needed, and one message is at most
  `Connection::kMaxMessageSize` (1177 bytes).
- **`Session.hpp`**: `Server` and `Client`, driven by `update(now)`
  (receive, timeouts), `send`, `flush(now)` (send, heartbeats, resends)
  and `take_events()`/`take_messages()`.
  - Handshake: the client repeats `ConnectRequest` (which carries its
    protocol version) every 0.25 s. The server answers `ConnectAccept`
    with a client id (from 1), or `ConnectReject` (other version, server
    full).
  - The client gives up after 5 s. Either side drops the other after 5 s
    of silence (`Timeout`).
  - `disconnect()` sends `Disconnect` three times at once, so the other end
    doesn't wait for its timeout.
- **`Network.hpp`**: the `net::Network` resource around this process's
  `Server` or `Client` (or nothing), `parse_options`, and a `summary()`
  for overlays.

The plugin's systems (`NetworkSystems.hpp`):

| System | Category | What it does |
|---|---|---|
| `NetworkReceiveSystem` | Game, every tick | `update`; snapshots and their acks to `net::Replication`, inputs into the senders' `PlayerInput`, then the tick's `net::PeerEvent` and `net::Message` events |
| `ReplicationSystem` | Update, every frame | server, when a tick ran: capture, then each client's delta; client: play back (`present`), and when a tick ran send the `LocalAvatar`'s input and the ack |
| `NetworkSendSystem` | Update, every frame | `flush` |
| `NetworkShutdownSystem` | Shutdown | disconnects everyone, or leaves |

A game sends with `network->send(channel, bytes)` (client to server;
broadcast on the server) or `send_to(client, ...)`, and reads the two
events. A Game system reading them should
`depends_on(*find_system<net::NetworkReceiveSystem>())`. Link the game
against `network` and list it in `GameInterface::plugins`, as bullethell
does (for its F3 line so far).

#### Replication (`net/Replication.hpp`)

Stage 2: the server is authoritative over the entities it replicates,
and the clients mirror them.

- **What is replicated** is up to the game. It emplaces the
  `net::Replication` resource (on both sides, owned by the game) and
  registers each component type with an **explicit id** and its
  (de)serialization: `replication.add<ecs::Transform>(1,
  net::write_transform, net::read_transform)`. `TypeId`s can't be used:
  they depend on registration order, so they may differ between
  processes. `net::write_nothing`/`read_nothing` handle marker components.
- **Server**: an entity with `net::Replicated` is sent (its `id` is given
  by the resource), with its `net::Owner` (the client whose inputs drive
  it, 0 for nobody or the host) and the registered components it has.
- **Delta snapshots** on the unreliable channel, every tick that has
  clients, split into parts under the message size limit (at most 255).
  The server keeps the last 64 ticks it captured. Each client
  acknowledges, every tick, the newest tick it rebuilt (message 3), and
  gets what changed since that one: the entities and components whose
  bytes differ, the components lost, the entities deleted. Entities that
  didn't change cost nothing. A client that acknowledged nothing the
  server still remembers (new, or silent for over a second) gets
  everything. A lost part only loses its tick: the next delta starts
  from the last tick acknowledged, so there are no spawn or despawn
  events to lose. Entities past what 255 parts hold are left out of the
  capture, so it can always be sent whole.
- **Client playback**: a tick whose parts have all arrived is rebuilt
  (from the tick it's a delta against, which the client keeps too) and
  acknowledged. `present()` then plays the ticks back slightly late,
  every frame: it applies the newest tick at or before the playback
  time (an entity that appears is created, one that disappears is
  deleted, a registered component missing is removed) and **blends**
  the `ecs::Transform`s toward the next tick (positions linearly,
  rotations along the short arc). The delay adapts to how the snapshots
  arrive: the gap between two, plus how late one can be (the worst but
  one of the last second), so the next tick is always there already;
  about 2 ticks on a LAN. Past the newest tick it stays on it. A game
  can blend its own components with `add<T>(id, write, read, blend)`.
- **Encoding**: a component is its type, a one-byte length and its
  bytes. `net::write_transform` sends flags and the position, then the
  rotation (smallest three, 15 bits each: 6 bytes, within 0.01°) and the
  scale only when they aren't the identity: 13 bytes for a position
  alone, 19 with a rotation, instead of 40. In the tests, 500 entities
  take 13 KB whole, 14 bytes when nothing moves, 6.7 KB when 300 move.
- **The local player**: a client entity with `net::LocalAvatar` takes the
  state of the replicated entity the server gives *this* client, instead
  of a copy being created. Its `input::PlayerInput` is sent to the
  server every tick (unreliable). The server writes it into the
  `PlayerInput` of the entity whose `Owner` sent it. The newest input
  wins, and reordered ones are dropped.
- **Messages**: the first byte of a message is its kind. Below
  `net::kFirstGameMessage` (16) they belong to the engine (1: snapshot,
  2: input, 3: snapshot ack) and are consumed by the plugin. The others
  reach the game as `net::Message`.
- `ReplicationSystem` (Update, every frame) does both sides. It works on
  the registry directly, for types only known at run time. Update
  systems run one at a time on the main thread, so this is safe. The
  blended transforms reach the screen at the tick rate, as everything
  else does: `TransformSystem` runs in the ticks.

**In bullethell** (`bullethell/includes/NetPlayers.hpp` for the players,
`NetWorld.hpp` for the rest), coop against the robots:

- **Server**: the only one simulating. One player body per connected
  client, on a circle around the start, driven by that client's inputs
  (`RemotePlayerControlSystem`, sharing `drive_player` and
  `fire_player_bullet` with the local player), so everyone moves and
  fires. Robots drop around a random player and chase the nearest one,
  bullets hit robots, players and scenery, props get shoved: the same
  systems as solo, written for any number of players
  (`live_player_positions`). A player brought to 0 health starts again
  at its spawn point, healed; the others play on (solo still ends the
  run).
- **Replicated**: players (Transform, Health), robots (Transform, their
  animation clip and time, `Dying`), bullets (Transform), loose crates and
  balls (Transform, `PropLook`), and one `ArenaState` entity (scores,
  night, dungeon seed). `ReplicateWorldSystem` marks what the server creates.
- **Dungeon** (`Dungeon.hpp`): one is made at the start, south of the
  arena, behind the pyramid; the terminal's DONJON entry makes another. Only its seed (4 bytes) is
  sent: `DungeonSystem` builds the same walls from it on each side, also
  for a client that joins later. Robots don't find their way around the
  walls yet.
- **Host**: a windowed `--server` also plays, and everyone sees it. A
  dedicated server (`--headless`) starts in Playing, and its own player
  has no body.
- **Client**: simulates nothing of the world. Its player has no local
  physics and follows the server one round trip plus the playback delay
  late (no prediction yet). `WorldVisualSystem` draws the copies (robot model
  and marker, bullet spheres, crates and balls, the crate TV), and takes
  the scores and night from `ArenaState`. The others are drawn as cubes
  in their client's color, with a barrel (`AvatarVisualSystem`); every
  player blinks while invulnerable. Pillars and the floor are static and
  local.
- **Terminal**: on a client, night, heal, the robots switch and a new dungeon are sent
  to the server as a game message (`kTerminalMessage`, reliable); the
  server heals that client's player (one heal per 15 s each). Night and
  the robots switch come back to every client in `ArenaState`. The
  camera pan stays local.
- **Menus**: online, the menus and pause never stop time, and a
  client's "new run" doesn't touch the shared world.
- F3 shows how many entities are replicated.

Not done yet (see the later stages of the plan):

- prediction of the local player (stage 5): on a client, the camera
  turns with the server's player, one round trip and the playback delay
  late;
- bullets sent once at creation instead of in every snapshot, and
  robots sending their animation's start instead of its time (which
  changes every tick, so every walking robot is in every delta);
- priorities and relevance (stage 4): every change goes out every tick;
- positions quantized to the arena's bounds (they're still 3 floats);
- handshake tokens against spoofed addresses, and per-client rate limits;
- a client sharing its process with the server (hosting currently means
  a windowed `--server`);
- reconnecting after a disconnection.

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
about 7.4 ms per frame at 400 of them when each was drawn on its own; they
are now drawn instanced. In a standalone test drawing the robot model's 19
unmerged meshes (the engine merges them by material, so its own figures
were already lower), 400 robots went from 61.7 ms to 1.9 ms and 1000 from
156 ms to 4 ms, with identical pixels. The in-game figure is still to be
measured.

## Roadmap

Highlights (details in `TODO.md`): finishing 3D (instancing, cascaded
shadows, more lights, CCD), polishing the bullethell showcase
(particles, sound, waves), then networking: the transport and replication are in
(`plugins/network`), and bullethell plays in coop online (server
authoritative), with delta snapshots and blended playback; prediction
follows `NetworkPlan.md`.

## License

GPL-3.0, see `LICENSE`.
