#include "ascii/AsciiRenderSystem.hpp"
#include "ascii/Glyphs.hpp"
#include "graphics/Picking.hpp"
#include "graphics/SceneOccluders.hpp"
#include "ecs/Command.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace renderer {

namespace {

using Sample = AsciiRenderSystem::Sample;

constexpr int kSubX = AsciiRenderSystem::kSubX;
constexpr int kSubY = AsciiRenderSystem::kSubY;
constexpr int kSamplesPerCell = kSubX * kSubY;
static_assert(kSamplesPerCell == std::tuple_size_v<decltype(GlyphShape::coverage)>);

constexpr float kNoHit = std::numeric_limits<float>::infinity();
// A cell whose samples are this close to their average (summed squared
// distance, colors 0..1) is a plain colored space.
constexpr float kFlatCell = 0.002f;
// A character must explain this much of the cell's variation to replace
// the plain space: below it, it would only add noise to a soft gradient.
constexpr float kGlyphGain = 0.35f;
// The characters a cell can be drawn with: strokes and dots, which draw an
// edge or a detail. Letters and digits match shapes too, but read as
// stray text scattered over the picture.
constexpr std::wstring_view kDrawingGlyphs = L".,:;'`\"-_~=^+*/\\|()<>[]";

glm::vec3 rgb(Color const& color)
{
    return { color.r(), color.g(), color.b() };
}

// The camera, over the grid of samples (cols x rows of them).
struct Eye {
    glm::vec3 position{ 0.0f };
    glm::vec3 forward{ 0.0f, 0.0f, -1.0f };
    glm::vec3 right{ 1.0f, 0.0f, 0.0f };
    glm::vec3 up{ 0.0f, 1.0f, 0.0f };
    float tan_half_fov = 0.5f;
    float aspect = 1.0f;
    float near_plane = 0.5f;
    float far_plane = 1500.0f;
    int cols = 0;
    int rows = 0;
};

// The samples a shape can cover: [x0, x1) x [y0, y1).
struct Bounds {
    int x0, y0, x1, y1;
};

// Where `point` lands, in samples, and its depth along the view; false
// behind the eye.
bool project(Eye const& eye, glm::vec3 const& point, glm::vec2& screen, float& depth)
{
    glm::vec3 const relative = point - eye.position;
    depth = glm::dot(relative, eye.forward);
    if (depth < eye.near_plane)
        return false;
    screen.x = (glm::dot(relative, eye.right) / (depth * eye.tan_half_fov * eye.aspect) * 0.5f + 0.5f) * static_cast<float>(eye.cols);
    screen.y = (0.5f - glm::dot(relative, eye.up) / (depth * eye.tan_half_fov) * 0.5f) * static_cast<float>(eye.rows);
    return true;
}

// The whole screen as soon as one point is behind the eye.
Bounds screen_bounds(Eye const& eye, glm::vec3 const* points, std::size_t count)
{
    Bounds const whole{ 0, 0, eye.cols, eye.rows };
    glm::vec2 low{ kNoHit };
    glm::vec2 high{ -kNoHit };
    for (std::size_t i = 0; i < count; ++i) {
        glm::vec2 screen;
        float depth;
        if (!project(eye, points[i], screen, depth))
            return whole;
        low = glm::min(low, screen);
        high = glm::max(high, screen);
    }
    return {
        std::max(0, static_cast<int>(std::floor(low.x)) - 1),
        std::max(0, static_cast<int>(std::floor(low.y)) - 1),
        std::min(eye.cols, static_cast<int>(std::ceil(high.x)) + 1),
        std::min(eye.rows, static_cast<int>(std::ceil(high.y)) + 1),
    };
}

// The 8 corners of the box `to_world` takes [-0.5, 0.5]^3 to.
std::array<glm::vec3, 8> box_corners(glm::mat4 const& to_world)
{
    std::array<glm::vec3, 8> corners;
    for (int c = 0; c < 8; ++c) {
        glm::vec3 const local{ (c & 1) ? 0.5f : -0.5f, (c & 2) ? 0.5f : -0.5f, (c & 4) ? 0.5f : -0.5f };
        corners[static_cast<std::size_t>(c)] = glm::vec3(to_world * glm::vec4(local, 1.0f));
    }
    return corners;
}

// Ray against the box [-0.5, 0.5]^3 of its own space (origin and
// direction already brought into it): distance along the ray and the
// face it enters through. Misses from inside the box.
bool hit_unit_box(glm::vec3 origin, glm::vec3 direction, float& distance, glm::vec3& normal)
{
    float near_t = -kNoHit;
    float far_t = kNoHit;
    int axis = -1;
    float side = 0.0f;
    for (int i = 0; i < 3; ++i) {
        if (std::abs(direction[i]) < 1e-9f) {
            if (origin[i] < -0.5f || origin[i] > 0.5f)
                return false;
            continue;
        }
        float t0 = (-0.5f - origin[i]) / direction[i];
        float t1 = (0.5f - origin[i]) / direction[i];
        float entering_side = -1.0f;
        if (t0 > t1) {
            std::swap(t0, t1);
            entering_side = 1.0f;
        }
        if (t0 > near_t) {
            near_t = t0;
            axis = i;
            side = entering_side;
        }
        far_t = std::min(far_t, t1);
        if (near_t > far_t)
            return false;
    }
    if (axis < 0 || near_t <= 0.0f)
        return false;
    distance = near_t;
    normal = glm::vec3(0.0f);
    normal[axis] = side;
    return true;
}

bool hit_sphere(glm::vec3 origin, glm::vec3 direction, glm::vec3 center, float radius, float& distance)
{
    glm::vec3 const to_center = center - origin;
    float const along = glm::dot(to_center, direction);
    float const miss2 = glm::dot(to_center, to_center) - along * along;
    float const radius2 = radius * radius;
    if (miss2 > radius2)
        return false;
    float const half_chord = std::sqrt(radius2 - miss2);
    distance = along - half_chord;
    return distance > 0.0f;
}

struct SceneLight {
    components3d::Light::Type type;
    glm::vec3 color;
    glm::vec3 direction;
    glm::vec3 position;
    float range;
    float inner_cos;
    float outer_cos;
};

// graphics/shaders/lighting.glsl's solyShade, minus the shadows. It runs
// for every sample, so lights that can't reach it are skipped early, and
// highlights below `specular_cutoff` (cos of the half angle where they
// fade under 1/1000) aren't computed.
glm::vec3 shade(Sample const& sample, glm::vec3 position, glm::vec3 to_view, glm::vec3 ambient,
    std::vector<SceneLight> const& lights, Environment const& environment, float specular_cutoff)
{
    glm::vec3 diffuse = ambient;
    glm::vec3 specular{ 0.0f };
    for (SceneLight const& light : lights) {
        glm::vec3 to_light;
        float strength = 1.0f;
        if (light.type == components3d::Light::Type::Directional) {
            to_light = -light.direction;
        } else {
            glm::vec3 const offset = light.position - position;
            float const dist2 = glm::dot(offset, offset);
            if (dist2 >= light.range * light.range)
                continue;
            float const dist = std::sqrt(dist2);
            to_light = offset / std::max(dist, 0.0001f);
            float const fade = 1.0f - dist / std::max(light.range, 0.0001f);
            strength = fade * fade;
            if (light.type == components3d::Light::Type::Spot) {
                float const along = glm::dot(-to_light, light.direction);
                if (along <= light.outer_cos)
                    continue;
                strength *= glm::smoothstep(light.outer_cos, light.inner_cos, along);
            }
        }
        float const facing = glm::dot(sample.normal, to_light);
        if (facing <= 0.0f)
            continue;
        diffuse += light.color * facing * strength;
        if (sample.specular > 0.0f) {
            float const highlight = glm::dot(sample.normal, glm::normalize(to_light + to_view));
            if (highlight > specular_cutoff)
                specular += light.color * std::pow(highlight, environment.shininess)
                    * environment.specular_strength * sample.specular * strength;
        }
    }
    return sample.albedo * diffuse + specular;
}

// The glyph table, ready for fitting: coverage scaled so the densest
// region of any glyph is 1 (a glyph's strokes read as solid at a
// glance, far more than their measured ink), plus the sums the least
// squares fit needs.
struct FitGlyph {
    wchar_t glyph;
    std::array<float, kSamplesPerCell> coverage;
    float coverage_sum;
    float denominator; // n * sum(c^2) - sum(c)^2, 0 for a blank glyph
};

std::vector<FitGlyph> const& fit_glyphs()
{
    static std::vector<FitGlyph> const glyphs = [] {
        float densest = 0.0f;
        for (GlyphShape const& shape : kGlyphShapes)
            for (float c : shape.coverage)
                densest = std::max(densest, c);
        std::vector<FitGlyph> out;
        for (GlyphShape const& shape : kGlyphShapes) {
            if (kDrawingGlyphs.find(shape.glyph) == std::wstring_view::npos)
                continue;
            FitGlyph glyph{ shape.glyph, {}, 0.0f, 0.0f };
            float squares = 0.0f;
            for (std::size_t i = 0; i < shape.coverage.size(); ++i) {
                glyph.coverage[i] = shape.coverage[i] / densest;
                glyph.coverage_sum += glyph.coverage[i];
                squares += glyph.coverage[i] * glyph.coverage[i];
            }
            glyph.denominator = static_cast<float>(kSamplesPerCell) * squares - glyph.coverage_sum * glyph.coverage_sum;
            if (glyph.denominator > 1e-6f)
                out.push_back(glyph);
        }
        return out;
    }();
    return glyphs;
}

// The character, text color and background that best reproduce a cell's
// samples: for each glyph, sample i is modeled as bg + coverage_i * (fg -
// bg), fitted by least squares per channel; the glyph leaving the
// smallest error wins over a plain space of the average color.
Cell fit_cell(std::array<glm::vec3, kSamplesPerCell> const& samples)
{
    glm::vec3 sum{ 0.0f };
    float squares = 0.0f;
    for (glm::vec3 const& s : samples) {
        sum += s;
        squares += glm::dot(s, s);
    }
    float const n = static_cast<float>(kSamplesPerCell);
    glm::vec3 const mean = sum / n;
    float const flat_error = squares - glm::dot(sum, sum) / n;
    Cell best{ L' ', mean, mean, false };
    if (flat_error < kFlatCell)
        return best;
    float best_error = flat_error * (1.0f - kGlyphGain);

    for (FitGlyph const& glyph : fit_glyphs()) {
        glm::vec3 weighted{ 0.0f };
        for (std::size_t i = 0; i < samples.size(); ++i)
            weighted += samples[i] * glyph.coverage[i];
        glm::vec3 const contrast = (n * weighted - glyph.coverage_sum * sum) / glyph.denominator;
        glm::vec3 const background = (sum - contrast * glyph.coverage_sum) / n;
        float const error = squares - glm::dot(background, sum) - glm::dot(contrast, weighted);
        if (error < best_error) {
            best_error = error;
            best = Cell{ glyph.glyph, background + contrast, background, false };
        }
    }
    best.fg = glm::clamp(best.fg, 0.0f, 1.0f);
    best.bg = glm::clamp(best.bg, 0.0f, 1.0f);
    return best;
}

// Runs row(y) for every y in [begin, end), split into bands across the
// cores: this runs in the Graphics phase, when the engine's own workers
// are idle. Only for loops where each row writes its own data.
template<typename Row>
void parallel_rows(int begin, int end, Row&& row)
{
    static unsigned const kThreads = std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
    int const count = end - begin;
    // Below this many rows per thread, starting threads costs more.
    constexpr int kMinRows = 8;
    int const bands = std::clamp(count / kMinRows, 1, static_cast<int>(kThreads));
    auto band = [&](int b) {
        for (int y = begin + count * b / bands; y < begin + count * (b + 1) / bands; ++y)
            row(y);
    };
    std::vector<std::jthread> workers;
    workers.reserve(static_cast<std::size_t>(bands - 1));
    for (int b = 1; b < bands; ++b)
        workers.emplace_back(band, b);
    band(0);
}

// UTF-8 to wide characters; an invalid byte comes out as '?'.
std::wstring decode_utf8(std::string const& text)
{
    std::wstring out;
    for (std::size_t i = 0; i < text.size();) {
        auto const lead = static_cast<unsigned char>(text[i]);
        int const length = lead < 0x80 ? 1 : (lead >> 5) == 0x6 ? 2 : (lead >> 4) == 0xE ? 3 : (lead >> 3) == 0x1E ? 4 : 0;
        if (length == 0 || i + static_cast<std::size_t>(length) > text.size()) {
            out += L'?';
            ++i;
            continue;
        }
        char32_t code = length == 1 ? lead : lead & (0x7F >> length);
        for (int k = 1; k < length; ++k)
            code = (code << 6) | (static_cast<unsigned char>(text[i + static_cast<std::size_t>(k)]) & 0x3F);
        out += static_cast<wchar_t>(code);
        i += static_cast<std::size_t>(length);
    }
    return out;
}

}

