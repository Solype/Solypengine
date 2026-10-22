#include "ascii/Terminal.hpp"
#include <algorithm>
#include <clocale>
#include <csignal>
#include <cstdlib>
#include <string_view>
#include <fcntl.h>
#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
    #include <io.h>
    #include <sys/stat.h>
#else
    #include <curses.h>
    #include <unistd.h>
#endif

namespace renderer {

namespace {

volatile std::sig_atomic_t g_interrupted = 0;

extern "C" void on_interrupt(int)
{
    g_interrupted = 1;
    std::signal(SIGINT, SIG_DFL);
}

#ifdef _WIN32

// The console screen buffer's visible part.
SMALL_RECT console_window(std::FILE *tty)
{
    CONSOLE_SCREEN_BUFFER_INFO info;
    HANDLE const output = reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(tty)));
    if (!GetConsoleScreenBufferInfo(output, &info))
        return { 0, 0, -1, -1 };
    return info.srWindow;
}

#else

// Mouse motion with no button held (xterm's "any event" tracking):
// ncurses only asks for motion while a button is down.
constexpr char const *kTrackAllMotion = "\033[?1003h";
constexpr char const *kStopTrackingMotion = "\033[?1003l";

// Nearest entry of the xterm 256-color palette: the 6x6x6 color cube
// (16..231) or the 24-step gray ramp (232..255), whichever is closer.
int to_xterm256(glm::vec3 color)
{
    glm::vec3 const c = glm::clamp(color, 0.0f, 1.0f) * 255.0f;
    auto level = [](float v) { return v < 48.0f ? 0 : v < 115.0f ? 1 : static_cast<int>((v - 35.0f) / 40.0f); };
    auto level_value = [](int l) { return l == 0 ? 0.0f : 55.0f + 40.0f * static_cast<float>(l); };

    int const r = level(c.r);
    int const g = level(c.g);
    int const b = level(c.b);
    glm::vec3 const cube{ level_value(r), level_value(g), level_value(b) };

    float const average = (c.r + c.g + c.b) / 3.0f;
    int const gray = std::clamp(static_cast<int>((average - 8.0f) / 10.0f + 0.5f), 0, 23);
    float const gray_value = 8.0f + 10.0f * static_cast<float>(gray);

    glm::vec3 const to_cube = c - cube;
    glm::vec3 const to_gray = c - glm::vec3(gray_value);
    if (glm::dot(to_cube, to_cube) <= glm::dot(to_gray, to_gray))
        return 16 + 36 * r + 6 * g + b;
    return 232 + gray;
}

#endif

}

Terminal::~Terminal()
{
    close();
}

#ifdef _WIN32

void Terminal::open()
{
    if (_tty)
        return;

    // The screen is the console itself, whatever stdout is: frames go to
    // CONOUT$, which takes escape sequences and UTF-8 once told to.
    HANDLE const output = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    HANDLE const input = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    DWORD output_mode = 0;
    DWORD input_mode = 0;
    // mintty (MSYS2, Git Bash) gives pipes, not a console.
    bool const console = _isatty(_fileno(stdout))
        && output != INVALID_HANDLE_VALUE && input != INVALID_HANDLE_VALUE
        && GetConsoleMode(output, &output_mode) && GetConsoleMode(input, &input_mode)
        && SetConsoleMode(output, output_mode | ENABLE_PROCESSED_OUTPUT
            | ENABLE_VIRTUAL_TERMINAL_PROCESSING | DISABLE_NEWLINE_AUTO_RETURN);
    int const fd = console ? _open_osfhandle(reinterpret_cast<intptr_t>(output), _O_BINARY) : -1;
    _tty = fd >= 0 ? _fdopen(fd, "wb") : nullptr;
    if (!_tty) {
        std::fprintf(stderr, "Fatal: the ASCII renderer needs a Windows 10 console "
            "(Windows Terminal, cmd or PowerShell, not mintty).\n");
        std::exit(1);
    }
    _input = input;
    _input_mode = input_mode;
    _output_mode = output_mode;
    _output_code_page = GetConsoleOutputCP();
    SetConsoleOutputCP(CP_UTF8);
    // Raw input: no line editing or echo, mouse (QuickEdit would keep it
    // for text selection) and resize events. Ctrl+C still raises SIGINT.
    SetConsoleMode(input, ENABLE_EXTENDED_FLAGS | ENABLE_PROCESSED_INPUT | ENABLE_MOUSE_INPUT | ENABLE_WINDOW_INPUT);

    std::fflush(stdout);
    _stdout_copy = _dup(_fileno(stdout));
    if (int const log = _open(kLogPath, _O_WRONLY | _O_CREAT | _O_TRUNC, _S_IREAD | _S_IWRITE); log >= 0) {
        _dup2(log, _fileno(stdout));
        _close(log);
    }

    // The alternate screen, cleared, with no cursor.
    std::fputs("\033[?1049h\033[2J\033[?25l", _tty);
    std::fflush(_tty);
    _truecolor = true;
    _shown_cols = _shown_rows = 0;

    std::signal(SIGINT, on_interrupt);
}

