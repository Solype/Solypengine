#include "Decor.hpp"
#include <algorithm>
#include <optional>
#include <random>

namespace tactical {

namespace {

using enum Look;

constexpr float kWallHeight = static_cast<float>(kStorey - 1) * kBlock;

// One piece: x to its right, y from its back to its front, z up, from its
// corner, in units. What is outside its blocks isn't shown.
struct Dresser {
    std::vector<Detail>& details;
    glm::vec2 size;
    glm::ivec2 corner;
    int turn;
    // Not the plan's: what is only seen doesn't change the building.
    std::mt19937 random;

    float pick(float low, float high) { return low + (high - low) * static_cast<float>(random() % 1001u) / 1000.0f; }
    int below(int count) { return static_cast<int>(random() % static_cast<std::uint32_t>(count)); }
    Look one_of(std::initializer_list<Look> looks) { return looks.begin()[below(static_cast<int>(looks.size()))]; }

    glm::vec3 place(glm::vec3 at) const
    {
        glm::vec2 in(at);
        switch (turn) {
            case 0: break;
            case 1: in = { at.y, size.x - at.x }; break;
            case 2: in = { size.x - at.x, size.y - at.y }; break;
            default: in = { size.y - at.y, at.x }; break;
        }
        return { glm::vec2(corner) * kBlock + in, at.z };
    }
    // From a corner of it, how large.
    void box(glm::vec3 low, glm::vec3 extent, Look look)
    {
        glm::vec3 const a = place(low);
        glm::vec3 const b = place(low + extent);
        details.push_back({ glm::min(a, b), glm::max(a, b), look });
    }
    // Something put on it: there as long as the block at `holder` is.
    void on(glm::vec3 low, glm::vec3 extent, Look look, glm::vec3 holder)
    {
        box(low, extent, look);
        details.back().held = glm::ivec3(glm::floor(place(holder) / kBlock));
        details.back().whole = true;
    }
    // Held by what is right under its middle.
    void top(glm::vec3 low, glm::vec3 extent, Look look) { on(low, extent, look, low + glm::vec3(extent.x, extent.y, -2.0f) * glm::vec3(0.5f, 0.5f, 1.0f)); }

    // In 50 x 50, 100 high; its back at the high y, or at 0.
    void chair(float x, float y, bool back_at_zero, Look look)
    {
        auto const part = [&](glm::vec3 low, glm::vec3 extent, Look of) {
            box({ x + low.x, back_at_zero ? y + 50.0f - low.y - extent.y : y + low.y, low.z }, extent, of);
        };
        part({ 6, 22, 4 }, { 38, 5, 4 }, Dark);
        part({ 22, 5, 4 }, { 5, 38, 4 }, Dark);
        for (glm::vec2 const wheel : { glm::vec2{ 5, 22 }, glm::vec2{ 40, 22 }, glm::vec2{ 22, 3 }, glm::vec2{ 22, 40 } })
            part({ wheel, 0 }, { 5, 5, 4 }, Black);
        part({ 22, 22, 8 }, { 5, 5, 32 }, Chrome);
        part({ 3, 2, 40 }, { 44, 44, 9 }, look);
        part({ 21, 44, 42 }, { 8, 4, 26 }, Dark);
        part({ 5, 40, 56 }, { 40, 6, 42 }, look);
    }
    // On a desk 75 high, in 50 x 25 x 25: `y` its back, the one who looks at
    // it on the high side, or the low one.
    void monitor(float x, float y, bool faces_zero)
    {
        auto const part = [&](glm::vec3 low, glm::vec3 extent, Look of) {
            box({ x + low.x, faces_zero ? y + 25.0f - low.y - extent.y : y + low.y, 75.0f + low.z }, extent, of);
        };
        part({ 14, 4, 0 }, { 22, 14, 1.2f }, Dark);
        part({ 22, 7, 0 }, { 6, 3, 8 }, Dark);
        part({ 1, 10, 3 }, { 48, 3, 22 }, Black);
        part({ 2.5f, 13, 4.5f }, { 45, 0.6f, 19 }, Screen);
        part({ 5, 13.6f, 19 }, { 20, 0.3f, 2 }, Paper);
        for (int line = 0; line < 3; ++line)
            part({ 5, 13.6f, 8.0f + 3.4f * static_cast<float>(line) }, { pick(12, 38), 0.3f, 1.3f }, Paper);
    }
    // Between the monitor and whoever is at it, from `y` on, 75 high.
    void desk_things(float x, float y, float way)
    {
        auto const thing = [&](float dx, float dy, glm::vec3 extent, Look of) {
            top({ x + dx, way > 0.0f ? y + dy : y - dy - extent.y, 75.0f }, extent, of);
        };
        thing(54, 14, { 42, 13, 1.8f }, Dark);
        thing(101, 16, { 6, 10, 2.6f }, Black);
        thing(pick(12, 18), pick(8, 14), { 21, 29, pick(0.6f, 5) }, Paper);
        if (below(2) == 0)
            thing(pick(114, 120), pick(6, 20), { 8, 8, 10 }, one_of({ White, Red, Teal, Orange }));
        if (below(2) == 0)
            thing(pick(112, 118), pick(30, 36), { 24, 6, 5 }, one_of({ BookRed, BookBlue, BookGreen }));
    }
    // Books or files between two uprights, on a board at `z`.
    void books(float x, float to, float y, float depth, float z, float height)
    {
        while (x < to - 4.0f) {
            float const width = std::min(pick(4, 13), to - x);
            if (below(7) != 0) {
                float const tall = height * pick(0.68f, 0.94f);
                box({ x, y, z }, { width - 0.5f, depth * pick(0.75f, 0.95f), tall }, one_of({ BookRed, BookBlue, BookGreen, BookYellow, BookCream, BookBrown }));
            }
            x += width;
        }
    }
    void plant(float x, float y, float z)
    {
        top({ x, y, z }, { 16, 16, 14 }, one_of({ Clay, White }));
        glm::vec3 const holder{ x + 8, y + 8, z - 2.0f };
        for (int i = 0; i < 7; ++i) {
            glm::vec3 const extent{ pick(5, 14), pick(5, 14), pick(8, 20) };
            on({ x + 8 - extent.x * 0.5f + pick(-7, 7), y + 8 - extent.y * 0.5f + pick(-6, 6), z + 12 + pick(0, 14) }, extent, Leaf, holder);
        }
    }

