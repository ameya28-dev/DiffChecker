#include <algorithm>
#include <string>
#include <vector>

#include "app/diff_viewer.hpp"
#include "app/documents.hpp"
#include "check.hpp"
#include "core/unicode.hpp"

namespace {

    constexpr int kCharWidth = 10, kRowHeight = 20, kStripWidth = 14;

    bool same(const Color a, const Color b) {
        return a.red == b.red && a.green == b.green && a.blue == b.blue;
    }

    // Records what is drawn, with every character kCharWidth wide.
    class RecordingCanvas final : public Canvas {
    public:
        struct Fill {
            Rect area;
            Color color;
        };

        struct Text {
            int x = 0, y = 0;
            std::u16string s;
        };

        void fill(const Rect& area, const Color color) override {
            fills.push_back({area, color});
        }

        void text(const int x, const int y, const std::u16string_view s, Color, const Rect&) override {
            texts.push_back({x, y, std::u16string(s)});
        }

        void measure(const std::u16string_view s, std::vector<int>& extents) override {
            for (size_t i = 0; i < s.size(); ++i) {
                extents[i] = static_cast<int>(i + 1) * kCharWidth;
            }
        }

        [[nodiscard]] bool drew(const int x, const int y, const std::u16string_view s) const {
            return std::any_of(
                texts.begin(), texts.end(), [&](const Text& t) { return t.x == x && t.y == y && t.s == s; });
        }

        [[nodiscard]] bool filled(const Rect& r, const Color color) const {
            return std::any_of(fills.begin(), fills.end(), [&](const Fill& f) {
                return f.area.left == r.left && f.area.top == r.top && f.area.right == r.right
                    && f.area.bottom == r.bottom && same(f.color, color);
            });
        }

        std::vector<Fill> fills;
        std::vector<Text> texts;
    };

    DiffViewer viewerOf(const std::u16string& left, const std::u16string& right, const int width, const int height) {
        DiffViewer viewer;
        viewer.setFont(kCharWidth, kRowHeight - 3, 96);
        viewer.setSize(width, height);
        viewer.setComparison(Comparison(left, right, {}));
        return viewer;
    }

    std::u16string lines(const int count, const std::vector<int>& changed) {
        std::u16string s;
        for (int i = 0; i < count; ++i) {
            s += std::find(changed.begin(), changed.end(), i) == changed.end() ? u"line " : u"other ";
            s += decimal(i) + u"\n";
        }
        return s;
    }

    void scrollingStaysInRange() {
        DiffViewer v = viewerOf(lines(100, {}), lines(100, {}), 414, 200);
        CHECK(v.visibleRows() == 10 && v.totalRows() == 100 && v.top() == 0 && v.currentBlock() == -1);
        v.scroll(Scroll::LineUp);
        CHECK(v.top() == 0);
        v.scroll(Scroll::PageDown);
        v.scroll(Scroll::LineDown);
        CHECK(v.top() == 11);
        v.scroll(Scroll::Bottom);
        CHECK(v.top() == 90);
        v.setSize(414, 400);
        CHECK(v.top() == 80);
        v.scroll(Scroll::Top);
        CHECK(v.top() == 0);
    }

    void longLinesScrollSideways() {
        // Each side is 200 wide. The gutter takes 60, which leaves 14 columns.
        DiffViewer v = viewerOf(std::u16string(50, u'x'), std::u16string(50, u'x'), 414, 200);
        CHECK(v.visibleColumns() == 14 && v.totalColumns() == 52);
        v.scroll(Scroll::ColumnsRight);
        CHECK(v.column() == 4);
        v.scroll(Scroll::PageRight);
        CHECK(v.column() == 18);
        v.scroll(Scroll::LineEnd);
        CHECK(v.column() == 38);
        v.scroll(Scroll::PageLeft);
        v.scroll(Scroll::ColumnsLeft);
        CHECK(v.column() == 20);
        v.scroll(Scroll::LineStart);
        CHECK(v.column() == 0);
    }

    void differencesAreVisitedInOrder() {
        DiffViewer v = viewerOf(lines(100, {}), lines(100, {30, 60}), 414, 200);
        CHECK(v.currentBlock() == 0 && v.top() == 27); // a third of the free space is above it
        v.goToBlock(1);
        CHECK(v.currentBlock() == 1 && v.top() == 57);
        v.goToBlock(2);
        CHECK(v.currentBlock() == 0);
        v.goToBlock(-1);
        CHECK(v.currentBlock() == 1);
        v.setInline(true);
        CHECK(v.isInline() && v.totalRows() == 102 && v.currentBlock() == 1 && v.top() == 59);
    }

