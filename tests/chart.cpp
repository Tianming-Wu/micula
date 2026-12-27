#include <micula/chart.h>
#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace micula;

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

static void DataAndAxes() {
    Chart chart;
    chart.rect = Rect(10, 20, 200, 100);
    CHECK(chart.Transform().x.Fixed() && chart.Transform().y.Fixed());
    auto &a = chart.AddLine();
    CHECK(a.Push(7, 42));
    const auto pt = chart.Transform().ToPoint({7, 42});
    CHECK(pt.x == 110 && pt.y == 70);
    CHECK(!a.Push(7, 43) && !a.Push(6, 43));
    CHECK(!a.Push(std::numeric_limits<double>::infinity()));
    CHECK(!a.SetData({{1, 2}, {3, 4}, {2, 3}}));
    CHECK(a.Data().size() == 1 && a.Data().back().y == 42);
    a.SetCapacity(2);
    CHECK(a.Push(55) && a.Push(60));
    CHECK(a.Data().front().x == 8 && a.Data().back().x == 9);
    auto &b = chart.AddArea();
    CHECK(b.SetData({{0, 12}, {10, 36}}));
    auto view = chart.Transform();
    CHECK(view.x.min == 0 && view.x.max == 10 && view.y.min == 0 && view.y.max == 60);
    const auto v = view.ToValue(view.ToPoint({5, 30}));
    CHECK(v.x == 5 && v.y == 30);
    b.visible = false;
    CHECK(chart.Transform().y.min == 55);
    a.SetCapacity(1);
    CHECK(a.Data().size() == 1 && a.Data().front().y == 60);
    CHECK(!chart.Animating());
    chart.ClearSeries();
    CHECK(chart.Transform().x.max == 1);
}

static void Transitions() {
    Chart chart;
    auto &a = chart.AddLine();
    auto &b = chart.AddArea();
    chart.animation.appear = ChartAppear::Reveal;
    chart.animation.duration = .2f;
    chart.animation.easing = [](float t) { return t; };
    chart.animation.morph = chart.animation.scroll = true;
    b.morph = false;
    CHECK(a.SetData({{0, 20}, {1, 60}}) && b.SetData({{0, 20}}));
    CHECK(chart.Animating());
    chart.Tick(.2f);
    CHECK(!chart.Animating());
    a.Clear();
    CHECK(!chart.Animating());
    b.Clear();
    CHECK(a.SetData({{0, 20}, {1, 60}}) && b.SetData({{0, 20}}));
    CHECK(chart.Animating());
    chart.Tick(.2f);
    CHECK(a.SetData({{0, 80}, {1, 40}}) && b.SetData({{0, 80}}));
    chart.Tick(.1f);
    CHECK(a.Data()[0].y == 80 && a.Displayed(0).y == 50 && b.Displayed(0).y == 80);
    CHECK(a.SetData({{0, 10}, {1, 70}}));
    CHECK(a.Displayed(0).y == 50);
    chart.Tick(.1f);
    CHECK(a.Displayed(0).y == 30 && a.Displayed(1).y == 60);
    CHECK(a.SetData({{1, 30}, {2, 40}}));
    CHECK(!chart.Animating());
    CHECK(a.SetData({{1, 60}, {2, 70}}, false));
    CHECK(!chart.Animating() && a.Displayed(0).y == 60);

    CHECK(!chart.ScrollTo(50));
    chart.xAxis.range = {0, 10};
    CHECK(chart.ScrollTo(12));
    chart.Tick(.1f);
    CHECK(chart.Transform().x.min == 1 && chart.Transform().x.max == 11);
    CHECK(a.Displayed(0).y == 60 && b.Displayed(0).y == 80);
    CHECK(chart.ScrollTo(14));
    CHECK(chart.Transform().x.min == 1);
    chart.Tick(.1f);
    CHECK(chart.Transform().x.min == 2.5);
    CHECK(b.SetData({{0, 40}}, true));
    CHECK(b.Displayed(0).y == 80);
    chart.Replay();
    Animations(false);
    chart.Tick(0);
    CHECK(!chart.Animating() && chart.Transform().x.min == 4 && b.Displayed(0).y == 40);
    CHECK(chart.ScrollTo(18) && chart.Transform().x.min == 8 && !chart.Animating());
    Animations(true);
    chart.animation.duration = 0;
    chart.Replay();
    CHECK(!chart.Animating());
    chart.animation.duration = .2f;
    chart.Replay();
    CHECK(chart.Animating());
    chart.FinishAnimations();
    CHECK(!chart.Animating());
    chart.animation.visibility = true;
    a.SetVisible(false);
    chart.Tick(.1f);
    CHECK(a.Opacity() == .5f);
    a.SetVisible(true);
    CHECK(a.Opacity() == .5f);
    chart.Tick(.1f);
    CHECK(a.Opacity() == .75f);
    chart.FinishAnimations();
    CHECK(a.Opacity() == 1 && !chart.Animating());
    a.pulseOnPush = true;
    a.Push(20);
    CHECK(chart.Animating());
    chart.Tick(.2f);
    CHECK(!chart.Animating());
}