void Terminal::close()
{
    if (!_tty)
        return;

    std::fputs("\033[0m\033[?25h\033[?1049l", _tty);
    std::fflush(_tty);
    SetConsoleMode(reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(_tty))), _output_mode);
    SetConsoleOutputCP(_output_code_page);
    SetConsoleMode(_input, _input_mode);
    CloseHandle(_input);
    _input = nullptr;
    std::fclose(_tty);
    _tty = nullptr;

    std::fflush(stdout);
    if (_stdout_copy >= 0) {
        _dup2(_stdout_copy, _fileno(stdout));
        _close(_stdout_copy);
        _stdout_copy = -1;
    }
    std::signal(SIGINT, SIG_DFL);
}

int Terminal::cols() const
{
    if (!_tty)
        return 0;
    SMALL_RECT const window = console_window(_tty);
    return window.Right - window.Left + 1;
}

int Terminal::rows() const
{
    if (!_tty)
        return 0;
    SMALL_RECT const window = console_window(_tty);
    return window.Bottom - window.Top + 1;
}

#else

void Terminal::open()
{
    if (_screen)
        return;

    // UTF-8 text (the HUD's accents) needs the locale's encoding.
    std::setlocale(LC_ALL, "");

    // The screen keeps the real terminal; stdout itself goes to the log.
    std::fflush(stdout);
    int const tty_fd = dup(STDOUT_FILENO);
    _tty = tty_fd >= 0 ? fdopen(tty_fd, "w") : nullptr;
    _screen = _tty ? newterm(nullptr, _tty, stdin) : nullptr;
    if (!_screen) {
        std::fprintf(stderr, "Fatal: the ASCII renderer needs a terminal (is TERM set?).\n");
        std::exit(1);
    }
    if (int const log = ::open(kLogPath, O_WRONLY | O_CREAT | O_TRUNC, 0644); log >= 0) {
        dup2(log, STDOUT_FILENO);
        ::close(log);
    }

    set_term(_screen);
    cbreak();
    noecho();
    nonl();
    nodelay(stdscr, TRUE);
    keypad(stdscr, TRUE);
    curs_set(0);
    set_escdelay(25);

    // shortcut: below 256 colors, everything is printed in the terminal's
    // default colors; map onto the 8/16 basic ones if that ever matters.
    // COLORS is only known once start_color() has run.
    if (has_colors())
        start_color();
    _colors = has_colors() && COLORS >= 256;
    std::string_view const colorterm = std::getenv("COLORTERM") ? std::getenv("COLORTERM") : "";
    _truecolor = colorterm == "truecolor" || colorterm == "24bit";
    _shown_cols = _shown_rows = 0;
    // The alternate screen, cleared. From then on in 24-bit mode, ncurses
    // never draws again: get_wch() only refreshes a window it saw change.
    refresh();

    mousemask(ALL_MOUSE_EVENTS | REPORT_MOUSE_POSITION, nullptr);
    mouseinterval(0);
    std::fputs(kTrackAllMotion, _tty);
    std::fflush(_tty);

    std::signal(SIGINT, on_interrupt);
}

void Terminal::close()
{
    if (!_screen)
        return;

    std::fputs(kStopTrackingMotion, _tty);
    std::fflush(_tty);
    endwin();
    delscreen(_screen);
    _screen = nullptr;

    std::fflush(stdout);
    dup2(fileno(_tty), STDOUT_FILENO);
    std::fclose(_tty);
    _tty = nullptr;
    std::signal(SIGINT, SIG_DFL);
}

int Terminal::cols() const
{
    return _screen ? COLS : 0;
}

int Terminal::rows() const
{
    return _screen ? LINES : 0;
}

#endif

void Terminal::present(std::vector<Cell> const& cells)
{
    if (!is_open())
        return;

    int const width = cols();
    int const height = rows();
    if (cells.size() < static_cast<std::size_t>(width) * static_cast<std::size_t>(height))
        return;
    if (_truecolor) {
        present_truecolor(cells, width, height);
        return;
    }

#ifndef _WIN32
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            Cell const& cell = cells[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)];
            wchar_t const glyph[2] = { cell.glyph, L'\0' };
            // Pairs are allocated on the fly and recycled least recently
            // allocated first, out of the 65536 a 256-color terminal has.
            int pair = _colors ? alloc_pair(to_xterm256(cell.fg), to_xterm256(cell.bg)) : 0;
            if (pair < 0)
                pair = 0;
            cchar_t out;
            setcchar(&out, glyph, cell.bold ? A_BOLD : A_NORMAL, 0, &pair);
            // The bottom-right cell reports ERR (the cursor can't move past
            // it) but is drawn all the same.
            mvadd_wch(y, x, &out);
        }
    }
    refresh();