    void stripScrolls() {
        DiffViewer v = viewerOf(lines(100, {}), lines(100, {}), 414, 200);
        CHECK(v.isInStrip(414 - kStripWidth) && !v.isInStrip(414 - kStripWidth - 1));
        v.dragStrip(100);
        CHECK(v.top() == 45);
        v.dragStrip(-50);
        CHECK(v.top() == 0);
        v.dragStrip(5000);
        CHECK(v.top() == 90);
        DiffViewer empty = viewerOf(u"", u"", 414, 200);
        empty.dragStrip(10);
        CHECK(empty.top() == 0);
    }

    void rowsAreDrawnSideBySide() {
        DiffViewer v = viewerOf(u"same\nreturn price;\n", u"same\nreturn cost;\n\tnew\n", 414, 200);
        RecordingCanvas canvas;
        v.paint(canvas);
        CHECK(canvas.drew(60, 0, u"same") && canvas.drew(260, 0, u"same"));
        CHECK(canvas.drew(60, 20, u"return price;") && canvas.drew(260, 20, u"return cost;"));
        CHECK(canvas.drew(260, 40, u"    new")); // the tab is expanded
        CHECK(canvas.drew(26, 20, u"2") && canvas.drew(45, 20, u"\x2212") && canvas.drew(245, 20, u"+"));
        CHECK(canvas.filled({130, 20, 180, 40}, {255, 184, 176})); // "price"
        CHECK(canvas.filled({330, 20, 370, 40}, {151, 232, 170})); // "cost"
        CHECK(canvas.filled({0, 40, 199, 60}, {240, 242, 245})); // nothing on the left here
    }

    void rowsAreDrawnInline() {
        DiffViewer v = viewerOf(u"same\nreturn price;\n", u"same\nreturn cost;\n", 414, 200);
        v.setInline(true);
        RecordingCanvas canvas;
        v.paint(canvas);
        CHECK(canvas.drew(100, 0, u"same") && canvas.drew(26, 0, u"1") && canvas.drew(66, 0, u"1"));
        CHECK(canvas.drew(100, 20, u"return price;") && canvas.drew(100, 40, u"return cost;"));
        CHECK(canvas.filled({170, 20, 220, 40}, {255, 184, 176}));
    }

    void onlyVisibleTextIsDrawn() {
        const std::u16string longLine(100000, u'x');
        DiffViewer v = viewerOf(lines(200000, {}) + longLine, lines(200000, {}) + longLine, 1000, 600);
        v.scroll(Scroll::Bottom);
        RecordingCanvas canvas;
        v.paint(canvas);
        CHECK(canvas.texts.size() == 120); // a number and a line for each side of 30 rows
        CHECK(std::all_of(
            canvas.texts.begin(), canvas.texts.end(), [](const RecordingCanvas::Text& t) { return t.s.size() < 200; }));
    }

    void labelsFollowTheFiles() {
        Documents d;
        CHECK(d.label(Left) == u"Original: paste text, or drop a file here");
        CHECK(!d.hasFile(Left) && !d.edited(Left, false));
        d.loaded(Left, u"a.txt", u"UTF-8, LF");
        CHECK(d.hasFile(Left) && d.label(Left) == u"Original: a.txt   (UTF-8, LF)");
        CHECK(d.edited(Left, false));
        CHECK(!d.edited(Left, false)); // the label already says so
        CHECK(d.label(Left) == u"Original: a.txt (edited here)   (UTF-8, LF)");
        d.swapSides();
        CHECK(!d.hasFile(Left) && d.label(Right) == u"Changed: a.txt (edited here)   (UTF-8, LF)");
        const Comparison c(u"1\n", u"2\n", {});
        CHECK(d.unifiedDiff(c).starts_with(u"--- original\r\n+++ a.txt\r\n"));
        CHECK(d.edited(Right, true) && d.label(Right) == u"Changed: paste text, or drop a file here");
    }

    void statusDescribesTheComparison() {
        CHECK(comparisonStatus(Comparison(u"a\n", u"a\n", {}), -1, {}) == u"No line differences");
        CHECK(comparisonStatus(Comparison(u"a\n", u"A\n", {true, true}), -1, {true, true})
              == u"No line differences, ignoring whitespace and case");
        const Comparison c(u"int total = 0;\n", u"int total = 1;\nnew", {});
        CHECK(comparisonStatus(c, 0, {true, false})
              == u"Difference 1 of 1   |   Lines: 1 changed, 0 removed, 1 added, ignoring whitespace"
                 u"   |   Only one text ends with a line break");
    }

} // namespace

int main() {
    scrollingStaysInRange();
    longLinesScrollSideways();
    differencesAreVisitedInOrder();
    stripScrolls();
    rowsAreDrawnSideBySide();
    rowsAreDrawnInline();
    onlyVisibleTextIsDrawn();
    labelsFollowTheFiles();
    statusDescribesTheComparison();
    return reportChecks();
}
