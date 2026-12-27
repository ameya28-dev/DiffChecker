#include "core/highlighter.hpp"

#include <ILexer.h>
#include <LexerModule.h>
#include <algorithm>
#include <array>
#include <string>
#include <string_view>

#include "core/text_decoding.hpp"
#include "core/unicode.hpp"

namespace {

    constexpr int kUtf8CodePage = 65001, kBaseFoldLevel = 0x400;
    constexpr size_t kLinesAtOnce = 1000;

    struct LexerRelease {
        void operator()(Scintilla::ILexer5* const lexer) const {
            lexer->Release();
        }
    };

    // Lexilla describes most styles with tags, such as "literal string multiline raw".
    TextStyle styleForTags(const std::string_view tags) {
        const auto has = [&](const std::string_view word) { return tags.find(word) != std::string_view::npos; };
        if (has("comment")) {
            return TextStyle::Comment;
        }
        if (has("preprocessor")) {
            return TextStyle::Directive;
        }
        if (has("numeric") || has("number")) {
            return TextStyle::Number;
        }
        if (has("literal")) {
            return TextStyle::String;
        }
        if (has("keyword") || has("tag")) {
            return TextStyle::Keyword;
        }
        return has("attribute") ? TextStyle::Name : TextStyle::Plain;
    }

    size_t utf8Length(const unsigned char first) {
        return first < 0x80 ? 1 : first < 0xE0 ? 2 : first < 0xF0 ? 3 : 4;
    }

} // namespace

// The text as Lexilla wants it: UTF-8, with one style number for each byte.
class Highlighter::Document final : public Scintilla::IDocument {
public:
    Document(const TextLines& text, const Language& language) : lexer_(language.lexer->Create()) {
        for (int i = 0; i < text.count(); ++i) {
            lineStarts_.push_back(text_.size());
            text_ += toUtf8(text.line(i));
            text_ += '\n';
        }
        lineStarts_.push_back(text_.size());
        numbers_.resize(text_.size());
        lineStates_.resize(lineStarts_.size());

        for (const Language::Property& property : language.properties) {
            lexer_->PropertySet(property.name, property.value);
        }
        for (size_t i = 0; i < language.words.size(); ++i) {
            if (language.words[i]) {
                lexer_->WordListSet(static_cast<int>(i), language.words[i]);
            }
        }
        const int named = std::min(lexer_->NamedStyles(), static_cast<int>(meanings_.size()));
        for (int i = 0; i < named; ++i) {
            if (const char* const tags = lexer_->TagsOfStyle(i)) {
                meanings_[static_cast<size_t>(i)] = styleForTags(tags);
            }
        }
        for (const Language::StyleRule& rule : language.rules) {
            meanings_[static_cast<size_t>(rule.number)] = rule.style;
        }
    }

    void readTo(const size_t line) {
        const size_t lines = lineStarts_.size() - 1;
        if (line < linesRead_ || linesRead_ >= lines) {
            return;
        }
        const size_t end  = std::min(std::max(line + 1, linesRead_ + kLinesAtOnce), lines);
        const size_t from = lineStarts_[linesRead_], to = lineStarts_[end];
        const int before = from > 0 ? static_cast<unsigned char>(numbers_[from - 1]) : 0;
        linesRead_       = end;
        lexer_->Lex(from, static_cast<Sci_Position>(to - from), before, this);
    }

    [[nodiscard]] TextStyle styleAt(const size_t position) const {
        return meanings_[static_cast<unsigned char>(numbers_[position])];
    }

    [[nodiscard]] size_t characterLength(const size_t position) const { // in bytes
        return utf8Length(static_cast<unsigned char>(text_[position]));
    }

    [[nodiscard]] size_t lineStart(const int line) const {
        return lineStarts_[static_cast<size_t>(line)];
    }

    // What lexers call. They can ask for positions and lines outside the text.
    [[nodiscard]] int SCI_METHOD Version() const override {
        return Scintilla::dvRelease4;
    }

    void SCI_METHOD SetErrorStatus(int) override {}

    [[nodiscard]] Sci_Position SCI_METHOD Length() const override {
        return static_cast<Sci_Position>(text_.size());
    }

    void SCI_METHOD GetCharRange(
        char* const buffer, const Sci_Position position, const Sci_Position length) const override {
        for (Sci_Position i = 0; i < length; ++i) {
            buffer[i] = isInside(position + i) ? text_[static_cast<size_t>(position + i)] : '\0';
        }
    }

    [[nodiscard]] char SCI_METHOD StyleAt(const Sci_Position position) const override {
        return isInside(position) ? numbers_[static_cast<size_t>(position)] : '\0';
    }

    [[nodiscard]] Sci_Position SCI_METHOD LineFromPosition(const Sci_Position position) const override {
        if (position <= 0) {
            return 0;
        }
        const auto after = std::upper_bound(lineStarts_.begin(), lineStarts_.end(), static_cast<size_t>(position));
        return after - lineStarts_.begin() - 1;
    }

    [[nodiscard]] Sci_Position SCI_METHOD LineStart(const Sci_Position line) const override {
        if (line < 0) {
            return 0;
        }
        return hasLine(line) ? static_cast<Sci_Position>(lineStarts_[static_cast<size_t>(line)]) : Length();
    }

    // Where the line break is, or the end of the text after the last one.
    [[nodiscard]] Sci_Position SCI_METHOD LineEnd(const Sci_Position line) const override {
        const Sci_Position next = LineStart(line + 1);
        return next > LineStart(line) ? next - 1 : next;
    }

