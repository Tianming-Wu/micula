// Micula / chart_data.h - ordered numeric time series, independent of widgets.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <deque>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace micula {

struct ChartPoint { double x, y; };

struct ChartRange {
    double min = 0, max = 0;
    bool logarithmic = false;             // requires fixed positive endpoints
    bool Fixed() const { return max > min && std::isfinite(max - min) && (!logarithmic || min > 0); }
    double Fraction(double value) const {
        if (!logarithmic) return (value - min) / (max - min);
        if (value <= 0) return -1;
        return (std::log(value) - std::log(min)) / (std::log(max) - std::log(min));
    }
    double At(double t) const {
        if (t == 0) return min;
        if (t == 1) return max;
        if (logarithmic) return std::exp(std::log(min) + t * (std::log(max) - std::log(min)));
        return min + t * (max - min);
    }
};

struct ChartQuery {
    ChartRange x;
    size_t columns;     // plot width in DIPs
    bool reduce;        // allow first/min/max/last aggregation
    bool operator==(const ChartQuery &b) const {
        return x.min == b.x.min && x.max == b.x.max && x.logarithmic == b.x.logarithmic &&
               columns == b.columns && reduce == b.reduce;
    }
};

// Query and completion run on the UI thread. A remote provider can dispatch
// work and post the completion back. Each view owns its own request lifetime.
class ChartDataSource {
public:
    using Points = std::vector<ChartPoint>;
    using Reply = std::function<void(Points)>;
    using Listener = std::function<void()>;
    virtual ~ChartDataSource() = default;
    virtual ChartRange Domain() const = 0;
    virtual void Query(ChartQuery query, Reply reply) = 0;
    void Subscribe(const std::shared_ptr<Listener> &listener) {
        Prune();
        listeners_.push_back(listener);
    }

protected:
    ChartDataSource() = default;
    ChartDataSource(const ChartDataSource &) = delete;
    ChartDataSource &operator=(const ChartDataSource &) = delete;
    void Changed() {
        if (listeners_.empty()) return;
        Prune();
        for (const auto &w : listeners_) if (auto f = w.lock()) (*f)();
    }

private:
    std::vector<std::weak_ptr<Listener>> listeners_;
    void Prune() {
        listeners_.erase(std::remove_if(listeners_.begin(), listeners_.end(),
            [](const auto &w) { return w.expired(); }), listeners_.end());
    }
};

// Decorate an ordered, range-aware raw provider. For very large intervals
// aggregate in the provider instead, before transferring samples to the UI.
class ChartDataSampler final : public ChartDataSource {
public:
    explicit ChartDataSampler(std::shared_ptr<ChartDataSource> source) : source_(std::move(source)) {
        listener_ = std::make_shared<Listener>([this] { Changed(); });
        if (source_) source_->Subscribe(listener_);
    }
    ChartRange Domain() const override { return source_ ? source_->Domain() : ChartRange{}; }
    void Query(ChartQuery q, Reply reply) override {
        if (!source_) { reply({}); return; }
        if (!q.reduce) { source_->Query(q, std::move(reply)); return; }
        source_->Query({q.x, q.columns, false}, [q, reply = std::move(reply)](Points points) {
            if (points.size()/4 <= q.columns) { reply(std::move(points)); return; }
            Points out;
            Reduce(points, 0, points.size()-1, q.x, double(q.columns),
                   [&](size_t i) { out.push_back(points[i]); });
            reply(std::move(out));
        });
    }

    template<class Data, class Emit>
    static void Reduce(const Data &data, size_t first, size_t last, ChartRange range,
                       double columns, Emit emit) {
        const auto column = [&](size_t i) { return std::floor(range.Fraction(data[i].x) * columns); };
        while (first <= last) {
            const double bin = column(first);
            size_t lo = first, hi = first, stop = first + 1;
            while (stop <= last && column(stop) == bin) {
                if (data[stop].y < data[lo].y) lo = stop;
                if (data[stop].y > data[hi].y) hi = stop;
                ++stop;
            }
            size_t previous = stop;
            for (auto i : {first, (std::min)(lo, hi), (std::max)(lo, hi), stop - 1}) {
                if (i != previous) emit(i);
                previous = i;
            }
            first = stop;
        }
    }

private:
    std::shared_ptr<ChartDataSource> source_;
    std::shared_ptr<Listener> listener_;
};

class ChartDataContainer final : public ChartDataSource {
public:
    explicit ChartDataContainer(size_t capacity = 0) : capacity_(capacity) {}
    const std::deque<ChartPoint> &Data() const { return data_; }
    void SetCapacity(size_t count) { capacity_ = count; Trim(); Changed(); }
    void Clear() { data_.clear(); edge_.clear(); Changed(); }
    bool Push(double y) { return Push(data_.empty() ? 0 : data_.back().x + 1, y); }
    bool Push(double x, double y) {
        if (!std::isfinite(x) || !std::isfinite(y) || (!data_.empty() && x <= data_.back().x)) return false;
        data_.push_back({x, y});
        Trim();
        Changed();
        return true;
    }
    bool Append(const Points &points) {
        for (size_t i = 0; i < points.size(); ++i) {
            auto v = points[i];
            if (!std::isfinite(v.x) || !std::isfinite(v.y) ||
                (i ? v.x <= points[i-1].x : !data_.empty() && v.x <= data_.back().x)) return false;
        }
        for (auto v : points) { data_.push_back(v); Trim(); }
        Changed();
        return true;
    }
    ChartRange Domain() const override {
        if (data_.empty()) return {};
        const auto x = data_.front().x;
        return data_.size() == 1 ? ChartRange{x-.5, x+.5} : ChartRange{x, data_.back().x};
    }
    void Query(ChartQuery q, Reply reply) override {
        Points out;
        if (!q.x.Fixed() || data_.empty() || !q.columns || q.x.max < data_.front().x ||
            q.x.min > data_.back().x) { reply({}); return; }
        auto at = [&](double x) {
            return size_t(std::lower_bound(data_.begin(), data_.end(), x,
                [](ChartPoint p, double key) { return p.x < key; }) - data_.begin());
        };
        const size_t left = at(q.x.min);
        const size_t first = left > 2 ? left - 2 : 0;
        const size_t last = (std::min)(data_.size()-1, at(q.x.max)+1);
        if (!first) out.insert(out.end(), edge_.begin(), edge_.end());
        if (q.reduce && (last-first)/4 > q.columns)
            ChartDataSampler::Reduce(data_, first, last, q.x, double(q.columns),
                                     [&](size_t i) { out.push_back(data_[i]); });
        else out.insert(out.end(), data_.begin()+first, data_.begin()+last+1);
        reply(std::move(out));
    }

private:
    size_t capacity_;
    std::deque<ChartPoint> data_, edge_;
    void Trim() {
        while (capacity_ && data_.size() > capacity_) {
            edge_.push_back(data_.front());
            if (edge_.size() > 2) edge_.pop_front();
            data_.pop_front();
        }
    }
};

} // namespace micula
