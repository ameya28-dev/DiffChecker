#include "app/documents.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

#include "core/unicode.hpp"

void Documents::loaded(const Side side, std::u16string path, std::u16string description) {
    documents_[side] = {std::move(path), std::move(description), false};
}

bool Documents::edited(const Side side, const bool nowEmpty) {
    Document& document = documents_[side];
    if (document.path.empty() || (!nowEmpty && document.edited)) {
        return false;
    }
    document.edited = !nowEmpty;
    if (nowEmpty) {
        document.path.clear();
    }
    return true;
}

void Documents::swapSides() {
    std::swap(documents_[Left], documents_[Right]);
}

std::u16string Documents::label(const Side side) const {
    const Document& document = documents_[side];
    std::u16string s         = side == Left ? u"Original: " : u"Changed: ";
    if (document.path.empty()) {
        s += u"paste text, or drop a file here";
    } else {
        s += document.path + (document.edited ? u" (edited here)" : u"") + u"   (" + document.description + u")";
    }
    return s;
}

std::u16string Documents::unifiedDiff(const Comparison& comparison) const {
    const std::u16string &left = documents_[Left].path, &right = documents_[Right].path;
    return comparison.unifiedDiff(left.empty() ? u"original" : left, right.empty() ? u"changed" : right);
}

std::vector<std::u16string> Documents::languageChoices() {
    std::vector<std::u16string> choices{u"Detect language"};
    std::ranges::transform(allLanguages(), std::back_inserter(choices),
        [](const Language& language) { return std::u16string(language.name); });
    return choices;
}

void Documents::chooseLanguage(const int choice) {
    language_ = choice > 0 ? &allLanguages()[static_cast<size_t>(choice - 1)] : nullptr;
}

std::array<const Language*, 2> Documents::languages(const TextLines& left, const TextLines& right) const {
    if (language_) {
        return {language_, language_};
    }
    std::array<const Language*, 2> found{};
    for (const Side side : {Left, Right}) {
        found[side] = languageOfFile(documents_[side].path);
        if (!found[side]) {
            found[side] = languageOfText(side == Left ? left : right);
        }
    }
    // Two versions of a text are most likely in the same language.
    const Language* const either = found[Left] ? found[Left] : found[Right] ? found[Right] : &plainText();
    return {found[Left] ? found[Left] : either, found[Right] ? found[Right] : either};
}

std::u16string Documents::foundLanguage(const TextLines& left, const TextLines& right) const {
    const auto [first, second] = languages(left, right);
    if (language_ || (first == &plainText() && second == &plainText())) {
        return {};
    }
    std::u16string s(first->name);
    if (first != second) {
        s += u" and ";
        s += second->name;
    }
    return s;
}

std::u16string editingStatus(const std::u16string_view language) {
    std::u16string s(language);
    if (!s.empty()) {
        s += u"   |   "; // the language comes first, because a small window cuts off the end
    }
    return s + kEditingStatus;
}

std::u16string comparisonStatus(
    const Comparison& comparison, const int currentBlock, const Options& options, const std::u16string_view language) {
    std::u16string s;
    if (comparison.blocks().empty()) {
        s = u"No line differences";
    } else {
        const Stats stats = comparison.stats();
        const int count   = static_cast<int>(comparison.blocks().size());
        s                 = u"Difference " + decimal(currentBlock + 1) + u" of " + decimal(count);
        s += u"   |   Lines: " + decimal(stats.changed) + u" changed, ";
        s += decimal(stats.removed) + u" removed, " + decimal(stats.added) + u" added";
    }
    if (options.ignoreWhitespace || options.ignoreCase) {
        s += u", ignoring ";
        s += !options.ignoreCase ? u"whitespace" : !options.ignoreWhitespace ? u"case" : u"whitespace and case";
    }
    const TextLines &left = comparison.text(Left), &right = comparison.text(Right);
    if (left.count() > 0 && right.count() > 0 && left.endsWithNewline() != right.endsWithNewline()) {
        s += u"   |   Only one text ends with a line break";
    }
    if (!language.empty()) {
        s += u"   |   ";
        s += language;
    }
    return s;
}