static void Interaction() {
    Chart c;
    c.rect = Rect(10, 20, 200, 100);
    auto &a = c.AddLine();
    auto &b = c.AddLine();
    a.SetData({{0, 0}, {5, 20}, {10, 100}});
    b.useRightAxis = true;
    b.SetData({{1, 1000}, {5, 1800}, {9, 2000}});
    CHECK(c.Transform().y.max == 100 && c.Transform(true).y.min == 1000);
    CHECK(c.Transform().x.min == c.Transform(true).x.min);
    CHECK(!c.OnWheel(100, 60, 1) && !c.Nearest({0, 0}));
    c.interaction = {true, true, true, true, ChartDrag::Pan};
    const auto hit = c.Nearest({111, 41});
    CHECK(hit && hit->index == 1 && &hit->series == &b);
    int calls = 0;
    c.onSelect = [&](const ChartMarker &m) { ++calls; CHECK(m.value.y == 1800); };
    c.OnPress(111, 41);
    c.OnRelease();
    c.OnClick();
    CHECK(calls == 1 && c.Selection()->index == 1);
    c.OnPress(110, 70);
    c.OnDrag(160, 95);
    c.OnRelease();
    c.OnClick();
    CHECK(calls == 1 && c.Zoomed() && c.Transform().x.min == -2.5);
    CHECK(c.Transform(true).y.min == 1250 && c.Transform().y.min == 25);
    c.OnDoubleClick();
    CHECK(!c.Zoomed() && c.Transform().x.min == 0);
    c.interaction.drag = ChartDrag::BoxZoom;
    c.OnPress(160, 95);
    c.OnDrag(60, 45);
    c.OnPressCanceled();
    CHECK(!c.Zoomed() && !c.Dragging());
    c.OnPress(160, 95);
    c.OnDrag(60, 45);
    c.OnRelease();
    CHECK(c.Transform().x.min == 2.5 && c.Transform(true).y.max == 1750);
    c.ResetZoom();
    c.animation.range = true;
    CHECK(!c.OnWheel(0, 0, 1));
    CHECK(c.OnWheel(60, 45, 1) && c.Animating());
    c.Tick(.05f);
    const auto from = c.Transform().x.min;
    CHECK(c.OnWheel(60, 45, 1) && c.Transform().x.min == from);
    c.Tick(.4f);
    CHECK(std::abs(c.Transform().x.min - .9) < .0001);
    CHECK(std::abs(c.Transform().ToValue({60, 45}).x - 2.5) < .0001);
    c.ResetZoom();
    c.FinishAnimations();
    b.SetCapacity(2);
    CHECK(c.Selection()->index == 0);
    b.Push(10, 1200);
    CHECK(!c.Selection());
    c.ClearSeries();
    CHECK(!c.Nearest({111, 41}));
}

