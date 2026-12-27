#pragma once

#include "platform.h"

#include <any>
#include <cstdint>
#include <functional>
#include <optional>

namespace micula {

struct Painter;
struct Widget;

enum class InputSource { Unknown, Mouse, Keyboard, Touch, Pen, Gamepad };

struct DragAutoScroll {
    float edge = 40.0f;
    float maxSpeed = 800.0f; // DIPs per second at the viewport edge.

    // Opt in only for very long lists. Rapid scrolling outside the viewport
    // makes tracking individual rows uncomfortable and precise drops difficult.
    bool accelerateOutside = false;

    float Speed(float distance, float zone) const {
        if (zone <= 0 || distance >= zone) return 0;
        if (distance >= 0) {
            const float t = 1 - distance / zone;
            return maxSpeed * t * t;
        }
        // Keep a 16 DIP margin for fine control. Blend adjacent speed tiers
        // so crossing a threshold in either direction never changes speed abruptly.
        if (!accelerateOutside || distance >= -16) return maxSpeed;
        const float step = (-distance - 16) / 32;
        if (step < 1) return maxSpeed * (1 + 3 * step);
        if (step < 2) return maxSpeed * (4 + 12 * (step - 1));
        if (step < 3) return maxSpeed * (16 + 48 * (step - 2));
        return maxSpeed * 64;
    }
};

enum class DragAxis { Free, Horizontal, Vertical };
enum class TouchDrag { Handle, Hold, Disabled };
enum class DragPhase { Prepared, Dragging };
enum class MouseButton { None, Left, Right, Middle, X1, X2 };

struct DragPosition {
    DragPhase phase = DragPhase::Prepared;
    PointF press{}, pointer{}, previewAnchor{};
    RectF origin{}, preview{};
    struct Target {
        std::uint64_t id{};
        RectF bounds{};
        PointF anchor{};
        bool accepted{};
    };
    std::optional<Target> target;
    // Physical screen pixels of the most recently presented desktop preview.
    std::optional<PixelRect> desktopPreview;
    MouseButton button = MouseButton::None;
};

struct LocalDrag {
    std::uint64_t id{};
    std::any data;
    DragAxis axis = DragAxis::Free;
    TouchDrag touch = TouchDrag::Disabled;
    float threshold = 6.0f;
    double holdSeconds = 0.4;
    // The visual rectangle is kept inside these surface coordinates when provided.
    std::optional<RectF> bounds;
    // Defaults to the capture widget. A handle can lift its entire parent card.
    Widget *visual = nullptr;
    bool lift = false;
    bool relayout = false;
    std::function<bool()> valid;
    std::function<void(const Painter &, const DragPosition &)> paint;
    bool desktopOverlay = false;
    float previewOpacity = 1.0f;
    // Draws indicators independently of the preview's opacity.
    std::function<void(const Painter &, const DragPosition &)> feedback;
    // With desktopOverlay enabled, moves feedback into its own overlay. Return its
    // full drawing bounds in the source window's DIPs, including strokes.
    std::function<RectF(const DragPosition &)> desktopFeedbackBounds;
    // Released without a drop target. Never called for cancellation or a rejected target.
    std::function<void(const DragPosition &)> onUnhandledDrop;
    std::optional<RectF> origin;
    std::function<RectF()> currentBounds;
    std::optional<DragAutoScroll> autoScroll;
    // Confine target resolution to the source widget, even outside its bounds.
    bool sourceOnly = false;
};

struct LocalDrop {
    std::uint64_t id{};
    RectF bounds{};
    PointF anchor{};
    // An empty callback describes a visible but rejected target.
    std::function<void(const LocalDrag &, const DragPosition &)> commit;
};

}  // namespace micula
