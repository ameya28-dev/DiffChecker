#include <algorithm>
#include <iterator>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "check.hpp"
#include "core/comparison.hpp"
#include "core/diff_engine.hpp"
#include "core/highlighter.hpp"
#include "core/languages.hpp"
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
        const TextLines lines(u"ab\r\n\rc", false);
        CHECK(lines.start(1) == 4 && lines.start(2) == 5);
        CHECK(lines.lineAt(0) == 0 && lines.lineAt(3) == 0 && lines.lineAt(4) == 1 && lines.lineAt(99) == 2);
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

    // One letter for the style of each character, with lines separated by '/'.
    std::string stylesOf(const std::u16string& text, const std::u16string& file) {
        const TextLines lines(text, false);
        const Language* const language = languageOfFile(file);
        Highlighter highlighter(lines, language ? *language : plainText());
        std::vector<TextStyle> styles;
        std::string out;
        for (int i = 0; i < lines.count(); ++i) {
            highlighter.styleLine(i, lines.line(i).size(), styles);
            out += i > 0 ? "/" : "";
            for (const TextStyle style : styles) {
                out += ".cknsdp"[static_cast<size_t>(style)];
            }
        }
        return out;
    }

    void codeIsHighlighted() {
        // In stylesOf: c comment, k keyword, n name, s string, d number, p directive.
        CHECK(stylesOf(u"if (x) /* a\nb */ int y = 10;", u"a.cpp") == "kk.....cccc/cccc.nnn.....dd.");
        CHECK(stylesOf(u"#if 0\nreturn R\"(a\nb)\";\n#endif", u"a.h") == "ppppp/kkkkkk.ssss/sss./pppppp");
        CHECK(stylesOf(u"def f(): # a\n    return 'b'", u"A.PY") == "kkk.n....ccc/....kkkkkk.sss");
        CHECK(stylesOf(u"let a = `x\ny`; // b", u"a.ts") == "kkk.....ss/ss..cccc");
        CHECK(stylesOf(u"{\"a\": [1, true]} // b", u"a.json") == ".nnn...d..kkkk...cccc");
        CHECK(stylesOf(u"a: true # b\n- c: 12", u"a.yml") == "n.kkkkkkccc/nnn.ddd");
        CHECK(stylesOf(u"[a]\nb = \"c\" # d", u"a.toml") == "kkk/n...sss.ccc");
        CHECK(stylesOf(u"# a\nb `c`", u"README.md") == "kkk/..sss");
        CHECK(stylesOf(u"for a in $b; do # c", u"a.sh") == "kkk...kk.nn..kk.ccc");
        CHECK(stylesOf(u"set(A \"b\") # c", u"CMakeLists.txt") == "kkk...sss..ccc");
        CHECK(stylesOf(u"<a b=\"c\">d</a>", u"a.html") == "kkknksssk.kkkk");
        CHECK(stylesOf(u"int x;", u"a.txt").empty());
        CHECK(stylesOf(u"", u"a.cpp").empty());
    }

    // Positions in UTF-16 and UTF-8 differ here. The text ends with half of a surrogate pair.
    void highlightsFollowUnicode() {
        CHECK(stylesOf(u"\"\xE9\x65E5\xD83D\xDE00\" 1 // \xD83D", u"a.cpp") == "ssssss.d.cccc");
    }

    // The text is read in parts, whatever order the lines are asked for.
    void highlightsCarryOverParts() {
        std::u16string text = u"/*\n";
        for (int i = 0; i < 5000; ++i) {
            text += u"int\n";
        }
        text += u"*/ int";
        const TextLines lines(text, false);
        Highlighter highlighter(lines, *languageOfFile(u"a.cpp"));
        std::vector<TextStyle> styles;
        highlighter.styleLine(10, 3, styles);
        CHECK(styles == std::vector(3, TextStyle::Comment));
        highlighter.styleLine(5001, 6, styles);
        CHECK(styles[1] == TextStyle::Comment && styles[3] == TextStyle::Name);
        highlighter.styleLine(4000, 1, styles);
        CHECK(styles == std::vector(1, TextStyle::Comment));
    }

    // Every lexer must cope with any text, and with being asked for it in parts.
    void everyLanguageReadsAnyText() {
        std::mt19937 random(1); // NOLINT(cert-msc51-cpp): the same text every time
        constexpr std::u16string_view kPieces[] = {u"\n", u"\n", u" ", u"\t", u"\"", u"'", u"`", u"\\", u"/", u"*",
            u"#", u"<", u">", u"<?php ", u"?>", u"<script>", u"{", u"}", u"(", u")", u"[", u"]", u"$", u"@", u"-",
            u"---", u"=", u":", u"%", u"&", u"|", u"R\"(", u"<<EOF", u"EOF", u"if", u"def", u"return", u"12", u"0x",
            u"a", u"\xE9", u"\x65E5", u"\xD83D\xDE00", u"\xD83D", u"\x01"};
        std::u16string text;
        for (int i = 0; i < 20000; ++i) {
            text += kPieces[random() % std::size(kPieces)];
        }
        const TextLines lines(text, false);
        std::vector<TextStyle> styles;
        for (const Language& language : allLanguages()) {
            Highlighter highlighter(lines, language);
            for (int i = 0; i < lines.count(); ++i) {
                highlighter.styleLine(i, lines.line(i).size(), styles);
                CHECK(styles.size() == (language.lexer ? lines.line(i).size() : 0));
            }
        }
    }

    void languagesAreRecognized() {
        const auto file = [](const std::u16string_view path) {
            const Language* const language = languageOfFile(path);
            return language ? language->name : u"none";
        };
        CHECK(file(u"C:\\a.b\\Main.CPP") == u"C++" && file(u"/a.py/x.c") == u"C" && file(u"a.d.ts") == u"TypeScript");
        CHECK(file(u"/a/CMakeLists.txt") == u"CMake" && file(u"Makefile") == u"Makefile"
              && file(u"a.txt") == u"Plain text");
        CHECK(file(u"") == u"none" && file(u"a") == u"none" && file(u"a.") == u"none" && file(u"cpp") == u"none"
              && file(u"a.zzz") == u"none");
        const auto text = [](const std::u16string& s) {
            const Language* const language = languageOfText(TextLines(s, false));
            return language ? language->name : u"none";
        };
        CHECK(text(u"#!/usr/bin/env -S python3.12 -u\n") == u"Python" && text(u"#! /bin/sh") == u"Shell");
        CHECK(text(u"#!") == u"none" && text(u"#!/bin/unknown") == u"none");
        CHECK(text(u"// a\n\n#include <print>\n") == u"C++" && text(u"\n<!DOCTYPE html>") == u"HTML");
        CHECK(text(u"{\n  \"a\": 1\n}") == u"JSON" && text(u"[{") == u"JSON" && text(u"{ a }") == u"none");
        CHECK(text(u"--- a\n+++ b\n") == u"Diff" && text(u"--- a\nb") == u"none" && text(u"<?xml version") == u"XML");
        CHECK(text(u"x = 1\ndef f(a):\n") == u"Python" && text(u"def f(a)\nend") == u"none");
        CHECK(text(u"") == u"none" && text(u"some words") == u"none");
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
    codeIsHighlighted();
    highlightsFollowUnicode();
    highlightsCarryOverParts();
    everyLanguageReadsAnyText();
    languagesAreRecognized();
    textIsConverted();
    return reportChecks();
}
