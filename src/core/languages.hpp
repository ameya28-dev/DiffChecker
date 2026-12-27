#ifndef DIFFCHECKER_CORE_LANGUAGES_HPP
#define DIFFCHECKER_CORE_LANGUAGES_HPP

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

#include "core/comparison.hpp"

namespace Lexilla {
    class LexerModule;
}

// What a piece of text is, for choosing its colour.
enum class TextStyle : std::uint8_t {
    Plain,
    Comment,
    Keyword,
    Name, // types, definitions, keys, attributes
    String,
    Number,
    Directive, // preprocessor lines, decorators, macros
};

// A language, and how to set up the Lexilla lexer that reads it.
struct Language {
    struct Property {
        const char* name;
        const char* value;
    };

    struct StyleRule { // the lexer's number for a style, and what it means here
        int number;
        TextStyle style;
    };

    std::u16string_view name;
    std::u16string_view files; // extensions, and whole file names after a '/', all lowercase
    std::u16string_view programs; // what a "#!" line can name
    const Lexilla::LexerModule* lexer = nullptr; // null for plain text
    std::array<const char*, 5> words{}; // the lexer's word lists, in its own order
    std::span<const Property> properties{};
    std::span<const StyleRule> rules{}; // only where the lexer does not describe a style well enough itself
};

// Every language, in the order to offer them. The first one is plain text.
std::span<const Language> allLanguages();

const Language& plainText();

// These return null when they cannot tell.
const Language* languageOfFile(std::u16string_view path);
const Language* languageOfText(const TextLines& text); // only recognises unmistakable signs

#endif // DIFFCHECKER_CORE_LANGUAGES_HPP