static void SeriesTypes() {
    Chart c;
    c.rect = Rect(0, 0, 240, 180);
    auto &a = c.AddBar();
    auto &b = c.AddBar();
    CHECK(!a.StackOn(b) && b.StackOn(a) && !b.StackOn(b));
    a.SetData({{0, 10}, {1, 30}, {2, 10}});
    b.SetData({{1, 15}, {2, 5}});
    CHECK(b.Plotted(0).y == 45 && b.Data()[0].y == 15);
    CHECK(c.Transform().y.max == 45 && c.Transform().x.min < 0);
    b.Unbind();
    CHECK(b.Plotted(0).y == 15);
    auto &lower = c.AddArea();
    auto &upper = c.AddArea();
    auto &points = c.AddScatter();
    CHECK(!points.StackOn(a) && !a.FillTo(lower));
    lower.Push(1, 20);
    upper.Push(1, 32);
    CHECK(upper.FillTo(lower) && upper.Plotted(0).y == 32);
    CHECK(upper.StackOn(lower) && upper.Plotted(0).y == 52);
    c.xAxis.SetCategories({L"A", L"B", L"C"});
    CHECK(c.xAxis.Label(1) == L"B" && c.xAxis.Label(-1).empty());
    CHECK(std::abs(c.Transform().ToPoint({1, 20}).x - 120) < .001);
    c.xAxis.SetCategories({});
    c.xAxis.time = ChartTime::UtcTime;
    CHECK(c.xAxis.Label(3601) == L"01:00:01");
    c.xAxis.time = ChartTime::UtcDate;
    CHECK(c.xAxis.Label(86400) == L"1970-01-02");
    c.xAxis.range = {1, 100, true};
    c.yAxis.range = {1, 10000, true};
    auto mid = c.Transform().ToPoint({10, 100});
    CHECK(mid.x == 120 && mid.y == 90);
    c.interaction.wheelZoom = true;
    CHECK(c.OnWheel(mid.x, mid.y, 1));
    CHECK(std::abs(c.Transform().ToValue(mid).y - 100) < .001);
    CHECK(!c.ScrollTo(120));
}

static void StreamingAndTicks() {
    Chart c;
    c.rect = Rect(0, 0, 300, 100);
    CHECK(!c.StartScrolling());
    c.xAxis.range = {0, 10};
    CHECK(c.StartScrolling(2) && c.Animating());
    Sleep(15);
    c.Tick(0);
    CHECK(c.Transform().x.min > 0 && c.Transform().x.max == c.Transform().x.min + 10);
    c.StopScrolling();
    CHECK(!c.Animating());
    CHECK(c.StartScrolling() && c.ScrollTo(20) && !c.Scrolling());
    Animations(false);
    CHECK(!c.StartScrolling());
    Animations(true);

    ChartAxis a;
    a.autoTicks = true;
    CHECK(a.Ticks({-3, 9}, 360) == std::vector<double>({0, 5}));
    CHECK(a.Ticks({1, 1000, true}, 360) == std::vector<double>({1, 10, 100, 1000}));
    a.time = ChartTime::UtcDate;
    auto months = a.Ticks({1704067200, 1711929600}, 288);
    CHECK(months.size() == 4 && months[2] - months[1] == 29*86400);
    CHECK(a.Label(months[2]) == L"2024-03-01");
    a.time = ChartTime::UtcDateTime;
    CHECK(a.Label(3600) == L"1970-01-01 01:00:00");

    c.xAxis.range = {};
    auto &dots = c.AddScatter();
    CHECK(dots.SetData({{4, 10}, {1, 20}, {4, 30}, {8, 40}, {2, 0}}));
    CHECK(c.Transform().x.min == 1 && c.Transform().x.max == 8);
    c.interaction.selectable = true;
    auto p = c.Transform().ToPoint({4, 30});
    c.OnPress(p.x, p.y);
    c.OnClick();
    CHECK(c.Selection() && c.Selection()->index == 2);
    dots.SetCapacity(4);
    CHECK(dots.Push(0, 50) && c.Selection() && c.Selection()->index == 0);
    CHECK(dots.Push(0, 60) && !c.Selection());
}

