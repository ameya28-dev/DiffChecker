#ifndef DIFFCHECKER_CORE_HIGHLIGHTER_HPP
#define DIFFCHECKER_CORE_HIGHLIGHTER_HPP

#include <memory>
#include <vector>

#include "core/comparison.hpp"
#include "core/languages.hpp"

// Finds the comments, keywords and so on in a text. It reads the text from the top, but only as far as it is asked.
class Highlighter {
public:
    Highlighter(); // for plain text
    Highlighter(const TextLines& text, const Language& language); // keeps a copy of the text
    Highlighter(Highlighter&& other) noexcept;
    Highlighter& operator=(Highlighter&& other) noexcept;
    ~Highlighter();

    // Sets `styles` to the style of each of the first `count` characters of a line, or to nothing for plain text.
    void styleLine(int line, size_t count, std::vector<TextStyle>& styles);

private:
    class Document;
    std::unique_ptr<Document> document_; // null for plain text
};

#endif // DIFFCHECKER_CORE_HIGHLIGHTER_HPP
