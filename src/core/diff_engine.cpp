#include "core/diff_engine.hpp"

#include <utility>

namespace {

    constexpr int kCostLimit = 1024;
    constexpr int kNone      = -0x40000000; // forward path that has left the grid
    constexpr int kFar       = 0x40000000; // backward path that has left the grid

    class Differ {
    public:
        Differ(const std::span<const int> a, const std::span<const int> b)
            : a_(a.data()), b_(b.data()), n_(static_cast<int>(a.size())), m_(static_cast<int>(b.size())),
              forward_(a.size() + b.size() + 5), backward_(a.size() + b.size() + 5) {
            flags_.left.assign(a.size(), false);
            flags_.right.assign(b.size(), false);
        }

        DiffFlags run() && {
            solve(0, n_, 0, m_);
            return std::move(flags_);
        }

    private:
        struct Point {
            int x, y;
        };

        // Diagonals are numbered k = x - y, from -m to n.
        [[nodiscard]] size_t slot(const int k) const {
            const int index = k + m_ + 2;
            return static_cast<size_t>(index);
        }

        int& fwd(const int k) {
            return forward_[slot(k)];
        }

        int& bwd(const int k) {
            return backward_[slot(k)];
        }

        void solve(int a0, int a1, int b0, int b1) {
            for (;;) {
                while (a0 < a1 && b0 < b1 && a_[a0] == b_[b0]) {
                    ++a0, ++b0;
                }
                while (a0 < a1 && b0 < b1 && a_[a1 - 1] == b_[b1 - 1]) {
                    --a1, --b1;
                }
                if (a0 == a1) {
                    for (; b0 < b1; ++b0) {
                        flags_.right[static_cast<size_t>(b0)] = true;
                    }
                    return;
                }
                if (b0 == b1) {
                    for (; a0 < a1; ++a0) {
                        flags_.left[static_cast<size_t>(a0)] = true;
                    }
                    return;
                }
                const Point split = findSplit(a0, a1, b0, b1);
                solve(a0, split.x, b0, split.y);
                a0 = split.x;
                b0 = split.y;
            }
        }

        // Searches from both corners at once and returns a point where the two paths meet.
        Point findSplit(int a0, int a1, int b0, int b1) {
            const int kLow = a0 - b1, kHigh = a1 - b0;
            const int kStart = a0 - b0, kEnd = a1 - b1;
            const bool odd     = ((kStart - kEnd) & 1) != 0;
            const auto outside = [&](const int x, const int k) { return x < a0 || x > a1 || x - k < b0 || x - k > b1; };
            int fMin = kStart, fMax = kStart, bMin = kEnd, bMax = kEnd;
            fwd(kStart) = a0;
            bwd(kEnd)   = a1;

            for (int cost = 1;; ++cost) {
                Point best{a0, b0};
                int bestSum = kNone;

                if (fMin > kLow) {
                    fwd(--fMin - 1) = kNone;
                } else {
                    ++fMin;
                }
                if (fMax < kHigh) {
                    fwd(++fMax + 1) = kNone;
                } else {
                    --fMax;
                }
                for (int k = fMax; k >= fMin; k -= 2) {
                    int x = fwd(k - 1) >= fwd(k + 1) ? fwd(k - 1) + 1 : fwd(k + 1);
                    if (outside(x, k)) {
                        fwd(k) = kNone;
                        continue;
                    }
                    while (x < a1 && x - k < b1 && a_[x] == b_[x - k]) {
                        ++x;
                    }
                    fwd(k) = x;
                    if (odd && k >= bMin && k <= bMax && bwd(k) <= x) {
                        return {x, x - k};
                    }
                    if (2 * x - k > bestSum) {
                        bestSum = 2 * x - k;
                        best    = {x, x - k};
                    }
                }

                if (bMin > kLow) {
                    bwd(--bMin - 1) = kFar;
                } else {
                    ++bMin;
                }
                if (bMax < kHigh) {
                    bwd(++bMax + 1) = kFar;
                } else {
                    --bMax;
                }
                for (int k = bMax; k >= bMin; k -= 2) {
                    int x = bwd(k - 1) < bwd(k + 1) ? bwd(k - 1) : bwd(k + 1) - 1;
                    if (outside(x, k)) {
                        bwd(k) = kFar;
                        continue;
                    }
                    while (x > a0 && x - k > b0 && a_[x - 1] == b_[x - k - 1]) {
                        --x;
                    }
                    bwd(k) = x;
                    if (!odd && k >= fMin && k <= fMax && x <= fwd(k)) {
                        return {x, x - k};
                    }
                }

                // Too different: settle for the path that got furthest.
                if (cost >= kCostLimit && bestSum > kNone) {
                    return best;
                }
            }
        }

        const int* a_;
        const int* b_;
        int n_, m_;
        std::vector<int> forward_, backward_;
        DiffFlags flags_;
    };

} // namespace

DiffFlags diffIds(const std::span<const int> left, const std::span<const int> right) {
    return Differ(left, right).run();
}