    // Levels are for folding, which is not used.
    [[nodiscard]] int SCI_METHOD GetLevel(Sci_Position) const override {
        return kBaseFoldLevel;
    }

    int SCI_METHOD SetLevel(Sci_Position, int) override {
        return kBaseFoldLevel;
    }

    [[nodiscard]] int SCI_METHOD GetLineState(const Sci_Position line) const override {
        return hasLine(line) ? lineStates_[static_cast<size_t>(line)] : 0;
    }

    int SCI_METHOD SetLineState(const Sci_Position line, const int state) override {
        const int old = GetLineState(line);
        if (hasLine(line)) {
            lineStates_[static_cast<size_t>(line)] = state;
        }
        return old;
    }

    void SCI_METHOD StartStyling(const Sci_Position position) override {
        next_ = static_cast<size_t>(std::max<Sci_Position>(0, position));
    }

    bool SCI_METHOD SetStyleFor(const Sci_Position length, const char style) override {
        for (Sci_Position i = 0; i < length && next_ < numbers_.size(); ++i) {
            numbers_[next_++] = style;
        }
        return true;
    }

    bool SCI_METHOD SetStyles(const Sci_Position length, const char* const styles) override {
        for (Sci_Position i = 0; i < length && next_ < numbers_.size(); ++i) {
            numbers_[next_++] = styles[i];
        }
        return true;
    }

    void SCI_METHOD DecorationSetCurrentIndicator(int) override {}

    void SCI_METHOD DecorationFillRange(Sci_Position, int, Sci_Position) override {}

    void SCI_METHOD ChangeLexerState(Sci_Position, Sci_Position) override {}

    [[nodiscard]] int SCI_METHOD CodePage() const override {
        return kUtf8CodePage;
    }

    [[nodiscard]] bool SCI_METHOD IsDBCSLeadByte(char) const override {
        return false;
    }

    const char* SCI_METHOD BufferPointer() override {
        return text_.c_str();
    }

    int SCI_METHOD GetLineIndentation(const Sci_Position line) override {
        int columns = 0;
        for (Sci_Position i = LineStart(line); i < LineEnd(line); ++i) {
            const char c = text_[static_cast<size_t>(i)];
            if (c != ' ' && c != '\t') {
                break;
            }
            columns += c == '\t' ? kTabWidth - columns % kTabWidth : 1;
        }
        return columns;
    }

    [[nodiscard]] Sci_Position SCI_METHOD GetRelativePosition(
        const Sci_Position start, const Sci_Position characters) const override {
        Sci_Position position = start;
        for (Sci_Position i = 0; i < characters; ++i) {
            if (!isInside(position)) {
                return -1;
            }
            position += static_cast<Sci_Position>(utf8Length(byteAt(position)));
        }
        for (Sci_Position i = 0; i > characters; --i) {
            do {
                --position;
            } while (isInside(position) && (byteAt(position) & 0xC0) == 0x80);
            if (position < 0) {
                return -1;
            }
        }
        return position;
    }

    [[nodiscard]] int SCI_METHOD GetCharacterAndWidth(
        const Sci_Position position, Sci_Position* const width) const override {
        int character      = 0;
        Sci_Position bytes = 1;
        if (isInside(position)) {
            const int first = byteAt(position);
            bytes           = static_cast<Sci_Position>(utf8Length(byteAt(position)));
            character       = bytes == 1 ? first : first & (0x7F >> bytes);
            for (Sci_Position i = 1; i < bytes && isInside(position + i); ++i) {
                character = character << 6 | (byteAt(position + i) & 0x3F);
            }
        }
        if (width) {
            *width = bytes;
        }
        return character;
    }

private:
    [[nodiscard]] bool isInside(const Sci_Position position) const {
        return position >= 0 && static_cast<size_t>(position) < text_.size();
    }

    [[nodiscard]] bool hasLine(const Sci_Position line) const {
        return line >= 0 && static_cast<size_t>(line) < lineStarts_.size();
    }

    [[nodiscard]] unsigned char byteAt(const Sci_Position position) const {
        return static_cast<unsigned char>(text_[static_cast<size_t>(position)]);
    }

    std::unique_ptr<Scintilla::ILexer5, LexerRelease> lexer_;
    std::string text_; // every line ends with '\n'
    std::vector<size_t> lineStarts_; // and then the end of the text
    std::vector<char> numbers_; // the lexer's style number for each byte
    std::vector<int> lineStates_; // what the lexer remembers about each line
    std::array<TextStyle, 256> meanings_{}; // of each style number
    size_t next_      = 0; // the next byte to be given a style
    size_t linesRead_ = 0;
};

Highlighter::Highlighter()                                        = default;
Highlighter::Highlighter(Highlighter&& other) noexcept            = default;
Highlighter& Highlighter::operator=(Highlighter&& other) noexcept = default;
Highlighter::~Highlighter()                                       = default;

Highlighter::Highlighter(const TextLines& text, const Language& language)
    : document_(language.lexer ? std::make_unique<Document>(text, language) : nullptr) {}

void Highlighter::styleLine(const int line, const size_t count, std::vector<TextStyle>& styles) {
    styles.clear();
    if (!document_) {
        return;
    }
    document_->readTo(static_cast<size_t>(line));
    size_t position = document_->lineStart(line);
    while (styles.size() < count) {
        const TextStyle current = document_->styleAt(position);
        const size_t bytes      = document_->characterLength(position);
        styles.push_back(current);
        if (bytes == 4 && styles.size() < count) { // two UTF-16 units
            styles.push_back(current);
        }
        position += bytes;
    }
}
