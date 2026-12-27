#include <algorithm>
#include <random>
#include <string>
#include <vector>

#include "check.hpp"
#include "core/comparison.hpp"
#include "core/diff_engine.hpp"
#include "core/text_decoding.hpp"
#include "core/unicode.hpp"

namespace {

    int longestCommonSubsequence(const std::vector<int>& a, const std::vector<int>& b) {
        std::vector<std::vector<int>> best(a.size() + 1, std::vector<int>(b.size() + 1));
        for (size_t i = 1; i <= a.size(); ++i) {
            for (size_t j = 1; j <= b.size(); ++j) {
                best[i][j] = a[i - 1] == b[j - 1] ? best[i - 1][j - 1] + 1 : std::max(best[i - 1][j], best[i][j - 1]);
            }
        }
        return best[a.size()][b.size()];
    }

    std::vector<int> unflagged(const std::vector<int>& v, const std::vector<bool>& flags) {
        std::vector<int> out;
        for (size_t i = 0; i < v.size(); ++i) {
            if (!flags[i]) {
                out.push_back(v[i]);
            }
        }
        return out;
    }

    void engineMatchesBruteForce() {
        // NOLINTNEXTLINE(cert-msc51-cpp): a fixed seed makes failures repeatable
        std::mt19937 random(5);
        const auto below = [&](const unsigned n) { return static_cast<int>(random() % n); };
        for (int round = 0; round < 20000; ++round) {
            const auto alphabet = static_cast<unsigned>(1 + below(8));
            const auto item     = [&] { return below(alphabet); };
            std::vector<int> a(static_cast<size_t>(below(40))), b(static_cast<size_t>(below(40)));
            std::generate(a.begin(), a.end(), item);
            std::generate(b.begin(), b.end(), item);
            const DiffFlags flags         = diffIds(a, b);
            const std::vector<int> common = unflagged(a, flags.left);
            CHECK(common == unflagged(b, flags.right));
            CHECK(static_cast<int>(common.size()) == longestCommonSubsequence(a, b));
        }
    }

    void engineStaysValidPastTheCostLimit() {
        // NOLINTNEXTLINE(cert-msc51-cpp): a fixed seed makes failures repeatable
        std::mt19937 random(7);
        const auto item = [&] { return static_cast<int>(random() % 3000); };
        std::vector<int> a(20000), b(20000);
        std::generate(a.begin(), a.end(), item);
        std::generate(b.begin(), b.end(), item);
        const DiffFlags flags = diffIds(a, b);
        CHECK(unflagged(a, flags.left) == unflagged(b, flags.right));
    }

    void linesAreSplit() {
        const TextLines t(u"a\r\nb\nc\rd", false);
        CHECK(t.count() == 4 && t.line(0) == u"a" && t.line(3) == u"d" && !t.endsWithNewline());
        CHECK(TextLines(u"a\n", false).count() == 1);
        CHECK(TextLines(u"\n\n", false).count() == 2);
        CHECK(TextLines(u"", false).count() == 0 && TextLines(u"", false).endsWithNewline());
    }

    void optionsAreRespected() {
        const std::u16string a = u"one\ntwo\tx\nHello World\n", b = u"one\nTWO x\nhello  world\n";
        CHECK(Comparison(a, b, {}).blocks().size() == 1);
        CHECK(!Comparison(a, b, {true, false}).blocks().empty());
        CHECK(!Comparison(a, b, {false, true}).blocks().empty());
        CHECK(Comparison(a, b, {true, true}).blocks().empty());
    }

    void changedWordsAreHighlighted() {
        const Comparison c(u"return price;\n", u"return price * count;\n", {});
        CHECK(c.rows().size() == 1 && c.rows()[0].similar);
        const auto& marks = c.highlights(0);
        CHECK(marks[Left].empty());
        CHECK(marks[Right].size() == 1 && marks[Right][0].begin == 12 && marks[Right][0].end == 20);
    }

    void similarLinesArePaired() {
        const Comparison c(u"int total = 0;\n", u"// something unrelated\nint total = 1;\n", {});
        CHECK(c.rows().size() == 2);
        CHECK(c.rows()[0].left == -1 && c.rows()[1].left == 0 && c.rows()[1].right == 1 && c.rows()[1].similar);
        const Stats s = c.stats();
        CHECK(s.changed == 1 && s.added == 1 && s.removed == 0);
    }

