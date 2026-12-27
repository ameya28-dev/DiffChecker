#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "app/diff_viewer.hpp"
#include "app/documents.hpp"
#include "app/editor_colors.hpp"
#include "app/theme.hpp"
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
            Color color;
        };

        void fill(const Rect& area, const Color color) override {
            fills.push_back({area, color});
        }

        void text(const int x, const int y, const std::u16string_view s, const Color color, const Rect&) override {
            texts.push_back({x, y, std::u16string(s), color});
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

    // The colour of the text drawn at a place, or black if there is none.
    Color colorAt(const RecordingCanvas& canvas, const int x, const int y) {
        const auto found =
            std::ranges::find_if(canvas.texts, [&](const RecordingCanvas::Text& t) { return t.x == x && t.y == y; });
        return found == canvas.texts.end() ? Color{} : found->color;
    }

    void codeIsColored() {
        const Language* const cpp = languageOfFile(u"a.cpp");
        DiffViewer v = viewerOf(u"int x = 1; // one\n\treturn;\n", u"int x = 1; // one\n\treturn;\n", 1014, 200);
        v.setLanguages({cpp, &plainText()});
        RecordingCanvas canvas;
        v.paint(canvas);
        CHECK(canvas.drew(60, 0, u"int ") && canvas.drew(100, 0, u"x = ") && canvas.drew(140, 0, u"1"));
        CHECK(canvas.drew(150, 0, u"; ") && canvas.drew(170, 0, u"// one"));
        CHECK(canvas.drew(100, 20, u"return")); // after the tab
        CHECK(canvas.drew(560, 0, u"int x = 1; // one")); // plain text is drawn in one go
        CHECK(same(colorAt(canvas, 100, 0), colorAt(canvas, 560, 0)));
        CHECK(!same(colorAt(canvas, 60, 0), colorAt(canvas, 100, 0)));
        CHECK(!same(colorAt(canvas, 60, 0), colorAt(canvas, 170, 0)));

        v.setComparison(Comparison(u"int x;\n", u"int x;\n", {}));
        RecordingCanvas plain;
        v.paint(plain);
        CHECK(plain.drew(60, 0, u"int x;"));
    }

    void scrolledCodeIsColored() {
        const std::u16string line = u"\"" + std::u16string(100, u'a') + u"\" return\n";
        DiffViewer v              = viewerOf(line, line, 414, 200);
        v.setLanguages({languageOfFile(u"a.cpp"), languageOfFile(u"a.cpp")});
        v.scrollTo(0, 100);
        RecordingCanvas canvas;
        v.paint(canvas);
        CHECK(v.column() == 97 && canvas.drew(60, 0, u"aaaa\" ") && canvas.drew(120, 0, u"return"));
    }

    void onlyVisibleTextIsDrawn() {
        const std::u16string longLine(100000, u'x');
        DiffViewer v = viewerOf(lines(200000, {}) + longLine, lines(200000, {}) + longLine, 1000, 600);
        v.setLanguages({languageOfFile(u"a.md"), languageOfFile(u"a.md")});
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

    void languagesAreFound() {
        const Comparison code(u"#include <a>\n", u"int a;\n", {});
        const Comparison text(u"one\n", u"two\n", {});
        const Language* const cpp    = languageOfFile(u"a.cpp");
        const Language* const python = languageOfFile(u"a.py");
        using Pair                   = std::array<const Language*, 2>;
        Documents d;
        CHECK((d.languages(text.text(Left), text.text(Right)) == Pair{&plainText(), &plainText()})
              && d.foundLanguage(text.text(Left), text.text(Right)).empty());
        CHECK((d.languages(code.text(Left), code.text(Right)) == Pair{cpp, cpp})
              && d.foundLanguage(code.text(Left), code.text(Right)) == u"C++");
        d.loaded(Right, u"b.py", u"");
        CHECK((d.languages(text.text(Left), text.text(Right)) == Pair{python, python})); // pasted text is like the file
        CHECK((d.languages(code.text(Left), code.text(Right)) == Pair{cpp, python})
              && d.foundLanguage(code.text(Left), code.text(Right)) == u"C++ and Python");
        d.loaded(Left, u"notes.txt", u"");
        CHECK((d.languages(code.text(Left), code.text(Right)) == Pair{&plainText(), python}));

        const std::vector<std::u16string> choices = Documents::languageChoices();
        const auto chosen                         = std::ranges::find(choices, u"Python") - choices.begin();
        d.chooseLanguage(static_cast<int>(chosen));
        CHECK((d.languages(code.text(Left), code.text(Right)) == Pair{python, python})
              && d.foundLanguage(code.text(Left), code.text(Right)).empty());
        d.chooseLanguage(0);
        CHECK((d.languages(code.text(Left), code.text(Right)) == Pair{&plainText(), python}));
    }

    double luminance(const Color c) {
        const auto linear = [](const std::uint8_t channel) {
            const double v = channel / 255.0;
            return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * linear(c.red) + 0.7152 * linear(c.green) + 0.0722 * linear(c.blue);
    }

    bool readable(const Color text, const Color background) { // as WCAG level AA defines it
        const double a = luminance(text), b = luminance(background);
        return (std::max(a, b) + 0.05) / (std::min(a, b) + 0.05) >= 4.5;
    }

    void themesAreReadable() {
        for (const Theme* const t : {&lightTheme(), &darkTheme()}) {
            for (const Color back : {t->background, t->removed, t->removedWord, t->added, t->addedWord}) {
                for (int style = 0; style <= static_cast<int>(TextStyle::Directive); ++style) {
                    CHECK(readable(t->styled(static_cast<TextStyle>(style)), back));
                }
            }
            CHECK(readable(t->number, t->gutter) && readable(t->number, t->removed) && readable(t->number, t->added));
            CHECK(readable(t->removedSign, t->removed) && readable(t->addedSign, t->added));
        }
        CHECK(themeChoice(2) == ThemeChoice::Dark && themeChoice(-7) == ThemeChoice::System);
    }

    void themeChangesTheDrawing() {
        DiffViewer viewer;
        viewer.setSize(100, 100);
        viewer.setTheme(darkTheme());
        RecordingCanvas canvas;
        viewer.paint(canvas);
        CHECK(canvas.filled({0, 0, 100, 100}, darkTheme().background));
    }

    void editedTextIsColored() {
        Documents d;
        EditorColors colors;
        colors.setText(Left, u"#include <a>\rint x;\r");
        colors.setText(Right, u"int 12");
        colors.update(d);
        const std::vector<StyledRun> left = colors.runs(Left, 1), right = colors.runs(Right, 0);
        CHECK(left.size() == 1 && left[0].begin == 0 && left[0].end == 3 && left[0].style == TextStyle::Name);
        CHECK(right.size() == 2 && right[1].begin == 4 && right[1].end == 6); // in the language of the other side
        colors.setText(Left, u"int x;");
        colors.update(d);
        CHECK(colors.runs(Left, 0).empty() && colors.runs(Right, 0).empty());
        d.loaded(Left, u"a.c", u"");
        colors.update(d);
        CHECK(colors.runs(Left, 0).size() == 1);
        colors.setText(Left, std::u16string(100000, u'1'));
        colors.update(d);
        CHECK(colors.runs(Left, 0).size() == 1 && colors.runs(Left, 0)[0].end == 1000);
        CHECK(
            editingStatus(u"C") == std::u16string(u"C   |   ") + kEditingStatus && editingStatus({}) == kEditingStatus);
    }

    void statusDescribesTheComparison() {
        CHECK(comparisonStatus(Comparison(u"a\n", u"a\n", {}), -1, {}) == u"No line differences");
        CHECK(comparisonStatus(Comparison(u"a\n", u"A\n", {true, true}), -1, {true, true})
              == u"No line differences, ignoring whitespace and case");
        const Comparison c(u"int total = 0;\n", u"int total = 1;\nnew", {});
        CHECK(comparisonStatus(c, 0, {true, false})
              == u"Difference 1 of 1   |   Lines: 1 changed, 0 removed, 1 added, ignoring whitespace"
                 u"   |   Only one text ends with a line break");
        CHECK(comparisonStatus(Comparison(u"a\n", u"a\n", {}), -1, {}, u"C++") == u"No line differences   |   C++");
    }

} // namespace

int main() {
    scrollingStaysInRange();
    longLinesScrollSideways();
    differencesAreVisitedInOrder();
    stripScrolls();
    rowsAreDrawnSideBySide();
    rowsAreDrawnInline();
    codeIsColored();
    scrolledCodeIsColored();
    onlyVisibleTextIsDrawn();
    languagesAreFound();
    themesAreReadable();
    themeChangesTheDrawing();
    editedTextIsColored();
    labelsFollowTheFiles();
    statusDescribesTheComparison();
    return reportChecks();
}