    void draw(Piece piece);
};

void Dresser::draw(Piece piece)
{
    float const w = size.x;
    float const d = size.y;
    switch (piece) {
        case Piece::None: return;
        case Piece::Desk:
            box({ 0, 0, 70 }, { 150, 75, 5 }, Oak);
            box({ 2, 3, 0 }, { 5, 69, 70 }, White);
            box({ 126, 3, 0 }, { 22, 67, 70 }, White);
            for (int i = 0; i < 3; ++i) {
                box({ 127, 70, 3.0f + 22.0f * static_cast<float>(i) }, { 20, 2, 20 }, Grey);
                box({ 132, 72, 14.0f + 22.0f * static_cast<float>(i) }, { 10, 1.5f, 2 }, Chrome);
            }
            box({ 7, 4, 52 }, { 119, 2, 18 }, White);
            monitor(50, 0, false);
            desk_things(0, 25, 1.0f);
            chair(50, 100, false, one_of({ Charcoal, Blue }));
            return;
        case Piece::TwinDesk:
            box({ 1, 134, 6 }, { 148, 7, 114 }, Blue);
            box({ 0, 132, 120 }, { 150, 11, 4 }, Steel);
            box({ 0, 126, 0 }, { 6, 23, 6 }, Steel);
            box({ 144, 126, 0 }, { 6, 23, 6 }, Steel);
            for (float const y : { 50.0f, 150.0f }) {
                box({ 0, y, 70 }, { 150, 75, 5 }, Oak);
                for (float const x : { 2.0f, 143.0f }) {
                    box({ x, y + 4, 0 }, { 5, 5, 70 }, Steel);
                    box({ x, y + 66, 0 }, { 5, 5, 70 }, Steel);
                    box({ x, y + 9, 64 }, { 5, 57, 6 }, Steel);
                    box({ x, y + 9, 5 }, { 5, 57, 4 }, Steel);
                    box({ x + 1, y + 9, 22 }, { 3, 57, 42 }, White);
                }
            }
            monitor(50, 100, true);
            monitor(50, 150, false);
            desk_things(0, 100, -1.0f);
            desk_things(0, 175, 1.0f);
            chair(50, 0, true, Charcoal);
            chair(50, 225, false, Charcoal);
            return;
        case Piece::Bookcase: {
            box({ 0, 0, 0 }, { 150, 1.5f, 200 }, Walnut);
            for (float const x : { 0.0f, 73.5f, 147.0f })
                box({ x, 1.5f, 0 }, { 3, 22.5f, 200 }, Walnut);
            for (float const z : { 3.0f, 41.0f, 80.0f, 119.0f, 158.0f, 197.0f })
                box({ 3, 1.5f, z }, { 144, 22, 3 }, Walnut);
            box({ 3, 1.5f, 0 }, { 144, 20, 3 }, Dark);
            for (float const z : { 6.0f, 44.0f, 83.0f, 122.0f, 161.0f })
                for (float const x : { 3.5f, 77.0f })
                    books(x, x + 69.5f, 2, 21, z, 35);
            return;
        }
        case Piece::Cabinet:
            box({ 1, 1, 4 }, { 98, 45, 93 }, Grey);
            box({ 3, 3, 0 }, { 94, 41, 4 }, Black);
            box({ 0, 0, 97 }, { 100, 49, 3 }, Oak);
            for (float const x : { 2.5f, 51.0f })
                for (int i = 0; i < 3; ++i) {
                    float const z = 6.0f + 30.5f * static_cast<float>(i);
                    box({ x, 46, z }, { 46.5f, 2, 28.5f }, White);
                    box({ x + 15, 48, z + 20 }, { 16, 1.8f, 2 }, Chrome);
                }
            if (below(3) == 0)
                plant(pick(6, 70), 16, 100);
            else if (below(2) == 0)
                top({ pick(10, 50), 10, 100 }, { 36, 28, 22 }, Cardboard);
            return;
        case Piece::Locker:
            box({ 0, 0, 5 }, { 100, 46, 170 }, Steel);
            box({ 2, 2, 0 }, { 96, 42, 5 }, Black);
            for (int i = 0; i < 3; ++i) {
                float const x = 1.0f + 33.0f * static_cast<float>(i);
                box({ x, 46, 7 }, { 32, 2, 166 }, Teal);
                for (int k = 0; k < 4; ++k)
                    box({ x + 7, 48, 146.0f + 5.0f * static_cast<float>(k) }, { 18, 0.6f, 1.6f }, Black);
                box({ x + 25, 48, 86 }, { 3, 1.8f, 12 }, Chrome);
                box({ x + 11, 48, 132 }, { 10, 0.6f, 6 }, Paper);
            }
            return;
        case Piece::Bench:
            for (int i = 0; i < 4; ++i)
                box({ 0, 1.0f + 12.4f * static_cast<float>(i), 44 }, { 150, 11, 6 }, Oak);
            // Closed under it, as are its blocks.
            box({ 5, 6, 4 }, { 140, 36, 35 }, Grey);
            for (float const x : { 10.0f, 132.0f }) {
                box({ x, 3, 0 }, { 8, 5, 44 }, Dark);
                box({ x, 42, 0 }, { 8, 5, 44 }, Dark);
                box({ x, 3, 39 }, { 8, 44, 5 }, Dark);
            }
            return;
        case Piece::Board:
            box({ 0, 0, 76 }, { 150, 4, 98 }, Steel);
            box({ 3, 4, 80 }, { 144, 0.8f, 90 }, Porcelain);
            box({ 20, 1, 75 }, { 110, 10, 3 }, Steel);
            for (int i = 0; i < 6; ++i)
                box({ pick(8, 60), 4.8f, 92.0f + 12.0f * static_cast<float>(i) }, { pick(14, 74), 0.3f, 1.5f }, one_of({ BookBlue, Red, Black }));
            box({ 104, 4.8f, 100 }, { 30, 0.3f, 1.5f }, BookGreen);
            box({ 104, 4.8f, 100 }, { 1.5f, 0.3f, 36 }, BookGreen);
            for (int i = 0; i < 4; ++i)
                box({ 109.0f + 6.0f * static_cast<float>(i), 4.8f, 101.5f }, { 4, 0.3f, pick(6, 30) }, Azure);
            return;
        case Piece::Rack: {
            for (float const x : { 2.0f, 193.0f })
                for (float const y : { 1.0f, 44.0f })
                    box({ x, y, 0 }, { 5, 5, 200 }, BookBlue);
            for (float const x : { 2.0f, 193.0f })
                for (float const z : { 30.0f, 90.0f, 150.0f, 190.0f })
                    box({ x + 1, 6, z }, { 3, 38, 4 }, Steel);
            for (float const z : { 66.0f, 141.0f }) {
                box({ 0, 0, z }, { 200, 4, 9 }, Orange);
                box({ 0, 46, z }, { 200, 4, 9 }, Orange);
                box({ 0, 4, z + 4 }, { 200, 42, 4 }, Oak);
            }
            struct { glm::vec3 low, extent; } const boxes[] = { { { 26, 3, 0 }, { 47, 44, 46 } }, { { 102, 3, 75 }, { 23, 43, 24 } },
                { { 126, 5, 75 }, { 22, 40, 20 } }, { { 51, 4, 150 }, { 36, 42, 24 } }, { { 88, 6, 150 }, { 34, 38, 18 } } };
            for (auto const& [low, extent] : boxes) {
                box(low, extent, Cardboard);
                box({ low.x + extent.x * 0.42f, low.y - 0.3f, low.z }, { 5, extent.y + 0.6f, extent.z + 0.3f }, BookCream);
                box({ low.x + 3, low.y + extent.y, low.z + extent.z * 0.5f }, { 8, 0.4f, 6 }, Paper);
            }
            return;
        }
        case Piece::MeetingTable:
            box({ 0, 50, 69 }, { w, 100, 6 }, Walnut);
            box({ 4, 54, 64 }, { w - 8, 92, 5 }, Dark);
            for (float const x : { 28.0f, w - 47.0f }) {
                box({ x, 78, 0 }, { 19, 44, 50 }, Dark);
                box({ x - 3, 75.5f, 0 }, { 25, 49, 3 }, Chrome);
            }
            for (float const x : { 28.0f, w - 47.0f })
                box({ x, 78, 50 }, { 19, 44, 14 }, Dark);
            for (int k = 1; k + 2 <= static_cast<int>(w / kBlock); k += 3) {
                float const x = static_cast<float>(k) * kBlock;
                for (bool const far : { false, true }) {
                    auto const part = [&](glm::vec3 low, glm::vec3 extent, Look of) {
                        box({ x + low.x, far ? d - low.y - extent.y : low.y, low.z }, extent, of);
                    };
                    part({ 4, 6, 42 }, { 42, 19, 6 }, Charcoal);
                    part({ 4, 1, 46 }, { 42, 5, 29 }, Charcoal);
                    for (float const leg : { 5.0f, 41.0f }) {
                        part({ leg, 2, 0 }, { 4, 4, 46 }, Chrome);
                        part({ leg, 20, 0 }, { 4, 4, 42 }, Chrome);
                    }
                    if (below(3) != 0)
                        top({ x + 14, far ? d - 90 : 60, 75 }, { 21, 30, 0.8f }, Paper);
                    if (below(3) == 0)
                        top({ x + 40, far ? d - 78 : 70, 75 }, { 7, 7, 12 }, one_of({ Azure, White }));
                }
            }
            top({ w * 0.5f - 12, 90, 75 }, { 24, 20, 5 }, Black);
            return;
        case Piece::Table:
            box({ 0, 0, 70 }, { 100, 100, 5 }, White);
            box({ 1, 1, 66 }, { 98, 98, 4 }, Oak);
            box({ 28, 28, 0 }, { 44, 44, 3 }, Dark);
            box({ 42, 42, 3 }, { 16, 16, 47 }, Steel);
            box({ 30, 30, 50 }, { 40, 40, 16 }, Dark);
            for (int i = 0; i < 2; ++i) {
                float const y = i == 0 ? pick(8, 18) : pick(62, 72);
                float const x = pick(16, 56);
                top({ x, y, 75 }, { 24, 24, 1.5f }, Porcelain);
                top({ x + 28, y + 4, 75 }, { 7, 7, 10 }, one_of({ Red, Teal, Orange }));
            }
            return;
        case Piece::Counter:
            box({ 0, 0, 8 }, { 225, 44, 85 }, White);
            box({ 2, 2, 0 }, { 221, 38, 8 }, Black);
            box({ 0, 0, 93 }, { 225, 50, 7 }, Stone);
            for (int i = 0; i < 5; ++i) {
                float const x = 1.0f + 45.0f * static_cast<float>(i);
                if (i == 2) {
                    box({ x, 44, 10 }, { 43, 3, 80 }, Steel);
                    box({ x + 5, 47, 24 }, { 33, 0.6f, 38 }, Black);
                    box({ x + 5, 47, 68 }, { 33, 2.4f, 3 }, Chrome);
                    for (int k = 0; k < 4; ++k)
                        box({ x + 6.0f + 9.0f * static_cast<float>(k), 47, 79 }, { 4, 2, 4 }, Dark);
                    continue;
                }
                box({ x, 44, 10 }, { 43, 2.5f, 80 }, Oak);
                box({ x + 12, 46.5f, 80 }, { 19, 1.8f, 2 }, Chrome);
            }
            top({ 12, 8, 100 }, { 54, 34, 0.5f }, Steel);
            top({ 17, 12, 100.2f }, { 28, 26, 0.6f }, Dark);
            on({ 30, 5, 100 }, { 3, 3, 24 }, Chrome, { 31, 6, 98 });
            on({ 30, 5, 121 }, { 3, 17, 3 }, Chrome, { 31, 6, 98 });
            top({ 86, 7, 100 }, { 54, 36, 0.7f }, Black);
            for (glm::vec2 const ring : { glm::vec2{ 91, 10 }, glm::vec2{ 118, 10 }, glm::vec2{ 91, 26 }, glm::vec2{ 118, 26 } })
                top({ ring, 100.3f }, { 14, 13, 0.7f }, Dark);
            on({ 118, 11, 101 }, { 14, 12, 12 }, Steel, { 125, 17, 98 });
            // A coffee machine, and what goes with it.
            top({ 166, 8, 100 }, { 26, 32, 36 }, Black);
            on({ 169, 40, 122 }, { 20, 0.6f, 10 }, Chrome, { 179, 24, 98 });
            on({ 174, 34, 102 }, { 9, 9, 9 }, White, { 179, 24, 98 });
            top({ 204, 14, 100 }, { 9, 9, 10 }, Red);
            top({ 204, 28, 100 }, { 9, 9, 10 }, White);
            return;
        case Piece::Fridge:
            box({ 1, 0, 3 }, { 73, 68, 171 }, Steel);
            box({ 4, 4, 0 }, { 67, 60, 3 }, Black);
            box({ 1, 68, 4 }, { 73, 4, 54 }, Chrome);
            box({ 1, 68, 60 }, { 73, 4, 113 }, Chrome);
            box({ 8, 72, 32 }, { 3, 3, 22 }, Dark);
            box({ 8, 72, 68 }, { 3, 3, 46 }, Dark);
            for (int i = 0; i < 4; ++i)
                box({ pick(20, 56), 72, pick(100, 150) }, { 9, 0.5f, 11 }, one_of({ Paper, BookYellow, BookRed, Azure }));
            return;
        case Piece::Island:
            box({ 5, 5, 6 }, { 190, 65, 86 }, Teal);
            box({ 9, 9, 0 }, { 182, 57, 6 }, Black);
            box({ 0, 0, 92 }, { 200, 75, 8 }, Stone);
            for (int i = 0; i < 4; ++i)
                for (float const y : { 3.5f, 70.0f })
                    box({ 9.0f + 46.0f * static_cast<float>(i), y, 12 }, { 43, 1.5f, 74 }, White);
            top({ 80, 24, 100 }, { 34, 28, 6 }, Walnut);
            for (int i = 0; i < 6; ++i)
                on({ 82.0f + 7.5f * static_cast<float>(i % 4), 27.0f + 11.0f * static_cast<float>(i / 4), 104 }, { 7, 7, 7 }, one_of({ Red, Orange, BookGreen, BookYellow }), { 97, 38, 98 });
            top({ 142, 14, 100 }, { 34, 22, 2.5f }, Oak);
            top({ 24, 40, 100 }, { 21, 29, 1 }, Paper);
            return;
        case Piece::Sofa: {
            Look const cloth = one_of({ Teal, Charcoal, Blue });
            for (float const x : { 6.0f, 186.0f })
                for (float const y : { 5.0f, 64.0f })
                    box({ x, y, 0 }, { 6, 6, 10 }, Walnut);
            box({ 2, 2, 10 }, { 196, 71, 20 }, cloth);
            box({ 2, 2, 30 }, { 196, 14, 62 }, cloth);
            for (float const x : { 0.0f, 180.0f })
                box({ x, 4, 10 }, { 20, 70, 56 }, cloth);
            for (float const x : { 21.0f, 101.0f }) {
                box({ x, 24, 30 }, { 78, 50, 16 }, cloth);
                box({ x + 1, 14, 46 }, { 76, 11, 50 }, cloth);
            }
            on({ pick(24, 40), 26, 46 }, { 36, 12, 32 }, one_of({ Orange, BookCream }), { 50, 40, 40 });
            if (below(2) == 0)
                on({ pick(132, 142), 26, 46 }, { 34, 12, 30 }, one_of({ BookCream, BookYellow }), { 150, 40, 40 });
            return;
        }
        case Piece::LowTable:
            box({ 0, 0, 20 }, { 100, 50, 5 }, Walnut);
            for (float const x : { 4.0f, 90.0f })
                for (float const y : { 4.0f, 40.0f })
                    box({ x, y, 0 }, { 6, 6, 20 }, Dark);
            box({ 10, 6, 7 }, { 80, 38, 2 }, Oak);
            top({ 12, 12, 25 }, { 21, 28, 1.2f }, BookBlue);
            top({ 18, 14, 26.0f }, { 21, 28, 1.2f }, BookCream);
            plant(66, 16, 25);
            return;
        case Piece::Stalls: {
            int const count = static_cast<int>(w / 100.0f);
            for (int i = 0; i <= count; ++i) {
                float const x = 100.0f * static_cast<float>(i);
                box({ x + 5, 0, 12 }, { 15, 121, 163 }, BookCream);
                box({ x + 9, 4, 0 }, { 7, 7, 12 }, Chrome);
                box({ x + 9, 112, 0 }, { 7, 7, 12 }, Chrome);
                box({ x + 4, 121, 12 }, { 17, 4, 163 }, Steel);
            }
            for (int i = 0; i < count; ++i) {
                float const x = 25.0f + 100.0f * static_cast<float>(i);
                box({ x + 24, 14, 0 }, { 27, 30, 26 }, Porcelain);
                box({ x + 18, 10, 26 }, { 39, 40, 14 }, Porcelain);
                box({ x + 19, 14, 40 }, { 37, 35, 3 }, White);
                on({ x + 17, 0, 40 }, { 41, 14, 38 }, Porcelain, { x + 37, 10, 45 });
                on({ x + 33, 3, 78 }, { 8, 8, 2 }, Chrome, { x + 37, 10, 45 });
                on({ x + 2, 40, 66 }, { 8, 13, 13 }, Paper, { x - 10, 46, 70 });
            }
            return;
        }
        case Piece::Basins:
            box({ 2, 2, 20 }, { 146, 42, 42 }, Oak);
            box({ 5, 5, 0 }, { 140, 36, 20 }, Dark);
            box({ 0, 0, 62 }, { 150, 50, 13 }, Porcelain);
            for (float const x : { 18.0f, 92.0f }) {
                top({ x, 12, 75 }, { 40, 30, 0.6f }, Steel);
                on({ x + 18, 4, 75 }, { 4, 4, 14 }, Chrome, { x + 20, 6, 72 });
                on({ x + 18, 4, 87 }, { 4, 15, 3 }, Chrome, { x + 20, 6, 72 });
            }
            top({ 71, 8, 75 }, { 8, 8, 14 }, Azure);
            on({ 6, 0, 112 }, { 138, 2.5f, 74 }, Steel, { 75, 10, 72 });
            on({ 9, 2.5f, 115 }, { 132, 0.6f, 68 }, Mirror, { 75, 10, 72 });
            return;
        case Piece::Servers: {
            int const count = static_cast<int>(w / 75.0f);
            for (int i = 0; i < count; ++i) {
                float const x = 75.0f * static_cast<float>(i);
                box({ x + 0.5f, 3, 0 }, { 74, 69, 199 }, Black);
                for (float const y : { 0.8f, 72.0f }) {
                    bool const front = y > 10.0f;
                    for (float const side : { 2.0f, 69.0f })
                        box({ x + side, y, 6 }, { 4, 2.4f, 188 }, Dark);
                    for (int unit = 0; unit < 9; ++unit) {
                        float const z = 10.0f + 20.5f * static_cast<float>(unit);
                        box({ x + 7, y, z }, { 61, 2.2f, 17.5f }, below(3) == 0 ? Steel : Charcoal);
                        float const led = front ? y + 2.2f : y - 0.5f;
                        for (int k = 0; k < 2 + below(3); ++k)
                            box({ x + 11.0f + 5.0f * static_cast<float>(k), led, z + 11 }, { 3, 0.5f, 2.2f }, one_of({ Green, Green, Azure, Orange }));
                        box({ x + 40, led, z + 4 }, { 24, 0.5f, 9 }, Black);
                    }
                }
            }
            return;
        }
        case Piece::Reception:
            box({ 0, 80, 0 }, { 250, 16, 96 }, Walnut);
            box({ 0, 78, 96 }, { 250, 22, 4 }, Stone);
            box({ 0, 96, 6 }, { 250, 2, 8 }, Chrome);
            for (int i = 0; i < 8; ++i)
                box({ 6.0f + 30.5f * static_cast<float>(i), 96, 22 }, { 26, 2, 64 }, Oak);
            box({ 4, 0, 0 }, { 17, 80, 96 }, Walnut);
            box({ 0, 0, 96 }, { 25, 78, 4 }, Stone);
            box({ 100, 50, 69 }, { 75, 28, 6 }, Oak);
            box({ 128, 62, 75 }, { 19, 3, 21 }, Black);
            box({ 129.5f, 61.4f, 77 }, { 16, 0.6f, 17 }, Screen);
            top({ 104, 54, 75 }, { 18, 16, 1.5f }, Paper);
            top({ 200, 82, 100 }, { 20, 14, 1 }, Paper);
            plant(6, 30, 100);
            return;
        case Piece::Screen:
            box({ 0, 9, 4 }, { 175, 7, 142 }, Steel);
            for (int i = 0; i < 3; ++i)
                box({ 3.0f + 57.0f * static_cast<float>(i), 7, 9 }, { 55, 11, 132 }, i == 1 ? Teal : Blue);
            for (float const x : { 6.0f, 159.0f })
                box({ x, 0, 0 }, { 10, 25, 4 }, Dark);
            return;
    }
}

// Along a wall, away from it, up: a box of any wall, on any of its sides.
struct Side {
    bool along_x;
    float face; // where the wall's side is
    int wall;   // its blocks, across
    float away; // 1 or -1: which side

