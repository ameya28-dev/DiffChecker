#ifndef DIFFCHECKER_APP_CANVAS_HPP
#define DIFFCHECKER_APP_CANVAS_HPP

#include <cstdint>
#include <string_view>
#include <vector>

struct Color {
    std::uint8_t red   = 0;
    std::uint8_t green = 0;
    std::uint8_t blue  = 0;
};

struct Rect { // right and bottom are just outside
    int left   = 0;
    int top    = 0;
    int right  = 0;
    int bottom = 0;
};

// What a platform must be able to draw, in the fixed-width font it chose for the diff.
class Canvas {
public:
    Canvas()                         = default;
    Canvas(const Canvas&)            = delete;
    Canvas& operator=(const Canvas&) = delete;
    virtual ~Canvas()                = default;

    virtual void fill(const Rect& area, Color color) = 0;

    // Draws only text, no background. (x, y) is its top left corner.
    virtual void text(int x, int y, std::u16string_view s, Color color, const Rect& clip) = 0;

    // Sets extents[i] to the width of the first i + 1 characters. `extents` already has the size of `s`.
    virtual void measure(std::u16string_view s, std::vector<int>& extents) = 0;
};

#endif // DIFFCHECKER_APP_CANVAS_HPP
