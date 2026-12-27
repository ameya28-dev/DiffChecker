#ifndef DIFFCHECKER_CORE_DIFF_ENGINE_HPP
#define DIFFCHECKER_CORE_DIFF_ENGINE_HPP

#include <span>
#include <vector>

// For each item: true if it has no match on the other side.
struct DiffFlags {
    std::vector<bool> left;
    std::vector<bool> right;
};

// Compares two id sequences (equal ids mean equal items) with Myers' O(ND)
// algorithm in linear memory. The result is always a valid diff. It is minimal
// unless the inputs are so different that the search cost limit is reached.
DiffFlags diffIds(std::span<const int> left, std::span<const int> right);

#endif // DIFFCHECKER_CORE_DIFF_ENGINE_HPP
