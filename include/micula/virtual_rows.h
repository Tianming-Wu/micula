#pragma once

#include <cwctype>
#include <string>
#ifdef _WIN32
#include "platform.h"
#endif

#include <algorithm>
#include <cmath>
#include <vector>

namespace micula {

// Uniform lists need only a count and a stride. Allocate prefix offsets when heights differ.
class VirtualRows {
public:
    void Reset(int count, float height) {
        count_ = (std::max)(0, count);
        stride_ = (std::max)(1.f, height);
        offsets_.clear();
        defaults_.clear();
        extra_ = 0;
    }
    void Clear() { Reset(0, 1); }
    void Append(float height) {
        height = (std::max)(1.f, height);
        if (!count_)
            stride_ = height;
        if (offsets_.empty() && height != stride_) {
            offsets_.reserve(count_ + 2);
            for (int i = 0; i <= count_; ++i)
                offsets_.push_back(i * stride_);
        }
        if (!offsets_.empty())
            offsets_.push_back(offsets_.back() + height);
        if (!defaults_.empty())
            defaults_.push_back(defaults_.back());
        ++count_;
    }
    // Mixed lists store one DIP per flexible row in the base index. The
    // prefix count supplies the rest without rebuilding offsets during a resize.
    void AppendDefault() {
        if (defaults_.empty())
            defaults_.resize(count_ + 1);
        Append(1);
        ++defaults_.back();
    }
    void SetDefaultHeight(float height) { extra_ = (std::max)(1.f, height) - 1; }
    bool UsesDefault(int i) const { return !defaults_.empty() && defaults_[i + 1] != defaults_[i]; }
    int Count() const { return count_; }
    float Top(int i) const {
        float base = offsets_.empty() ? i * stride_ : offsets_[i];
        return defaults_.empty() ? base : base + defaults_[i] * extra_;
    }
    float Height(int i) const { return Top(i + 1) - Top(i); }
    float Extent() const { return Top(count_); }
    int At(float y) const {
        if (y < 0)
            return -1;
        if (y >= Extent())
            return count_;
        if (!defaults_.empty()) {
            int lo = 0, hi = count_;
            while (hi - lo > 1) {
                int mid = lo + (hi - lo) / 2;
                if (Top(mid) <= y)
                    lo = mid;
                else
                    hi = mid;
            }
            return lo;
        }
        if (offsets_.empty())
            return int(y / stride_);
        return int(std::upper_bound(offsets_.begin(), offsets_.end(), y) - offsets_.begin()) - 1;
    }

    // Visit the viewport, destination and nearby rows once each. Disjoint jumps skip the gap.
    template <class Visit>
    void Predict(float top, float target, float viewport, bool down, float ahead, float behind, Visit visit) const {
        if (viewport <= 0 || !count_)
            return;
        struct Range {
            int first, last;
        };
        auto range = [&](float start, float end) {
            int last = At(end);
            if (last < 0)
                last = 0;
            else if (last < count_ && Top(last) < end)
                ++last;
            return Range{(std::max)(0, At(start)), last};
        };
        auto current = range(top, top + viewport);
        auto destination = range(target, target + viewport);
        auto contains = [](Range r, int i) { return i >= r.first && i < r.last; };
        for (int i = current.first; i < current.last; ++i)
            visit(i);
        for (int i = destination.first; i < destination.last; ++i)
            if (!contains(current, i))
                visit(i);
        float lead = viewport * (std::max)(0.f, ahead), trail = viewport * (std::max)(0.f, behind);
        auto buffer = range(top - (down ? trail : lead), top + viewport + (down ? lead : trail));
        auto before = [&] {
            for (int i = current.first - 1; i >= buffer.first; --i)
                if (!contains(destination, i))
                    visit(i);
        };
        auto after = [&] {
            for (int i = current.last; i < buffer.last; ++i)
                if (!contains(destination, i))
                    visit(i);
        };
        if (down) {
            after();
            before();
        } else {
            before();
            after();
        }
    }

private:
    int count_ = 0;
    float stride_ = 1;
    std::vector<float> offsets_;
    std::vector<int> defaults_;
    float extra_ = 0;
};

} // namespace micula

namespace micula::detail {
inline bool RowPrefix(const std::wstring &name,const std::wstring &query) {
#ifdef _WIN32
    return CompareStringOrdinal(name.data(),int(query.size()),query.data(),int(query.size()),TRUE)==CSTR_EQUAL;
#else
    return name.size()>=query.size() && std::equal(query.begin(),query.end(),name.begin(),
        [](wchar_t a,wchar_t b){return std::towlower(a)==std::towlower(b);});
#endif
}
}