    void unifiedDiffIsCorrect() {
        const Comparison c(u"1\n2\n3\n4\n5\n6\n7\n8\n9\n", u"1\n2\n3\n4\nfive\n6\n7\n8\n9", {});
        CHECK(c.unifiedDiff(u"a", u"b")
              == u"--- a\r\n+++ b\r\n@@ -2,7 +2,7 @@\r\n 2\r\n 3\r\n 4\r\n-5\r\n+five\r\n 6\r\n 7\r\n 8\r\n");
        CHECK(Comparison(u"", u"x\n", {}).unifiedDiff(u"a", u"b") == u"--- a\r\n+++ b\r\n@@ -0,0 +1,1 @@\r\n+x\r\n");
    }

    void encodingsAreDetected() {
        using namespace std::string_literals;
        CHECK(decodeText("a\nb", LineBreak::CrLf).text == u"a\r\nb"
              && decodeText("a\nb", LineBreak::CrLf).description == u"UTF-8, LF");
        CHECK(decodeText("\xEF\xBB\xBFx", LineBreak::CrLf).text == u"x"
              && decodeText("\xEF\xBB\xBFx", LineBreak::CrLf).description == u"UTF-8 BOM, one line");
        CHECK(decodeText("\xFF\xFEh\0i\0"s, LineBreak::CrLf).text == u"hi");
        CHECK(decodeText("\xFE\xFF\0h\0i"s, LineBreak::CrLf).text == u"hi");
        CHECK(decodeText("\xE6\x97\xA5", LineBreak::CrLf).text == u"\x65E5");
        CHECK(decodeText("caf\xE9", LineBreak::CrLf).description == u"ANSI, one line");
        CHECK(decodeText("a\r\nb\nc", LineBreak::CrLf).description == u"UTF-8, mixed line endings");
        CHECK(decodeText("a\0b"s, LineBreak::CrLf).text
              == u"a\xFFFD"
                 u"b");
        CHECK(decodeText("", LineBreak::CrLf).text.empty());
        CHECK(decodeText("\xF0\x9F\x98\x80", LineBreak::CrLf).text == u"\xD83D\xDE00");
        CHECK(decodeText("\x80 caf\xE9", LineBreak::CrLf).text == u"\x20AC caf\xE9");
        for (const char* invalid :
            {"\xC0\xAF", "\xE0\x80\x80", "\xED\xA0\x80", "\xF4\x90\x80\x80", "\xE6\x97", "\x80"}) {
            CHECK(decodeText(invalid, LineBreak::CrLf).description == u"ANSI, one line");
        }
    }

    void textIsConverted() {
        CHECK(decodeText("a\r\nb\rc\n", LineBreak::Lf).text == u"a\nb\nc\n");
        CHECK(withLineBreaks(u"a\r\nb\n", LineBreak::Lf) == u"a\nb\n");
        const std::string utf8 = "a\xC3\xA9\xE6\x97\xA5\xF0\x9F\x98\x80";
        CHECK(toUtf8(u"a\xE9\x65E5\xD83D\xDE00") == utf8);
        CHECK(fromUtf8(utf8) == u"a\xE9\x65E5\xD83D\xDE00");
        CHECK(toUtf8(u"\xD83D!") == "\xEF\xBF\xBD!" && toUtf8(u"\xDE00") == "\xEF\xBF\xBD");
        CHECK(!fromUtf8("\xFF"));
    }

    void charactersAreClassified() {
        std::u16string s = u"AZ[ \xC9\x0416\x03A9\x0130 \xD801\xDC00 \xD801"; // ends with half a pair
        toLower(s);
        CHECK(s == u"az[ \xE9\x0436\x03C9\x0130 \xD801\xDC28 \xD801");
        CHECK(isLetterOrDigit(u'7') && isLetterOrDigit(u'\xE9') && isLetterOrDigit(u'\x65E5'));
        CHECK(!isLetterOrDigit(u'_') && !isLetterOrDigit(u'\x2014') && !isLetterOrDigit(u'\xD801'));
    }

} // namespace

int main() {
    engineMatchesBruteForce();
    engineStaysValidPastTheCostLimit();
    linesAreSplit();
    optionsAreRespected();
    changedWordsAreHighlighted();
    similarLinesArePaired();
    unifiedDiffIsCorrect();
    encodingsAreDetected();
    charactersAreClassified();
    textIsConverted();
    return reportChecks();
}
