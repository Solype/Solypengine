#include "editor/ImGuiBridge.hpp"
#include <algorithm>
#include <cfloat>
#include <imgui.h>

namespace editor {

namespace {

ImGuiKey to_imgui(input::KeyCode key)
{
    using input::KeyCode;

    // Ranges both enums list in the same order.
    auto in_range = [key](KeyCode first, KeyCode last) { return key >= first && key <= last; };
    auto from = [key](KeyCode first, ImGuiKey imgui_first) {
        return static_cast<ImGuiKey>(imgui_first + (static_cast<int>(key) - static_cast<int>(first)));
    };
    if (in_range(KeyCode::A, KeyCode::Z))
        return from(KeyCode::A, ImGuiKey_A);
    if (in_range(KeyCode::Num0, KeyCode::Num9))
        return from(KeyCode::Num0, ImGuiKey_0);
    if (in_range(KeyCode::F1, KeyCode::F12))
        return from(KeyCode::F1, ImGuiKey_F1);
    if (in_range(KeyCode::Kp0, KeyCode::Kp9))
        return from(KeyCode::Kp0, ImGuiKey_Keypad0);

    switch (key) {
        case KeyCode::Up: return ImGuiKey_UpArrow;
        case KeyCode::Down: return ImGuiKey_DownArrow;
        case KeyCode::Left: return ImGuiKey_LeftArrow;
        case KeyCode::Right: return ImGuiKey_RightArrow;
        case KeyCode::Space: return ImGuiKey_Space;
        case KeyCode::Enter: return ImGuiKey_Enter;
        case KeyCode::Escape: return ImGuiKey_Escape;
        case KeyCode::Tab: return ImGuiKey_Tab;
        case KeyCode::LeftShift: return ImGuiKey_LeftShift;
        case KeyCode::RightShift: return ImGuiKey_RightShift;
        case KeyCode::LeftControl: return ImGuiKey_LeftCtrl;
        case KeyCode::RightControl: return ImGuiKey_RightCtrl;
        case KeyCode::LeftAlt: return ImGuiKey_LeftAlt;
        case KeyCode::RightAlt: return ImGuiKey_RightAlt;
        case KeyCode::Backspace: return ImGuiKey_Backspace;
        case KeyCode::Delete: return ImGuiKey_Delete;
        case KeyCode::Insert: return ImGuiKey_Insert;
        case KeyCode::CapsLock: return ImGuiKey_CapsLock;
        case KeyCode::Home: return ImGuiKey_Home;
        case KeyCode::End: return ImGuiKey_End;
        case KeyCode::PageUp: return ImGuiKey_PageUp;
        case KeyCode::PageDown: return ImGuiKey_PageDown;
        case KeyCode::KpDecimal: return ImGuiKey_KeypadDecimal;
        case KeyCode::KpDivide: return ImGuiKey_KeypadDivide;
        case KeyCode::KpMultiply: return ImGuiKey_KeypadMultiply;
        case KeyCode::KpSubtract: return ImGuiKey_KeypadSubtract;
        case KeyCode::KpAdd: return ImGuiKey_KeypadAdd;
        case KeyCode::KpEnter: return ImGuiKey_KeypadEnter;
        case KeyCode::Minus: return ImGuiKey_Minus;
        case KeyCode::Equal: return ImGuiKey_Equal;
        case KeyCode::LeftBracket: return ImGuiKey_LeftBracket;
        case KeyCode::RightBracket: return ImGuiKey_RightBracket;
        case KeyCode::Backslash: return ImGuiKey_Backslash;
        case KeyCode::Semicolon: return ImGuiKey_Semicolon;
        case KeyCode::Apostrophe: return ImGuiKey_Apostrophe;
        case KeyCode::Comma: return ImGuiKey_Comma;
        case KeyCode::Period: return ImGuiKey_Period;
        case KeyCode::Slash: return ImGuiKey_Slash;
        case KeyCode::Grave: return ImGuiKey_GraveAccent;
        case KeyCode::Pause: return ImGuiKey_Pause;
        default: return ImGuiKey_None;
    }
}

// ImGui only knows these five; -1 for the others.
int to_imgui(input::MouseButton button)
{
    switch (button) {
        case input::MouseButton::Left: return 0;
        case input::MouseButton::Right: return 1;
        case input::MouseButton::Middle: return 2;
        case input::MouseButton::Side: return 3;
        case input::MouseButton::Extra: return 4;
        default: return -1;
    }
}

// Shortcuts (Ctrl+A...) look at these, not at the left and right keys.
void send_modifier(ImGuiIO& io, input::KeyCode key, bool pressed)
{
    switch (key) {
        case input::KeyCode::LeftControl:
        case input::KeyCode::RightControl: io.AddKeyEvent(ImGuiMod_Ctrl, pressed); break;
        case input::KeyCode::LeftShift:
        case input::KeyCode::RightShift: io.AddKeyEvent(ImGuiMod_Shift, pressed); break;
        case input::KeyCode::LeftAlt:
        case input::KeyCode::RightAlt: io.AddKeyEvent(ImGuiMod_Alt, pressed); break;
        default: break;
    }
}

}

ImGuiBridge::ImGuiBridge()
{
    IMGUI_CHECKVERSION();
    _context = ImGui::CreateContext();
    ImGui::SetCurrentContext(_context);

    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset;
    io.BackendPlatformName = "solypengine";
    io.BackendRendererName = "renderer::UiOverlay";
    io.IniFilename = "editor.ini";

    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    // Unreal's look: near-black around, dark grey panels, blue for what is
    // selected.
    style.WindowRounding = 0.0f;
    style.FrameRounding = 3.0f;
    style.TabRounding = 3.0f;
    style.WindowBorderSize = 0.0f;
    auto const grey = [](float level, float alpha = 1.0f) { return ImVec4(level, level, level, alpha); };
    ImVec4 const blue{ 0.0f, 0.44f, 0.88f, 1.0f };
    ImVec4 *colors = style.Colors;
    colors[ImGuiCol_Text] = grey(0.82f);
    colors[ImGuiCol_WindowBg] = grey(0.14f, 0.97f);
    colors[ImGuiCol_PopupBg] = grey(0.12f, 0.98f);
    colors[ImGuiCol_MenuBarBg] = grey(0.08f);
    colors[ImGuiCol_TitleBg] = grey(0.08f);
    colors[ImGuiCol_TitleBgActive] = grey(0.08f);
    colors[ImGuiCol_Border] = grey(0.06f);
    colors[ImGuiCol_Separator] = grey(0.28f);
    colors[ImGuiCol_FrameBg] = grey(0.06f);
    colors[ImGuiCol_FrameBgHovered] = grey(0.10f);
    colors[ImGuiCol_FrameBgActive] = grey(0.12f);
    colors[ImGuiCol_Button] = grey(0.22f);
    colors[ImGuiCol_ButtonHovered] = grey(0.34f);
    colors[ImGuiCol_ButtonActive] = blue;
    colors[ImGuiCol_Header] = ImVec4(blue.x, blue.y, blue.z, 0.55f);
    colors[ImGuiCol_HeaderHovered] = grey(0.28f);
    colors[ImGuiCol_HeaderActive] = blue;
    colors[ImGuiCol_CheckMark] = blue;
    colors[ImGuiCol_SliderGrab] = blue;
    colors[ImGuiCol_Tab] = grey(0.08f);
    colors[ImGuiCol_TabHovered] = grey(0.24f);
    colors[ImGuiCol_TabSelected] = grey(0.14f);
    colors[ImGuiCol_TabDimmed] = grey(0.08f);
    colors[ImGuiCol_TabDimmedSelected] = grey(0.14f);
    colors[ImGuiCol_TabSelectedOverline] = blue;
}

ImGuiBridge::~ImGuiBridge()
{
    ImGui::DestroyContext(_context);
}

void ImGuiBridge::begin_frame(renderer::UiOverlay const& overlay, float dt, bool with_input, bool cursor_locked)
{
    ImGui::SetCurrentContext(_context);
    ImGuiIO& io = ImGui::GetIO();
    // A minimized window has no size, and ImGui wants time to pass.
    io.DisplaySize = { std::max(overlay.display_size.x, 1.0f), std::max(overlay.display_size.y, 1.0f) };
    io.DeltaTime = std::max(dt, 1.0e-5f);

    if (with_input) {
        auto const& input = overlay.input;
        if (!cursor_locked)
            io.AddMousePosEvent(input.cursor.x, input.cursor.y);
        for (auto const& event : input.buttons)
            if (int const button = to_imgui(event.button); button >= 0)
                io.AddMouseButtonEvent(button, event.pressed);
        if (input.wheel != 0.0f)
            io.AddMouseWheelEvent(0.0f, input.wheel);
        for (auto const& event : input.keys) {
            send_modifier(io, event.key, event.pressed);
            if (ImGuiKey const key = to_imgui(event.key); key != ImGuiKey_None)
                io.AddKeyEvent(key, event.pressed);
        }
        for (char32_t const codepoint : input.text)
            io.AddInputCharacter(static_cast<unsigned int>(codepoint));
    } else {
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    }

    // Builds the atlas NewFrame needs, the first time.
    unsigned char *pixels = nullptr;
    int width = 0;
    int height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    ImGui::NewFrame();
}

void ImGuiBridge::end_frame(renderer::UiOverlay& overlay)
{
    ImGui::Render();

    if (!_atlas_sent) {
        unsigned char *pixels = nullptr;
        int width = 0;
        int height = 0;
        ImGui::GetIO().Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
        overlay.atlas.pixels.assign(pixels, pixels + static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
        overlay.atlas.width = width;
        overlay.atlas.height = height;
        ++overlay.atlas.version;
        _atlas_sent = true;
    }

    overlay.clear_draws();
    ImDrawData const *data = ImGui::GetDrawData();
    overlay.vertices.reserve(static_cast<std::size_t>(data->TotalVtxCount));
    overlay.indices.reserve(static_cast<std::size_t>(data->TotalIdxCount));
    for (ImDrawList const *list : data->CmdLists) {
        auto const first_vertex = static_cast<std::uint32_t>(overlay.vertices.size());
        for (ImDrawVert const& v : list->VtxBuffer)
            overlay.vertices.push_back({ { v.pos.x, v.pos.y }, { v.uv.x, v.uv.y }, v.col });
        for (ImDrawCmd const& command : list->CmdBuffer) {
            // Callbacks are the only other kind, and nothing here adds any.
            if (command.UserCallback || command.ElemCount == 0)
                continue;
            overlay.draws.push_back({
                .clip = { command.ClipRect.x, command.ClipRect.y, command.ClipRect.z, command.ClipRect.w },
                .first_index = static_cast<std::uint32_t>(overlay.indices.size()),
                .index_count = command.ElemCount,
            });
            for (unsigned int i = 0; i < command.ElemCount; ++i)
                overlay.indices.push_back(first_vertex + command.VtxOffset
                    + list->IdxBuffer[static_cast<int>(command.IdxOffset + i)]);
        }
    }
}

void ImGuiBridge::release_input()
{
    ImGui::SetCurrentContext(_context);
    ImGuiIO& io = ImGui::GetIO();
    io.ClearEventsQueue();
    io.ClearInputKeys();
    io.ClearInputMouse();
}

}