    void add(std::vector<Detail>& details, float from, float to, float low, float high, float thick, Look look) const
    {
        Detail detail{ .low = {}, .high = {}, .look = look };
        int const along = along_x ? 0 : 1;
        detail.low[along] = from;
        detail.high[along] = to;
        detail.low[1 - along] = std::min(face, face + away * thick);
        detail.high[1 - along] = std::max(face, face + away * thick);
        detail.low.z = low;
        detail.high.z = high;
        detail.held[1 - along] = away > 0.0f ? -1 : 1;
        details.push_back(detail);
    }
    glm::ivec3 block(int along, int z) const { return along_x ? glm::ivec3{ along, wall, z } : glm::ivec3{ wall, along, z }; }
    glm::ivec3 before(int along, int z) const
    {
        glm::ivec3 at = block(along, z);
        at[along_x ? 1 : 0] += away > 0.0f ? 1 : -1;
        return at;
    }
};
Side side_of(bool along_x, int line, bool high)
{
    int const wall = line * kCell;
    return { along_x, static_cast<float>(wall + (high ? 1 : 0)) * kBlock, wall, high ? 1.0f : -1.0f };
}

void frame(std::vector<Detail>& details, Opening const& opening)
{
    float const from = static_cast<float>(opening.cell * kCell + kDoorFrom) * kBlock;
    float const to = static_cast<float>(opening.cell * kCell + kDoorTo + 1) * kBlock;
    float const low = static_cast<float>(opening.bottom) * kBlock;
    float const high = static_cast<float>(kDoorHeight) * kBlock;
    bool const window = opening.bottom > 0;
    Look const look = window ? White : Trim;
    for (bool const other : { false, true }) {
        Side const side = side_of(opening.along_x, opening.line, other);
        side.add(details, from - 8, from, low, high, 2.5f, look);
        side.add(details, to, to + 8, low, high, 2.5f, look);
        side.add(details, from - 8, to + 8, high, high + 8, 2.5f, look);
        if (window)
            side.add(details, from - 12, to + 12, low - 5, low, 9, look);
    }
    // Inside it: held by what is around.
    float const wall = static_cast<float>(opening.line * kCell) * kBlock;
    int const along = opening.along_x ? 0 : 1;
    auto const lining = [&](float a, float b, float bottom, float top, int hold, int up) {
        Detail detail{ .low = {}, .high = {}, .look = look };
        detail.low[along] = a;
        detail.high[along] = b;
        detail.low[1 - along] = wall;
        detail.high[1 - along] = wall + kBlock;
        detail.low.z = bottom;
        detail.high.z = top;
        detail.held[along] = hold;
        detail.held.z = up;
        details.push_back(detail);
    };
    lining(from, from + 3, low, high, -1, 0);
    lining(to - 3, to, low, high, 1, 0);
    lining(from, to, high - 3, high, 0, 1);
    if (window)
        lining(from, to, low, low + 2, 0, -1);
    if (opening.barricaded)
        // Nailed across the boards, on both sides.
        for (float const z : window ? std::initializer_list<float>{ 120.0f, 190.0f } : std::initializer_list<float>{ 38.0f, 108.0f, 178.0f }) {
            Detail detail{ .low = {}, .high = {}, .look = Batten };
            detail.low[along] = from + 3;
            detail.high[along] = to - 3;
            detail.low[1 - along] = wall + (kBlock - kBarricade) * 0.5f - 2.5f;
            detail.high[1 - along] = wall + (kBlock + kBarricade) * 0.5f + 2.5f;
            detail.low.z = z;
            detail.high.z = z + 13;
            details.push_back(detail);
        }
}

struct Hanger {
    std::vector<Detail>& details;
    Building const& building;
    // The first block up of the storey: what is made here is from its floor.
    int floor;
    std::mt19937 random;