static void Sources() {
    struct Remote final : ChartDataSource {
        std::vector<ChartQuery> requests;
        std::vector<Reply> replies;
        ChartRange Domain() const override { return {0, 172800}; }
        void Query(ChartQuery q, Reply reply) override {
            requests.push_back(q);
            replies.push_back(std::move(reply));
        }
    };
    auto remote = std::make_shared<Remote>();
    {
        Chart c(remote);
        c.Series().downsample = true;
        c.rect = Rect(0, 0, 600, 180);
        c.Tick(0);
        CHECK(remote->requests.size() == 1 && remote->requests[0].columns == 600);
        CHECK(remote->requests[0].x.max == 172800 && remote->requests[0].reduce);
        c.Tick(.01f);
        CHECK(remote->requests.size() == 1);
        c.interaction.wheelZoom = true;
        c.interaction.drag = ChartDrag::Pan;
        CHECK(c.OnWheel(300, 90, 1));
        c.Tick(0);
        CHECK(remote->requests.size() == 2 && remote->requests[1].x.min > 0);
        remote->replies[1]({{20000, 7}, {120000, 2}});
        remote->replies[0]({{0, 90}});
        CHECK(!c.Series().Pending() && c.Series().Data().front().y == 7);
        CHECK(!c.Series().Push(3));
        c.OnPress(300, 90);
        c.OnDrag(330, 90);
        c.OnRelease();
        c.Tick(0);
        CHECK(remote->requests.size() == 3 && remote->requests[2].x.min < remote->requests[1].x.min);
        c.rect.right = 800;
        c.Tick(0);
        CHECK(remote->requests.back().columns == 800 && c.Series().Pending());
        c.Series().SetSource(nullptr);
        remote->replies[3]({{1, 3}});
        CHECK(c.Series().Data().empty());
        c.Series().SetSource(remote);
        c.RefreshSources();
    }
    remote->replies.back()({{1, 5}}); // no dangling callback

    auto model = std::make_shared<ChartDataContainer>();
    Chart a(model), b(std::make_shared<ChartDataSampler>(model));
    a.rect = b.rect = Rect(0, 0, 20, 100);
    a.Series().downsample = b.Series().downsample = true;
    ChartDataSource::Points samples;
    for (int i = 0; i < 10000; ++i)
        samples.push_back({double(i), i == 100 ? 100. : 0.});
    CHECK(model->Append(samples) && !model->Append(samples));
    for (auto *chart : {&a, &b}) {
        chart->Tick(0);
        const auto &points = chart->Series().Data();
        CHECK(points.size() <= 84 && chart->Transform().y.max == 100);
        chart->xAxis.range = {98, 102};
        chart->Tick(0);
        CHECK(points.size() <= 9 && points.front().x == 96 && points.back().x == 103);
    }
    model->Clear();
    a.Tick(0);
    b.Tick(0);
    CHECK(a.Series().Data().empty() && b.Series().Data().empty());
    model->SetCapacity(60);
    CHECK(model->Append(samples) && model->Data().size() == 60);
    CHECK(model->Data().front().x == 9940);
}

