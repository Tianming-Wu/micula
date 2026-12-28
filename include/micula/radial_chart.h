// Micula / radial_chart.h
#pragma once
#include "window.h"
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <functional>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

namespace micula {

class RadialChart;

class RadialNode {
    friend class RadialChart;
    RadialChart &owner_;
    RadialNode *parent_;
    double value_;
    std::vector<std::unique_ptr<RadialNode>> children_;
    RadialNode(RadialChart &owner, RadialNode *parent, std::wstring text, double value)
        : owner_(owner), parent_(parent), value_(value), name(std::move(text)) {}
public:
    RadialNode(const RadialNode &) = delete;
    std::wstring name;
    std::optional<ColorF> color;
    RadialNode *Parent() const { return parent_; }
    size_t Count() const { return children_.size(); }
    RadialNode &Child(size_t index) const { return *children_.at(index); }
    RadialNode &Add(std::wstring text, double value = 0);
    bool SetValue(double value);
    double Value() const {
        if (!Count()) return value_;
        double sum = 0;
        for (auto &child : children_) sum += child->Value();
        return sum;
    }
};

enum class RadialLabel { None, Name, Value, Percent, NamePercent };
struct RadialAnimation {
    bool appear = false, change = false, selection = false, drill = false;
    float duration = motion::kNormal;
    bool highlight = false;
};

class RadialChart : public Widget {
    friend class RadialNode;
protected:
    enum class Kind { Pie, Tree, Rose, Rings };
    explicit RadialChart(Kind kind) : kind_(kind) {}
public:
    float height = 260, innerRadius = 0, startAngle = -90, gap = 0, cornerRadius = 0;
    float tilt = 1, depth = 0, selectionOffset = 7, minimumAngle = 0;
    size_t maxLevels = 0;
    bool tooltip = true, selectable = true;
    RadialLabel labels = RadialLabel::None;
    RadialAnimation animation;
    std::wstring centerText;
    std::function<void(const Painter &, RectF)> drawCenter;
    std::function<void(RadialNode *)> onSelect;

    RadialNode &Root() { return root_; }
    RadialNode &FocusNode() const { return *focus_; }
    RadialNode *Selection() const { return selected_; }
    bool Remove(RadialNode &node);
    void Clear();
    void Select(RadialNode *node);
    bool DrillTo(RadialNode &node);
    bool Back() { return focus_->parent_ && DrillTo(*focus_->parent_); }
    void Replay();
    void FinishAnimations();
    RadialNode *HitTest(PointF point) const;
    micula::Want Measure(const Room &) const override {
        return {Axis::Fill(), height > 0 ? Axis::Fixed(height) : Axis::Fill()};
    }
    AccessibleRole DescribeRole() const override { return AccessibleRole::Image; }
    bool TracksPointer() const override { return true; }
    void OnPointerMove(float x, float y) override {
        pointer_ = Point(x,y);
        if (Motion(animation.highlight)) {
            const auto node = HitTest(pointer_);
            if (node != hot_ || !hover) {
                hot_ = node;
                highlight_.Set(0);
                highlight_.To(node ? 1.f : 0.f);
            }
        }
    }
    void OnPress(float x, float y) override { OnPointerMove(x,y); }
    void OnClick() override;
    bool Animating() const override {
        return Widget::Animating() || reveal_.Moving() || blend_.Moving() || lift_.Moving() || highlight_.Moving();
    }
    void Tick(float dt) override;
    void Paint(const Painter &p) override;

private:
    static constexpr float tau = 6.28318530718f;
    struct Sector {
        RadialNode *node;
        float first, last, inner, outer; // turns and fractions of radius
        ColorF ink;
        double share;
    };
    struct Frame {
        PointF center;
        float radius, hole, scale, thickness, gutter;
    };
    struct Face {
        RadialNode *node;
        std::vector<PointF> polygon;
        ColorF ink;
        float order;
    };
    struct Caption { PointF anchor, elbow; std::wstring text; ColorF ink; };
    struct Scene {
        std::vector<Face> faces;
        std::vector<Caption> captions;
        RadialNode *Hit(PointF point) const;
    };
    Kind kind_;
    RadialNode root_{*this, nullptr, L"", 0};
    RadialNode *focus_ = &root_, *selected_ = nullptr;
    RadialNode *hot_ = nullptr;
    PointF pointer_{};
    motion::Track highlight_;
    motion::Track reveal_{1}, blend_{1}, lift_;
    std::vector<Sector> before_;
    std::vector<std::unique_ptr<RadialNode>> retired_;
    bool Motion(bool flag) const { return flag && Animations() && animation.duration > 0; }
    static bool Under(const RadialNode *node, const RadialNode *parent) {
        for (; node; node = node->parent_) if (node == parent) return true;
        return false;
    }
    void BeginChange(bool animate);
    std::vector<Sector> Sectors() const;
    Frame Bounds() const;
    Scene Build(const Frame &f) const;
};

struct PieChart : RadialChart {
    PieChart() : RadialChart(Kind::Pie) {}
    RadialNode &AddSlice(std::wstring text, double value) { return Root().Add(std::move(text), value); }
};
struct RoseChart : RadialChart {
    RoseChart() : RadialChart(Kind::Rose) {}
    RadialNode &AddSlice(std::wstring text, double value) { return Root().Add(std::move(text), value); }
};
struct SunburstChart : RadialChart {
    SunburstChart() : RadialChart(Kind::Tree) { innerRadius = .23f; gap = 1; selectionOffset = 0; }
};
struct MultiRingChart : RadialChart {
    MultiRingChart() : RadialChart(Kind::Rings) { innerRadius = .25f; gap = 2; selectionOffset = 0; }
    RadialNode &AddRing(std::wstring text) { return Root().Add(std::move(text)); }
};

#include "radial/model.inc"
#include "radial/geometry.inc"
#include "radial/paint.inc"

} // namespace micula