    int below(int count) { return static_cast<int>(random() % static_cast<std::uint32_t>(count)); }
    Look one_of(std::initializer_list<Look> looks) { return looks.begin()[below(static_cast<int>(looks.size()))]; }

    // Over the blocks [from, from + width): a whole wall, nothing before it.
    bool free(Side const& side, int from, int width) const
    {
        for (int i = from; i < from + width; ++i)
            for (int z = 3; z < kDoorHeight; ++z)
                if (building.at(side.block(i, floor + z)) == Material::None || building.at(side.before(i, floor + z)) != Material::None)
                    return false;
        return true;
    }
    void hang(Side const& side, int from, int width, RoomKind kind)
    {
        float const middle = (static_cast<float>(from) + static_cast<float>(width) * 0.5f) * kBlock;
        // All it covers: it falls with the first of them.
        // `x` from the middle, each over the ones before.
        auto const part = [&](float x, float z, float w, float h, float thick, Look look) {
            side.add(details, middle + x, middle + x + w, z, z + h, thick, look);
            Detail& last = details.back();
            last.whole = true;
            last.held = side.block(from + 1, 5);
            last.held_to = side.block(from + width - 2, 7);
        };
        using enum RoomKind;
        bool const works = kind == Storage || kind == Servers || kind == Archive || kind == Lockers;
        int const what = below(6);
        if (what == 0) {
            // A clock.
            part(-17, 188, 34, 34, 4, Black);
            part(-15, 190, 30, 30, 4.6f, Porcelain);
            part(-1, 204, 2, 12, 5.2f, Black);
            part(-1, 204, 10, 2, 5.2f, Black);
        } else if (works && what < 4) {
            // An electrical box and its pipe.
            part(-25, 110, 50, 70, 12, Grey);
            part(-22, 113, 44, 64, 13, Steel);
            part(14, 140, 3, 12, 15, Black);
            part(-18, 158, 14, 12, 13.6f, BookYellow);
            part(-3, 180, 6, kWallHeight - 180, 6, Steel);
        } else if (kind == Corridor && what < 4) {
            // An extinguisher, under its sign.
            part(-7, 80, 14, 42, 14, Red);
            part(-4, 122, 8, 7, 11, Black);
            part(-6, 104, 12, 10, 14.6f, Paper);
            part(-11, 150, 22, 22, 1, Red);
            part(-3, 154, 6, 13, 1.5f, Paper);
        } else if (what < 3) {
            // Notes on cork.
            part(-55, 110, 110, 80, 3, Oak);
            part(-52, 113, 104, 74, 3.6f, Cardboard);
            for (int i = 0; i < 8; ++i)
                part(-48.0f + 25.0f * static_cast<float>(i % 4) + static_cast<float>(below(5)), 119.0f + 34.0f * static_cast<float>(i / 4) + static_cast<float>(below(6)), 17, 22, 4.2f,
                    one_of({ Paper, Paper, BookYellow, Azure, BookCream }));
        } else {
            // A picture: hills under a sun, or shapes.
            part(-48, 112, 96, 74, 3.5f, one_of({ Black, Walnut, White }));
            part(-44, 116, 88, 66, 4, BookCream);
            if (below(2) == 0) {
                part(-40, 120, 80, 58, 4.4f, Azure);
                part(14, 156, 13, 13, 4.8f, BookYellow);
                part(-40, 120, 80, 14, 4.8f, BookGreen);
                part(-30, 134, 34, 14, 4.8f, Leaf);
                part(-22, 148, 18, 9, 4.8f, Leaf);
            } else {
                part(-36, 122, 30, 50, 4.4f, one_of({ Orange, Red }));
                part(-14, 134, 44, 26, 4.8f, one_of({ Teal, BookBlue }));
                part(8, 124, 24, 24, 5.2f, one_of({ BookYellow, Dark }));
            }
        }
    }
};

}

void dress(std::vector<Detail>& details, Piece piece, glm::ivec2 size, glm::ivec2 corner, int turn)
{
    Dresser dresser{ details, glm::vec2(size) * kBlock, corner, turn, std::mt19937(static_cast<std::uint32_t>(corner.y * kBlocks.x + corner.x)) };
    dresser.draw(piece);
}

void dress_walls(std::vector<Detail>& details, Building const& building, std::vector<Opening> const& openings, int storey, std::uint32_t seed)
{
    for (Opening const& opening : openings)
        frame(details, opening);
    Hanger hanger{ details, building, storey * kStorey, std::mt19937(seed ^ 0xD1C0u ^ (static_cast<std::uint32_t>(storey) << 20)) };
    for (Building::Room const& room : building.rooms()) {
        if (room.storey != storey || room.kind == RoomKind::Stairs)
            continue;
        // The bottom of the walls: tiled, panelled or bare. Above, they show what
        // they are made of.
        using enum RoomKind;
        bool const wet = room.kind == Restroom || room.kind == Kitchen || room.kind == Lockers;
        bool const smart = room.kind == Meeting || room.kind == Lounge || room.kind == Hall || room.kind == Office;
        std::optional<Look> const panel = wet ? std::optional(hanger.one_of({ TilePanel, BlueTilePanel }))
            : smart && hanger.below(2) == 0 ? std::optional(WoodPanel) : std::nullopt;
        for (bool const along_x : { true, false })
            for (bool const low : { true, false }) {
                int const along = along_x ? 0 : 1;
                Side const side = side_of(along_x, low ? room.low[1 - along] : room.high[1 - along], low);
                int const first = room.low[along] * kCell + 1;
                int const last = room.high[along] * kCell;
                side.add(details, static_cast<float>(first) * kBlock, static_cast<float>(last) * kBlock, 0, 9, 1.8f, Skirting);
                if (panel)
                    side.add(details, static_cast<float>(first) * kBlock, static_cast<float>(last) * kBlock, 9, *panel == WoodPanel ? 85.0f : 95.0f, 1.2f, *panel);
                // One where there is room, now and then.
                constexpr int kWidth = 6;
                for (int from = first + 1; from + kWidth < last; ++from)
                    if (hanger.below(3) == 0 && hanger.free(side, from, kWidth)) {
                        hanger.hang(side, from, kWidth, room.kind);
                        from += kWidth + 6;
                    }
            }
    }
}

Look floor_look(RoomKind kind)
{
    switch (kind) {
        case RoomKind::Office:
        case RoomKind::Meeting: return Look::WoodFloor;
        case RoomKind::Lounge: return Look::DarkFloor;
        case RoomKind::OpenSpace: return Look::CarpetFloor;
        case RoomKind::Kitchen: return Look::KitchenFloor;
        case RoomKind::Restroom: return Look::RestroomFloor;
        case RoomKind::Hall: return Look::HallFloor;
        case RoomKind::Corridor: return Look::CorridorFloor;
        case RoomKind::Servers: return Look::ServerFloor;
        case RoomKind::Storage:
        case RoomKind::Archive:
        case RoomKind::Stairs:
        case RoomKind::Lockers: break;
    }
    return Look::BareFloor;
}

void dress_floors(std::vector<Detail>& details, Building const& building)
{
    // Held by the slab, above or below them.
    auto const on_slab = [&details](glm::vec2 low, glm::vec2 high, int storey, float thick, Look look) {
        float const z = static_cast<float>(storey) * kStoreyHeight;
        details.push_back({ .low = { low, z }, .high = { high, z + thick }, .look = look, .held = { 0, 0, -1 } });
    };
    auto const under_slab = [&details](glm::vec2 low, glm::vec2 high, int storey, float thick, Look look) {
        float const z = static_cast<float>(storey) * kStoreyHeight - kBlock;
        details.push_back({ .low = { low, z - thick }, .high = { high, z }, .look = look, .held = { 0, 0, 1 } });
    };
    constexpr float kSide = static_cast<float>(kCell) * kBlock;
    for (Building::Room const& room : building.rooms()) {
        glm::vec2 const low = glm::vec2(room.low) * kSide + kBlock * 0.5f;
        glm::vec2 const high = glm::vec2(room.high) * kSide + kBlock * 0.5f;
        if (room.storey > 0)
            on_slab(low, high, room.storey, 1.0f, floor_look(room.kind));
        if (room.storey + 1 < building.storeys())
            under_slab(low, high, room.storey + 1, 2.0f, Look::Ceiling);
    }
    // Over the rest, with a frame: seen from both sides.
    for (glm::ivec3 const trapdoor : building.trapdoors()) {
        constexpr float kFrame = 7.0f;
        glm::vec2 const low = glm::vec2(trapdoor) * kBlock;
        glm::vec2 const high = low + static_cast<float>(kTrapdoor) * kBlock;
        auto const both = [&](glm::vec2 from, glm::vec2 to, float thick, Look look) {
            on_slab(from, to, trapdoor.z, thick, look);
            under_slab(from, to, trapdoor.z, thick + 1.0f, look);
        };
        both(low, high, 2.0f, Look::Trapdoor);
        both(low - kFrame, { high.x + kFrame, low.y }, 3.0f, Look::Dark);
        both({ low.x - kFrame, high.y }, high + kFrame, 3.0f, Look::Dark);
        both({ low.x - kFrame, low.y }, { low.x, high.y }, 3.0f, Look::Dark);
        both({ high.x, low.y }, { high.x + kFrame, high.y }, 3.0f, Look::Dark);
    }
}

void dress_stairs(std::vector<Detail>& details, Building::Stairs const& stairs, int storey)
{
    constexpr int kSteps = 10;
    constexpr float kRun = static_cast<float>(Building::kFlight) * kBlock / static_cast<float>(kSteps);
    constexpr float kRise = kStoreyHeight * 0.5f / static_cast<float>(kSteps);
    constexpr float kThick = 22.0f;
    int const across = 1 - stairs.along;
    float const base = static_cast<float>(storey) * kStoreyHeight;
    float const start = static_cast<float>(stairs.way > 0 ? stairs.low[stairs.along] : stairs.high[stairs.along]) * kBlock;
    float const side = static_cast<float>(stairs.low[across]) * kBlock;
    // One on the landing: nothing breaks them.
    glm::ivec3 holder{ 0, 0, storey * kStorey + kStorey / 2 - 1 };
    holder[stairs.along] = stairs.way > 0 ? stairs.high[stairs.along] - 1 : stairs.low[stairs.along];
    holder[across] = stairs.low[across];
    // `from`, `to`: away from the start.
    auto const box = [&](float from, float to, float left, float right, float low, float high, Look look) {
        Detail detail{ .low = {}, .high = {}, .look = look, .held = holder, .whole = true };
        float const a = start + from * static_cast<float>(stairs.way);
        float const b = start + to * static_cast<float>(stairs.way);
        detail.low[stairs.along] = std::min(a, b);
        detail.high[stairs.along] = std::max(a, b);
        detail.low[across] = side + left;
        detail.high[across] = side + right;
        detail.low.z = base + low;
        detail.high.z = base + high;
        details.push_back(detail);
    };
    constexpr float kFlightLength = static_cast<float>(Building::kFlight) * kBlock;
    constexpr float kWide = static_cast<float>(Building::kFlightWidth) * kBlock;
    float const whole = static_cast<float>(stairs.high[across] - stairs.low[across]) * kBlock;
    for (int i = 0; i < kSteps; ++i) {
        float const away = kRun * static_cast<float>(i);
        float const top = kRise * static_cast<float>(i + 1);
        box(away, away + kRun, 0.0f, kWide, top - kRise - kThick, top, Step);
        box(away - 0.4f, away + 5.0f, 0.0f, kWide, top - 4.0f, top + 0.4f, BookYellow);
        float const back = kFlightLength - away;
        box(back - kRun, back, whole - kWide, whole, kStoreyHeight * 0.5f + top - kRise - kThick, kStoreyHeight * 0.5f + top, Step);
        box(back - 5.0f, back + 0.4f, whole - kWide, whole, kStoreyHeight * 0.5f + top - 4.0f, kStoreyHeight * 0.5f + top + 0.4f, BookYellow);
    }
    box(kFlightLength, kFlightLength + static_cast<float>(Building::kLanding) * kBlock, 0.0f, whole, kStoreyHeight * 0.5f - kThick, kStoreyHeight * 0.5f, Step);
}

}