static void Render() {
    using Microsoft::WRL::ComPtr;
    ComPtr<ID2D1DeviceContext> dc;
    CHECK(Device().d2dDevice);
    CHECK(SUCCEEDED(Device().d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc)));
    ComPtr<ID2D1SolidColorBrush> brush;
    CHECK(SUCCEEDED(dc->CreateSolidColorBrush(Rgb(0), &brush)));
    const auto palette = MakePalette(false);
    Painter painter{dc.Get(), brush.Get(), &CurrentFonts(), &palette};
    const auto size = D2D1::SizeU(120, 120);
    auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    ComPtr<ID2D1Bitmap1> target, read;
    CHECK(SUCCEEDED(dc->CreateBitmap(size, nullptr, 0, props, &target)));
    props.bitmapOptions = D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
    CHECK(SUCCEEDED(dc->CreateBitmap(size, nullptr, 0, props, &read)));

    Chart chart;
    chart.rect = Rect(10, 10, 100, 100);
    chart.xAxis = chart.yAxis = {{0, 100}, 4, false};
    auto &s = chart.AddArea();
    s.color = Rgb(0xff0000);
    s.fill = Rgb(0x0080ff, .5f);
    s.thickness = 4;
    s.baseline = 10;
    s.SetData({{10, 50}, {90, 50}});
    D2D1_MAPPED_RECT map{};
    auto render = [&] {
        dc->SetTarget(target.Get());
        dc->BeginDraw();
        dc->Clear(Rgb(0, 0));
        chart.Paint(painter);
        CHECK(SUCCEEDED(dc->EndDraw()));
        dc->SetTarget(nullptr);
        CHECK(SUCCEEDED(read->CopyFromBitmap(nullptr, target.Get(), nullptr)));
        CHECK(SUCCEEDED(read->Map(D2D1_MAP_OPTIONS_READ, &map)));
    };
    auto alpha = [&](int x, int y) { return map.bits[y * map.pitch + x * 4 + 3]; };
    render();
    CHECK(alpha(50, 60) == 255 && alpha(50, 55) == 0 && alpha(50, 104) == 0);
    CHECK(alpha(20, 80) >= 126 && alpha(20, 80) <= 129 && alpha(99, 80) <= 129);
    read->Unmap();

    chart.animation.appear = ChartAppear::Reveal;
    chart.animation.easing = [](float t) { return t; };
    chart.Replay();
    chart.Tick(chart.animation.duration / 2);
    render();
    CHECK(alpha(40, 80) > 0 && alpha(80, 80) == 0);
    read->Unmap();
    chart.animation.appear = ChartAppear::Fade;
    render();
    CHECK(alpha(80, 60) >= 126 && alpha(80, 60) <= 129);
    read->Unmap();
    chart.FinishAnimations();
    s.visible = false;
    auto &line = chart.AddLine();
    line.thickness = 2;
    line.interpolation = ChartInterpolation::Monotone;
    CHECK(line.SetData({{-10, 20}, {24, 80}, {25, 20}, {70, 80}, {115, 20}}));
    render();
    for (int x = 0; x < 120; ++x) {
        bool found = false;
        for (int y = 0; y < 120; ++y) {
            if (!alpha(x, y)) continue;
            CHECK(x >= 10 && x < 110 && y >= 28 && y <= 91);
            found = true;
        }
        CHECK(found == (x >= 10 && x < 110));
    }
    read->Unmap();

    line.visible = false;
    auto &dense = chart.AddLine();
    dense.downsample = true;
    dense.thickness = 2;
    for (int i = 0; i < 100000; ++i) dense.Push(i*.001, i == 50456 ? 90 : 20);
    render();
    CHECK(alpha(60, 40) > 0 && dense.Data().size() == 100000);
    read->Unmap();
    render();
    CHECK(alpha(60, 40) > 0);
    read->Unmap();
    dense.SetCapacity(1000);
    render();
    CHECK(alpha(60, 40) == 0);
    read->Unmap();
    dense.visible = false;
    auto &bars = chart.AddBar();
    bars.barWidth = 20;
    bars.Push(50, 40);
    auto &top = chart.AddBar();
    top.barWidth = 20;
    CHECK(top.StackOn(bars));
    top.Push(50, 20);
    auto &dots = chart.AddScatter();
    dots.SetData({{10, 80}, {90, 80}});
    render();
    CHECK(alpha(60, 55) > 0 && alpha(60, 80) > 0 && alpha(60, 45) == 0);
    CHECK(alpha(20, 30) > 0 && alpha(60, 30) == 0);
    read->Unmap();
    chart.animation.appear = ChartAppear::Grow;
    chart.Replay();
    chart.Tick(chart.animation.duration / 2);
    render();
    CHECK(alpha(60, 65) == 0 && alpha(60, 85) > 0 && alpha(60, 100) > 0);
    read->Unmap();
    CHECK(top.Data()[0].y == 20 && top.Plotted(0).y == 60);
    chart.FinishAnimations();
    bars.visible = top.visible = dots.visible = false;
    auto &base = chart.AddLine();
    base.SetData({{10, 35}, {90, 35}});
    CHECK(!s.FillTo(base)); // Only earlier series may form a lower boundary.
    auto &band = chart.AddArea();
    band.SetData({{10, 50}, {90, 50}});
    CHECK(band.FillTo(base));
    render();
    CHECK(alpha(60, 65) > 0 && alpha(60, 80) == 0);
    read->Unmap();
    const auto builds = band.GeometryBuilds();
    band.color = Rgb(0x00ffaa);
    render();
    CHECK(band.GeometryBuilds() == builds);
    read->Unmap();
    base.SetData({{10, 20}, {90, 20}});
    render();
    CHECK(band.GeometryBuilds() == builds + 1 && alpha(60, 80) > 0);
    read->Unmap();
    band.visible = base.visible = false;
    line.visible = true;

    chart.hover = true;
    chart.interaction = {true, true, true, true, ChartDrag::Pan};
    chart.OnPointerMove(34, 31);
    chart.guides.push_back({50, Rgb(0xff7722), L""});
    render();
    CHECK(alpha(34, 30) > 0);
    read->Unmap();
    chart.hover = false;

    chart.title = L"Data";
    chart.legendVisible = true;
    chart.xAxis.labelsVisible = chart.yAxis.labelsVisible = true;
    chart.yAxis.labelWidth = 18;
    chart.yAxis.format = [](double) { return std::wstring(L"%"); };
    chart.xAxis.ticksVisible = chart.yAxis.ticksVisible = true;
    line.name = L"A";
    line.labelsVisible = true;
    const auto box = chart.PlotArea();
    CHECK(box.left > 10 && box.top > 10 && box.bottom < 110);
    CHECK(chart.Transform().plot.left == box.left);
    int markers = 0;
    line.drawPoint = [&](const Painter &, const ChartMarker &m) {
        CHECK(m.index >= 1 && m.index <= 3 && &m.series == &line);
        CHECK(m.point.x >= box.left && m.point.x <= box.right);
        ++markers;
    };
    render();
    CHECK(markers == 3);
    read->Unmap();
    chart.rect = Rect(0, 0, 5, 5);
    render();
    CHECK(markers == 3 && Width(chart.PlotArea()) == 0);
    read->Unmap();

    chart.ClearSeries();
    chart.title.clear();
    chart.legendVisible = false;
    chart.guides.clear();
    chart.xAxis = {{0, 2}, 2, false};
    chart.yAxis = {{0, 10}, 2, false};
    chart.rect = Rect(10, 10, 100, 100);
    chart.animation.appear = ChartAppear::None;
    chart.animation.scroll = true;
    auto &rolling = chart.AddArea();
    rolling.SetCapacity(3);
    for (int i = 0; i < 4; ++i) rolling.Push(i, 5);
    CHECK(rolling.Data().size() == 3 && rolling.Data().front().x == 1);
    CHECK(chart.ScrollTo(3));
    chart.Tick(chart.animation.duration / 2);
    render();
    CHECK(alpha(12, 80) > 0 && alpha(12, 30) == 0);
    read->Unmap();
}

int main() {
    Animations(true);
    DataAndAxes();
    Transitions();
    Interaction();
    SeriesTypes();
    StreamingAndTicks();
    Sources();
    Render();
}
