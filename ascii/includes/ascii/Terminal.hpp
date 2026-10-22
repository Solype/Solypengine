#pragma once

#include <glm/glm.hpp>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

typedef struct screen SCREEN;

namespace renderer {

// One character cell of the terminal, as the render system leaves it:
// what to print, in which colors (0..1 RGB, printed as is on a 24-bit
// terminal, quantized to the 256-color palette otherwise).
struct Cell {
    wchar_t glyph = L' ';
    glm::vec3 fg{ 1.0f };
    glm::vec3 bg{ 0.0f };
    bool bold = false;
};

// The terminal as a display: owns the ncurses screen from open() to
// close(), prints whole frames of Cells, and hands raw key/mouse input to
// AsciiInputSystem. Every call happens on the main thread (Startup, Input,
// Graphics and Shutdown systems).
//
// On Windows there is no ncurses: the console itself (Windows 10 1809 or
// later, Windows Terminal or conhost), always in 24-bit colors, its input
// read by AsciiInputSystem straight from console_input().
class Terminal {
public:
    ~Terminal();

    // Takes the terminal over (alternate screen, no echo, mouse
    // reporting). stdout is redirected to kLogPath until close(): anything
    // the engine or the game prints (the Debug profiler table...) would
    // otherwise scribble over the picture.
    void open();
    // Gives the terminal back as it was. Safe to call twice.
    void close();
    bool is_open() const { return _tty != nullptr; }

    int cols() const;
    int rows() const;

    // Prints `cells` (cols() * rows() of them, row by row) and shows them.
    // On a 24-bit terminal (COLORTERM=truecolor or 24bit), the escape
    // sequences are written directly, only for the cells that changed:
    // ncurses only knows 256 colors there, and is left with the input.
    void present(std::vector<Cell> const& cells);

    // Ctrl+C since open(): the terminal is in cbreak mode, so it still
    // raises SIGINT, caught to stop the engine cleanly (Shutdown systems
    // run and give the terminal back). A second one kills as usual.
    static bool interrupted();

    static constexpr char const *kLogPath = "./renderers/ascii.log";

#ifdef _WIN32
    // The console's input HANDLE, for ReadConsoleInputW.
    void *console_input() const { return _input; }
#endif

private:
    // A cell as last printed on a 24-bit terminal.
    struct Shown {
        wchar_t glyph;
        std::uint8_t fg[3];
        std::uint8_t bg[3];
        bool bold;
        bool operator==(Shown const&) const = default;
    };

    void present_truecolor(std::vector<Cell> const& cells, int width, int height);

    SCREEN *_screen = nullptr;
    std::FILE *_tty = nullptr;
    bool _colors = false;
    bool _truecolor = false;
    std::vector<Shown> _shown;
    int _shown_cols = 0;
    int _shown_rows = 0;
    std::string _out;
#ifdef _WIN32
    // What open() changed, put back by close().
    void *_input = nullptr;
    unsigned long _input_mode = 0;
    unsigned long _output_mode = 0;
    unsigned _output_code_page = 0;
    int _stdout_copy = -1;
#endif
};

}