#endif
}

void Terminal::present_truecolor(std::vector<Cell> const& cells, int width, int height)
{
    _out.clear();
    // A new size (ncurses has cleared the screen on resize): everything.
    bool const full = width != _shown_cols || height != _shown_rows;
    if (full) {
        _shown.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), Shown{});
        _shown_cols = width;
        _shown_rows = height;
        _out += "\033[0m\033[2J";
    }

    // Every byte counts: the terminal has to parse a frame before the next
    // one can be written (a pty only buffers a few KB), so a heavy frame is
    // input lag. Colors are rounded to 6 bits a channel, so a cell whose
    // light barely changed isn't sent again and neighbors share escape
    // codes more often; a space has no text color or weight to send.
    auto byte = [](float v) {
        return static_cast<std::uint8_t>(static_cast<unsigned>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f) & ~3u);
    };
    auto number = [this](unsigned value) { _out += std::to_string(value); };
    int cursor_x = -1;
    int cursor_y = -1;
    // What the terminal currently uses: plain weight after the previous
    // frame's reset, colors unknown.
    Shown style{};
    bool have_fg = false;
    bool have_bg = false;

    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            std::size_t const i = static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
            Cell const& cell = cells[i];
            bool const blank = cell.glyph == L' ';
            Shown const shown = blank
                ? Shown{ L' ', {}, { byte(cell.bg.r), byte(cell.bg.g), byte(cell.bg.b) }, false }
                : Shown{ cell.glyph, { byte(cell.fg.r), byte(cell.fg.g), byte(cell.fg.b) },
                    { byte(cell.bg.r), byte(cell.bg.g), byte(cell.bg.b) }, cell.bold };
            if (!full && shown == _shown[i])
                continue;
            _shown[i] = shown;

            if (x != cursor_x || y != cursor_y) {
                _out += "\033[";
                number(static_cast<unsigned>(y + 1));
                _out += ';';
                number(static_cast<unsigned>(x + 1));
                _out += 'H';
            }
            bool const fg_ok = blank || (have_fg && std::equal(shown.fg, shown.fg + 3, style.fg));
            bool const bg_ok = have_bg && std::equal(shown.bg, shown.bg + 3, style.bg);
            bool const bold_ok = blank || shown.bold == style.bold;
            if (!fg_ok || !bg_ok || !bold_ok) {
                _out += "\033[";
                bool first = true;
                auto separate = [&] { if (!first) _out += ';'; first = false; };
                if (!bold_ok) {
                    separate();
                    _out += shown.bold ? "1" : "22";
                    style.bold = shown.bold;
                }
                if (!fg_ok) {
                    separate();
                    _out += "38;2";
                    for (std::uint8_t c : shown.fg) { _out += ';'; number(c); }
                    std::copy(shown.fg, shown.fg + 3, style.fg);
                    have_fg = true;
                }
                if (!bg_ok) {
                    separate();
                    _out += "48;2";
                    for (std::uint8_t c : shown.bg) { _out += ';'; number(c); }
                    std::copy(shown.bg, shown.bg + 3, style.bg);
                    have_bg = true;
                }
                _out += 'm';
            }

            // UTF-8.
            auto const code = static_cast<std::uint32_t>(cell.glyph);
            if (code < 0x80) {
                _out += static_cast<char>(code);
            } else if (code < 0x800) {
                _out += static_cast<char>(0xC0 | (code >> 6));
                _out += static_cast<char>(0x80 | (code & 0x3F));
            } else if (code < 0x10000) {
                _out += static_cast<char>(0xE0 | (code >> 12));
                _out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
                _out += static_cast<char>(0x80 | (code & 0x3F));
            } else {
                _out += static_cast<char>(0xF0 | (code >> 18));
                _out += static_cast<char>(0x80 | ((code >> 12) & 0x3F));
                _out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
                _out += static_cast<char>(0x80 | (code & 0x3F));
            }
            cursor_x = x + 1;
            cursor_y = y;
        }
    }
    if (_out.empty())
        return;
    _out += "\033[0m";
    std::fwrite(_out.data(), 1, _out.size(), _tty);
    std::fflush(_tty);
}

bool Terminal::interrupted()
{
    return g_interrupted != 0;
}

}