AsciiRenderSystem::AsciiRenderSystem(Terminal& terminal, ModelMap const& models)
    : _terminal(terminal)
    , _models(models)
{
}

void AsciiRenderSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    if (!_terminal.is_open())
        return;

    int const cols = _terminal.cols();
    int const rows = _terminal.rows();
    std::size_t const cell_count = static_cast<std::size_t>(cols) * static_cast<std::size_t>(rows);
    auto cell_index = [cols](int x, int y) { return static_cast<std::size_t>(y) * static_cast<std::size_t>(cols) + static_cast<std::size_t>(x); };

    float window_width = 1280.0f;
    float window_height = 720.0f;
    glm::vec3 clear{ 0.0f };
    if (auto window = sys_con.resource<WindowInfo>(); window.is_valid()) {
        window_width = static_cast<float>(std::max(window->width, 1));
        window_height = static_cast<float>(std::max(window->height, 1));
        clear = rgb(window->clear_color);
    }
    _cells.assign(cell_count, Cell{ L' ', clear, clear, false });

    auto is_visible = [&sys_con](ecs::entity entity) {
        auto &vis = sys_con.get<components2d::Visibility>(entity);
        return !vis || vis->visible;
    };

    // --- 3D camera --- (the first active one, placed as RaylibRenderSystem does)
    bool has_camera3d = false;
    Eye eye;
    eye.cols = cols * kSubX;
    eye.rows = rows * kSubY;
    eye.aspect = static_cast<float>(eye.cols) / static_cast<float>(std::max(eye.rows, 1));
    // Cameras with a render target are left out: no render targets here.
    CameraView screen_view;
    for (auto [entity, cam] : sys_con.query<components3d::Camera>()) {
        auto &global = sys_con.get<ecs::GlobalTransform>(entity);
        if (!cam.active || cam.target.value() != 0 || !global)
            continue;

        CameraView const view = camera_view(cam, *global, static_cast<float>(eye.cols), static_cast<float>(eye.rows));
        eye.position = view.eye;
        eye.forward = view.forward;
        eye.right = view.right;
        eye.up = view.up;
        eye.tan_half_fov = std::tan(glm::radians(cam.fov) * 0.5f);
        eye.near_plane = cam.near_plane;
        eye.far_plane = cam.far_plane;
        // The resource is in WindowInfo pixels, like the 2D overlay.
        screen_view = camera_view(cam, *global, window_width, window_height);
        has_camera3d = true;
        break;
    }
    if (auto view_resource = sys_con.resource<CameraView>(); view_resource.is_valid())
        *view_resource.operator->().operator->() = screen_view;

    // What hides what: WorldAnchors below, and game systems through the
    // resource (picking).
    collect_occluders(sys_con, _occluders, [this](AssetId model, glm::vec3& low, glm::vec3& high) {
        auto const found = _models.find(model);
        if (found == _models.end())
            return false;
        low = found->second->low;
        high = found->second->high;
        return true;
    }, &_occluder_cache);

    // Text3D, written over the characters once they're fitted.
    struct WorldText {
        glm::vec2 cell;
        float distance;
        std::wstring content;
        glm::vec3 color;
        components3d::Text3D::Align align;
    };
    std::vector<WorldText> world_texts;

    if (has_camera3d && cell_count > 0) {
        Environment environment;
        if (auto resource = sys_con.resource<Environment>(); resource.is_valid())
            environment = *resource.operator->().operator->();

        // --- Lights --- (render space; see components3d::Light)
        glm::vec3 ambient{ 0.0f };
        std::vector<SceneLight> lights;
        bool any_light = false;
        for (auto [entity, light] : sys_con.query<components3d::Light>()) {
            any_light = true;
            glm::vec3 const color = rgb(light.color) * light.intensity;
            if (light.type == components3d::Light::Type::Ambient) {
                ambient += color;
                continue;
            }
            if (lights.size() >= 8)
                continue;
            auto &global = sys_con.get<ecs::GlobalTransform>(entity);
            if (!global && light.type != components3d::Light::Type::Directional)
                continue;

            glm::vec3 direction = light.direction;
            if (global)
                direction = glm::mat3(global->matrix) * direction;
            if (glm::length(direction) > 1e-6f)
                direction = glm::normalize(direction);
            glm::vec3 position{ 0.0f };
            if (global) {
                Vec3 const pos = global->get_position();
                position = { pos.x, pos.z, pos.y };
            }
            lights.push_back({
                light.type, color, { direction.x, direction.z, direction.y }, position, light.range,
                std::cos(glm::radians(light.inner_angle)),
                std::cos(glm::radians(std::max(light.outer_angle, light.inner_angle + 0.1f))),
            });
        }
        // No lights at all: fully lit, as an unlit scene would be.
        if (!any_light) {
            ambient = glm::vec3(1.0f);
            environment.specular_strength = 0.0f;
        }

        // --- Rays ---
        std::size_t const sample_count = static_cast<std::size_t>(eye.cols) * static_cast<std::size_t>(eye.rows);
        auto index = [&eye](int x, int y) { return static_cast<std::size_t>(y) * static_cast<std::size_t>(eye.cols) + static_cast<std::size_t>(x); };
        _rays.resize(sample_count);
        _samples.resize(sample_count);
        parallel_rows(0, eye.rows, [&](int y) {
            float const ndc_y = 1.0f - (static_cast<float>(y) + 0.5f) / static_cast<float>(eye.rows) * 2.0f;
            for (int x = 0; x < eye.cols; ++x) {
                float const ndc_x = (static_cast<float>(x) + 0.5f) / static_cast<float>(eye.cols) * 2.0f - 1.0f;
                _rays[index(x, y)] = glm::normalize(eye.forward
                    + eye.right * (ndc_x * eye.tan_half_fov * eye.aspect)
                    + eye.up * (ndc_y * eye.tan_half_fov));
                _samples[index(x, y)] = Sample{ kNoHit, glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f), 0.0f };
            }
        });

        // Keeps the closest hit per sample. `hit(ray, distance, normal)`
        // tests one sample's ray. A shape too small to cover any sample is
        // still drawn on the sample under its center.
        auto cast = [&](Bounds const& bounds, Sample proto, glm::vec3 const& center, auto&& hit) {
            bool any_hit = false;
            for (int y = bounds.y0; y < bounds.y1; ++y) {
                for (int x = bounds.x0; x < bounds.x1; ++x) {
                    std::size_t const i = index(x, y);
                    float distance = kNoHit;
                    glm::vec3 normal;
                    if (!hit(_rays[i], distance, normal) || distance > eye.far_plane)
                        continue;
                    any_hit = true;
                    if (distance >= _samples[i].distance)
                        continue;
                    proto.distance = distance;
                    proto.normal = normal;
                    _samples[i] = proto;
                }
            }
            glm::vec2 screen;
            float depth;
            if (any_hit || !project(eye, center, screen, depth))
                return;
            int const x = static_cast<int>(screen.x);
            int const y = static_cast<int>(screen.y);
            float const distance = glm::length(center - eye.position);
            if (x < 0 || y < 0 || x >= eye.cols || y >= eye.rows || distance > eye.far_plane || distance >= _samples[index(x, y)].distance)
                return;
            proto.distance = distance;
            proto.normal = glm::normalize(eye.position - center);
            _samples[index(x, y)] = proto;
        };

        // A box given as the matrix taking [-0.5, 0.5]^3 to render space.
        auto cast_box = [&](glm::mat4 const& to_world, Sample const& proto) {
            std::array<glm::vec3, 8> const corners = box_corners(to_world);
            glm::mat4 const to_local = glm::inverse(to_world);
            glm::mat3 const normal_matrix = glm::transpose(glm::mat3(to_local));
            glm::vec3 const origin = glm::vec3(to_local * glm::vec4(eye.position, 1.0f));
            cast(screen_bounds(eye, corners.data(), corners.size()), proto, glm::vec3(to_world[3]),
                [&](glm::vec3 const& ray, float& distance, glm::vec3& normal) {
                    glm::vec3 local_normal;
                    if (!hit_unit_box(origin, glm::mat3(to_local) * ray, distance, local_normal))
                        return false;
                    normal = glm::normalize(normal_matrix * local_normal);
                    return true;
                });
        };

        // A triangle (render space, with vertex normals) rasterized into
        // the samples, back faces culled; the depth and normal are
        // interpolated perspective-correct. shortcut: a triangle crossing
        // the near plane is dropped, not clipped.
        auto raster = [&](std::array<glm::vec3, 3> const& p, std::array<glm::vec3, 3> const& n, Sample proto) {
            if (glm::dot(glm::cross(p[1] - p[0], p[2] - p[0]), p[0] - eye.position) >= 0.0f)
                return;
            std::array<glm::vec2, 3> s;
            std::array<float, 3> z;
            for (std::size_t k = 0; k < 3; ++k)
                if (!project(eye, p[k], s[k], z[k]))
                    return;
            auto edge = [](glm::vec2 a, glm::vec2 b, glm::vec2 c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); };
            float const area = edge(s[0], s[1], s[2]);
            if (std::abs(area) < 1e-9f)
                return;
            glm::vec2 const low = glm::min(s[0], glm::min(s[1], s[2]));
            glm::vec2 const high = glm::max(s[0], glm::max(s[1], s[2]));
            int const x0 = std::max(0, static_cast<int>(std::ceil(low.x - 0.5f)));
            int const y0 = std::max(0, static_cast<int>(std::ceil(low.y - 0.5f)));
            int const x1 = std::min(eye.cols, static_cast<int>(std::floor(high.x - 0.5f)) + 1);
            int const y1 = std::min(eye.rows, static_cast<int>(std::floor(high.y - 0.5f)) + 1);
            for (int y = y0; y < y1; ++y) {
                for (int x = x0; x < x1; ++x) {
                    glm::vec2 const at{ static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f };
                    float const w0 = edge(s[1], s[2], at) / area;
                    float const w1 = edge(s[2], s[0], at) / area;
                    float const w2 = 1.0f - w0 - w1;
                    if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f)
                        continue;
                    float const inverse_depth = w0 / z[0] + w1 / z[1] + w2 / z[2];
                    std::size_t const i = index(x, y);
                    float const distance = 1.0f / (inverse_depth * glm::dot(_rays[i], eye.forward));
                    if (distance > eye.far_plane || distance >= _samples[i].distance)
                        continue;
                    proto.distance = distance;
                    proto.normal = glm::normalize((n[0] * (w0 / z[0]) + n[1] * (w1 / z[1]) + n[2] * (w2 / z[2])) / inverse_depth);
                    _samples[i] = proto;
                }
            }
        };

        // --- The world ---
        for (auto [entity, plane] : sys_con.query<components3d::Plane>()) {
            auto &global = sys_con.get<ecs::GlobalTransform>(entity);
            if (!is_visible(entity) || !global)
                continue;
            Vec3 const pos = global->get_position();
            float const height = pos.z;
            glm::vec2 const half = plane.size * 0.5f;
            glm::vec3 corners[4];
            for (int c = 0; c < 4; ++c)
                corners[c] = { pos.x + ((c & 1) ? half.x : -half.x), height, pos.y + ((c & 2) ? half.y : -half.y) };
            // Infinite: recentered under the camera, so it never ends.
            Bounds const bounds = plane.infinite ? Bounds{ 0, 0, eye.cols, eye.rows } : screen_bounds(eye, corners, 4);
            glm::vec3 const color = rgb(plane.color);
            glm::vec3 const checker = rgb(plane.checker_color);
            // Seen from below, the floor faces the eye all the same.
            glm::vec3 const normal{ 0.0f, eye.position.y >= height ? 1.0f : -1.0f, 0.0f };

            parallel_rows(bounds.y0, bounds.y1, [&](int y) {
                for (int x = bounds.x0; x < bounds.x1; ++x) {
                    std::size_t const i = index(x, y);
                    glm::vec3 const& ray = _rays[i];
                    if (std::abs(ray.y) < 1e-6f)
                        continue;
                    float const distance = (height - eye.position.y) / ray.y;
                    if (distance <= 0.0f || distance > eye.far_plane || distance >= _samples[i].distance)
                        continue;
                    glm::vec3 const point = eye.position + ray * distance;
                    if (!plane.infinite && (std::abs(point.x - pos.x) > half.x || std::abs(point.z - pos.y) > half.y))
                        continue;
                    glm::vec3 albedo = color;
                    if (plane.tile_size > 0.0f) {
                        auto const tile = static_cast<long>(std::floor(point.x / plane.tile_size))
                            + static_cast<long>(std::floor(point.z / plane.tile_size));
                        if (tile & 1)
                            albedo = checker;
                    }
                    _samples[i] = Sample{ distance, normal, albedo, plane.specular };
                }
            });
        }

        for (auto [entity, cuboid] : sys_con.query<components3d::Cuboid>()) {
            auto &global = sys_con.get<ecs::GlobalTransform>(entity);
            if (!is_visible(entity) || !global)
                continue;
            // Bottom face on the entity's position, like the raylib one.
            glm::mat4 const to_world = glm::translate(glm::scale(entity_render_matrix(*global), cuboid.size), glm::vec3(0.0f, 0.5f, 0.0f));
            cast_box(to_world, Sample{ 0.0f, {}, rgb(cuboid.color), cuboid.specular });
        }

        for (auto [entity, chunk] : sys_con.query<components3d::CuboidChunk>()) {
            auto &global = sys_con.get<ecs::GlobalTransform>(entity);
            if (!is_visible(entity) || !global)
                continue;
            glm::mat4 const placement = entity_render_matrix(*global);
            for (components3d::CuboidChunk::Box const& box : chunk.boxes())
                cast_box(chunk_box_render_matrix(placement, box), Sample{ 0.0f, {}, rgb(box.color), box.specular });
        }

        for (auto [entity, sphere] : sys_con.query<components3d::Sphere3D>()) {
            auto &global = sys_con.get<ecs::GlobalTransform>(entity);
            if (!is_visible(entity) || !global)
                continue;
            Vec3 const scale = global->get_scale();
            float const radius = sphere.radius * (scale.x + scale.y + scale.z) / 3.0f;
            glm::vec3 const lift = glm::normalize(glm::vec3(global->matrix[2]));
            Vec3 const pos = global->get_position() + lift * radius;
            glm::vec3 const center{ pos.x, pos.z, pos.y };
            std::array<glm::vec3, 8> const corners = box_corners(
                glm::scale(glm::translate(glm::mat4(1.0f), center), glm::vec3(2.0f * radius)));
            cast(screen_bounds(eye, corners.data(), corners.size()), Sample{ 0.0f, {}, rgb(sphere.color), sphere.specular }, center,
                [&](glm::vec3 const& ray, float& distance, glm::vec3& normal) {
                    if (!hit_sphere(eye.position, ray, center, radius, distance))
                        return false;
                    normal = (eye.position + ray * distance - center) / radius;
                    return true;
                });
        }

        for (auto [entity, mesh] : sys_con.query<components3d::MeshRenderer>()) {
            auto &global = sys_con.get<ecs::GlobalTransform>(entity);
            auto const found = _models.find(mesh.model);
            if (!is_visible(entity) || !global || found == _models.end())
                continue;
            anim::Model const* const model = found->second.get();
            glm::mat4 const to_world = mesh_render_matrix(*global, mesh);

            // Off screen (with room for the animation to reach out of the
            // bind pose): not posed at all.
            glm::vec3 const middle = (model->low + model->high) * 0.5f;
            glm::vec3 const extent = (model->high - model->low) * 1.5f + 1e-3f;
            std::array<glm::vec3, 8> const corners = box_corners(
                to_world * glm::scale(glm::translate(glm::mat4(1.0f), middle), extent));
            Bounds const bounds = screen_bounds(eye, corners.data(), corners.size());
            if (bounds.x0 >= bounds.x1 || bounds.y0 >= bounds.y1)
                continue;

            if (auto &posed = sys_con.get<components3d::Pose>(entity); posed && posed->drawn.size() == model->bones.size()) {
                anim::skin_matrices(*model, posed->drawn, _skin);
            } else {
                auto &animation = sys_con.get<components3d::SkeletalAnimation>(entity);
                anim::sample_clip(*model, animation ? animation->clip : -1, animation ? animation->time : 0.0f,
                    animation && animation->looping, _pose);
                anim::place_bones(*model, _pose, _bones);
                anim::skin_matrices(*model, _bones, _skin);
            }
            anim::skin_vertices(*model, _skin, _positions, _normals);

            glm::mat3 const normal_matrix = glm::transpose(glm::inverse(glm::mat3(to_world)));
            for (std::size_t v = 0; v < _positions.size(); ++v) {
                _positions[v] = glm::vec3(to_world * glm::vec4(_positions[v], 1.0f));
                _normals[v] = normal_matrix * _normals[v];
            }
            glm::vec3 const tint = rgb(mesh.tint);
            for (anim::Model::Triangle const& triangle : model->triangles) {
                std::array<glm::vec3, 3> p;
                std::array<glm::vec3, 3> n;
                for (std::size_t k = 0; k < 3; ++k) {
                    p[k] = _positions[triangle.vertices[k]];
                    n[k] = _normals[triangle.vertices[k]];
                }
                raster(p, n, Sample{ 0.0f, {}, triangle.color * tint, mesh.specular });
            }
        }

        // Billboards: flat rectangles in their tint (no textures here),
        // unlit. A mostly transparent tint isn't drawn.
        for (auto [entity, billboard] : sys_con.query<components3d::Billboard>()) {
            auto &global = sys_con.get<ecs::GlobalTransform>(entity);
            if (!is_visible(entity) || !global || billboard.tint.a() < 0.5f)
                continue;
            // Same rectangle as RaylibRenderSystem draws (screen_view has the
            // eye's position and axes).
            Panel const panel = billboard_panel(billboard, *global, screen_view);
            glm::vec3 const top_left = panel.top_left;
            glm::vec3 const across = panel.across;
            glm::vec3 const down = panel.down;
            glm::vec3 normal = glm::normalize(glm::cross(across, down));
            if (glm::dot(normal, eye.position - top_left) < 0.0f)
                normal = -normal;
            std::array<glm::vec3, 4> const corners{ top_left, top_left + across, top_left + down, top_left + across + down };
            cast(screen_bounds(eye, corners.data(), corners.size()),
                Sample{ 0.0f, {}, rgb(billboard.tint), 0.0f, true }, top_left + (across + down) * 0.5f,
                [&](glm::vec3 const& ray, float& distance, glm::vec3& hit_normal) {
                    float const facing = glm::dot(ray, normal);
                    if (std::abs(facing) < 1e-6f)
                        return false;
                    distance = glm::dot(top_left - eye.position, normal) / facing;
                    if (distance <= 0.0f)
                        return false;
                    glm::vec3 const local = eye.position + ray * distance - top_left;
                    float const a = glm::dot(local, across) / glm::dot(across, across);
                    float const b = glm::dot(local, down) / glm::dot(down, down);
                    hit_normal = normal;
                    return a >= 0.0f && a <= 1.0f && b >= 0.0f && b <= 1.0f;
                });
        }

        // Text3D: one row per line, centered on the block's middle.
        for (auto [entity, text] : sys_con.query<components3d::Text3D>()) {
            auto &global = sys_con.get<ecs::GlobalTransform>(entity);
            if (!is_visible(entity) || !global || text.content.empty())
                continue;
            auto const lines = static_cast<float>(std::count(text.content.begin(), text.content.end(), '\n') + 1);
            glm::vec3 const middle = swap_yz(global->get_position() + text.offset)
                + glm::vec3(0.0f, text.size * global->get_scale().z * lines * 0.5f, 0.0f);
            glm::vec2 screen;
            float depth;
            if (!project(eye, middle, screen, depth) || depth > eye.far_plane)
                continue;
            float const distance = glm::length(middle - eye.position);
            glm::vec3 color = rgb(text.color);
            if (environment.fog) {
                float const fog = std::clamp((distance - environment.fog_start)
                    / std::max(environment.fog_end - environment.fog_start, 0.0001f), 0.0f, 1.0f);
                color = glm::mix(color, rgb(environment.fog_color), fog);
            }
            world_texts.push_back({ screen / glm::vec2(kSubX, kSubY), distance, decode_utf8(text.content), color, text.align });
        }

        // --- Lighting ---
        _colors.resize(sample_count);
        float const specular_cutoff = environment.specular_strength > 0.0f
            ? std::pow(0.001f, 1.0f / std::max(environment.shininess, 1.0f)) : 2.0f;
        parallel_rows(0, eye.rows, [&](int y) {
            for (int x = 0; x < eye.cols; ++x) {
                std::size_t const i = index(x, y);
                Sample const& sample = _samples[i];
                if (sample.distance == kNoHit) {
                    _colors[i] = clear;
                    continue;
                }
                glm::vec3 color = sample.unlit ? sample.albedo
                    : shade(sample, eye.position + _rays[i] * sample.distance, -_rays[i], ambient, lights,
                        environment, specular_cutoff);
                if (environment.fog) {
                    float const fog = std::clamp((sample.distance - environment.fog_start)
                        / std::max(environment.fog_end - environment.fog_start, 0.0001f), 0.0f, 1.0f);
                    color = glm::mix(color, rgb(environment.fog_color), fog);
                }
                _colors[i] = glm::clamp(color, 0.0f, 1.0f);
            }
        });

        // --- Characters ---
        parallel_rows(0, rows, [&](int y) {
            for (int x = 0; x < cols; ++x) {
                std::array<glm::vec3, kSamplesPerCell> cell_samples;
                for (int sy = 0; sy < kSubY; ++sy)
                    for (int sx = 0; sx < kSubX; ++sx)
                        cell_samples[static_cast<std::size_t>(sy * kSubX + sx)] = _colors[index(x * kSubX + sx, y * kSubY + sy)];
                _cells[cell_index(x, y)] = fit_cell(cell_samples);
            }
        });

        // Text3D over the characters, except where something nearer (the
        // cell's middle sample) hides it.
        for (WorldText const& text : world_texts) {
            std::size_t start = 0;
            auto const line_count = static_cast<int>(std::count(text.content.begin(), text.content.end(), L'\n') + 1);
            int row = static_cast<int>(std::floor(text.cell.y - static_cast<float>(line_count) * 0.5f + 0.5f));
            for (; start <= text.content.size(); ++row) {
                std::size_t end = text.content.find(L'\n', start);
                if (end == std::wstring::npos)
                    end = text.content.size();
                auto const length = static_cast<int>(end - start);
                int col = static_cast<int>(std::floor(text.cell.x));
                if (text.align == components3d::Text3D::Align::Center)
                    col -= length / 2;
                else if (text.align == components3d::Text3D::Align::Right)
                    col -= length;
                for (int k = 0; row >= 0 && row < rows && k < length; ++k) {
                    int const x = col + k;
                    if (x < 0 || x >= cols)
                        continue;
                    if (_samples[index(x * kSubX + kSubX / 2, row * kSubY + kSubY / 2)].distance < text.distance - 1.0f)
                        continue;
                    Cell& cell = _cells[cell_index(x, row)];
                    cell.glyph = text.content[start + static_cast<std::size_t>(k)];
                    cell.fg = text.color;
                }
                start = end + 1;
            }
        }
    }

    // --- 2D overlay --- (a Camera2D world without a 3D camera, screen
    // space otherwise; WindowInfo pixels scaled to cells)
    glm::vec2 const cells_per_pixel{ static_cast<float>(cols) / window_width, static_cast<float>(rows) / window_height };
    glm::vec2 camera2d_target{ 0.0f };
    float zoom = 1.0f;
    bool world_2d = false;
    if (!has_camera3d) {
        for (auto [entity, cam] : sys_con.query<components2d::Camera2D>()) {
            if (!cam.active)
                continue;
            if (auto &global = sys_con.get<ecs::GlobalTransform>(entity))
                camera2d_target = { global->matrix[3][0], global->matrix[3][1] };
            zoom = cam.zoom;
            world_2d = true;
            break;
        }
    }
    // shortcut: no rotation and no parallax, unlike the raylib renderer.
    auto to_cells = [&](glm::vec2 pixel) {
        if (world_2d)
            pixel = (pixel - camera2d_target) * zoom + glm::vec2(window_width, window_height) * 0.5f;
        return pixel * cells_per_pixel;
    };
    auto blend = [&](int x, int y, Color const& color) {
        Cell& cell = _cells[cell_index(x, y)];
        float const alpha = color.a();
        cell.bg = glm::mix(cell.bg, rgb(color), alpha);
        cell.fg = glm::mix(cell.fg, rgb(color), alpha);
        if (alpha >= 0.999f)
            cell.glyph = L' ';
    };
    float const scale_2d = world_2d ? zoom : 1.0f;

    // Where an entity's 2D component goes, in cells, and the factor its
    // size is scaled by: WindowInfo pixels, or its WorldAnchor's point
    // seen through the 3D camera. Nothing for what isn't drawn (into a
    // render target, or an anchor out of sight).
    struct Placed {
        glm::vec2 cells;
        float scale;
    };
    auto place = [&](ecs::entity entity, ecs::GlobalTransform const& global) -> std::optional<Placed> {
        if (auto &canvas = sys_con.get<components2d::CanvasTarget>(entity); canvas && canvas->target.value() != 0)
            return std::nullopt;
        auto &anchor = sys_con.get<components2d::WorldAnchor>(entity);
        if (!anchor || !has_camera3d)
            return Placed{ to_cells({ global.matrix[3][0], global.matrix[3][1] }), scale_2d };
        glm::vec3 const world_point = global.get_position() + anchor->world_offset;
        glm::vec3 const point = swap_yz(world_point);
        glm::vec2 screen;
        float depth;
        if (!project(eye, point, screen, depth))
            return std::nullopt;
        float const distance = glm::length(point - eye.position);
        if (anchor->max_distance > 0.0f && distance > anchor->max_distance)
            return std::nullopt;
        float factor = 1.0f;
        if (anchor->occluded && !_occluders.in_sight(swap_yz(eye.position), world_point, { static_cast<std::size_t>(entity) }))
            return std::nullopt;
        if (anchor->reference_distance > 0.0f)
            factor = std::clamp(anchor->reference_distance / std::max(distance, 1e-3f), anchor->min_scale, anchor->max_scale);
        return Placed{ screen / glm::vec2(kSubX, kSubY) + anchor->screen_offset * factor * cells_per_pixel, factor };
    };

    auto draw_rect = [&](ecs::entity entity, ecs::GlobalTransform const& global, Placed const& at) {
        components2d::Rect const& rect = *sys_con.get<components2d::Rect>(entity);
        Vec3 const scale = global.get_scale();
        glm::vec2 const center = at.cells;
        glm::vec2 const half = rect.size * glm::vec2(scale.x, scale.y) * at.scale * cells_per_pixel * 0.5f;
        int const x0 = std::max(0, static_cast<int>(std::ceil(center.x - half.x - 0.5f)));
        int const y0 = std::max(0, static_cast<int>(std::ceil(center.y - half.y - 0.5f)));
        int const x1 = std::min(cols, static_cast<int>(std::floor(center.x + half.x - 0.5f)) + 1);
        int const y1 = std::min(rows, static_cast<int>(std::floor(center.y + half.y - 0.5f)) + 1);
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x)
                blend(x, y, rect.color);
    };

    auto draw_circle = [&](ecs::entity entity, ecs::GlobalTransform const& global, Placed const& at) {
        components2d::Circle const& circle = *sys_con.get<components2d::Circle>(entity);
        Vec3 const scale = global.get_scale();
        glm::vec2 const center = at.cells;
        float const radius_pixels = circle.radius * (scale.x + scale.y) * 0.5f * at.scale;
        glm::vec2 const radius = radius_pixels * cells_per_pixel;
        int const x0 = std::max(0, static_cast<int>(center.x - radius.x));
        int const y0 = std::max(0, static_cast<int>(center.y - radius.y));
        int const x1 = std::min(cols, static_cast<int>(center.x + radius.x) + 1);
        int const y1 = std::min(rows, static_cast<int>(center.y + radius.y) + 1);
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                glm::vec2 const offset = (glm::vec2(static_cast<float>(x), static_cast<float>(y)) + 0.5f - center) / cells_per_pixel;
                if (glm::dot(offset, offset) <= radius_pixels * radius_pixels)
                    blend(x, y, circle.color);
            }
        }
    };

    // One row per line whatever the font size; big text is bold. The
    // position is the text's top, so it lands on the row of its middle.
    auto draw_text = [&](ecs::entity entity, ecs::GlobalTransform const& global, Placed const& at) {
        components2d::Text const& text = *sys_con.get<components2d::Text>(entity);
        float const size = text.size * global.get_scale().y * at.scale;
        glm::vec2 const anchor = at.cells;
        int row = static_cast<int>(anchor.y + size * 0.5f * cells_per_pixel.y);
        std::wstring const content = decode_utf8(text.content);
        for (std::size_t start = 0; start <= content.size(); ++row) {
            std::size_t end = content.find(L'\n', start);
            if (end == std::wstring::npos)
                end = content.size();
            auto const length = static_cast<int>(end - start);
            int col = static_cast<int>(anchor.x);
            if (text.align == components2d::Text::Align::Center)
                col -= length / 2;
            else if (text.align == components2d::Text::Align::Right)
                col -= length;
            if (row >= 0 && row < rows) {
                for (int k = 0; k < length; ++k) {
                    int const x = col + k;
                    if (x < 0 || x >= cols)
                        continue;
                    Cell& cell = _cells[cell_index(x, row)];
                    cell.glyph = content[start + static_cast<std::size_t>(k)];
                    cell.fg = rgb(text.color);
                    cell.bold = size >= 30.0f;
                }
            }
            start = end + 1;
        }
    };

    _drawn_2d.clear();
    collect_2d<components2d::Rect>(sys_con, Drawn2D::Kind::Rect, _drawn_2d);
    collect_2d<components2d::Circle>(sys_con, Drawn2D::Kind::Circle, _drawn_2d);
    collect_2d<components2d::Text>(sys_con, Drawn2D::Kind::Text, _drawn_2d);
    sort_2d(_drawn_2d);
    for (Drawn2D const& drawn : _drawn_2d) {
        auto &global = sys_con.get<ecs::GlobalTransform>(drawn.entity);
        if (!is_visible(drawn.entity) || !global)
            continue;
        auto const at = place(drawn.entity, *global);
        if (!at)
            continue;
        switch (drawn.kind) {
            case Drawn2D::Kind::Sprite: break; // not drawn here
            case Drawn2D::Kind::Rect: draw_rect(drawn.entity, *global, *at); break;
            case Drawn2D::Kind::Circle: draw_circle(drawn.entity, *global, *at); break;
            case Drawn2D::Kind::Text: draw_text(drawn.entity, *global, *at); break;
        }
    }

    _terminal.present(_cells);

    // Handed over, not copied: the resource gets this frame's, and
    // _occluders last frame's storage, refilled next frame.
    if (auto occluders = sys_con.resource<SceneOccluders>(); occluders.is_valid())
        std::swap(*occluders.operator->().operator->(), _occluders);

    Clock::time_point const now = Clock::now();
    if (_next_frame < now)
        _next_frame = now;
    else
        std::this_thread::sleep_until(_next_frame);
    _next_frame += kFrameTime;
}

}
