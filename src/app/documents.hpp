#ifndef DIFFCHECKER_APP_DOCUMENTS_HPP
#define DIFFCHECKER_APP_DOCUMENTS_HPP

#include <array>
#include <string>
#include <vector>

#include "core/comparison.hpp"
#include "core/languages.hpp"

inline constexpr char16_t kEditingStatus[] =
    u"Paste or open two texts, then press Compare (F5). Files are only read, never changed.";
inline constexpr char16_t kCopiedStatus[]    = u"Copied the differences to the clipboard in unified diff format.";
inline constexpr char16_t kNotCopiedStatus[] = u"Could not copy. Another program may be using the clipboard.";

// Where the text on each side came from.
class Documents {
public:
    // `description` is the encoding and line endings.
    void loaded(Side side, std::u16string path, std::u16string description);

    // Call after the user changes the text of a side. Returns whether its label changed.
    bool edited(Side side, bool nowEmpty);

    void swapSides();

    // False for pasted text.
    bool hasFile(Side side) const {
        return !documents_[side].path.empty();
    }

    std::u16string label(Side side) const;
    std::u16string unifiedDiff(const Comparison& comparison) const;

    // What to offer for colouring the text: finding the language from the files, then every language.
    static std::vector<std::u16string> languageChoices();
    void chooseLanguage(int choice);
    std::array<const Language*, 2> languages(const TextLines& left, const TextLines& right) const; // never null

    // The languages found from the files. Empty if there are none, or if the user chose one.
    std::u16string foundLanguage(const TextLines& left, const TextLines& right) const;

private:
    struct Document {
        std::u16string path; // empty for pasted text
        std::u16string description;
        bool edited = false;
    };

    std::array<Document, 2> documents_;
    const Language* language_ = nullptr; // null to find it from the files
};

// What to say while the user edits the texts. `language` can be empty.
std::u16string editingStatus(std::u16string_view language);

// One line about a comparison. `currentBlock` is the difference the user is at. `language` can be empty.
std::u16string comparisonStatus(
    const Comparison& comparison, int currentBlock, const Options& options, std::u16string_view language = {});

#endif // DIFFCHECKER_APP_DOCUMENTS_HPP
