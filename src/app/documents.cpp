#include "app/documents.hpp"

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

std::u16string comparisonStatus(const Comparison& comparison, const int currentBlock, const Options& options) {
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
    return s;
}
