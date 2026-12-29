#include <micula/micula.h>
#include <random>

using namespace micula;

View *MakeRadialPage();

namespace {

struct KeyLabel : Label {
    ColorF ink;
    KeyLabel(const wchar_t *name, ColorF color) : Label(name), ink(color) {}
    micula::Want Measure(const Room &room) const override {
        auto size = Label::Measure(room);
        size.w.size += 24;
        return size;
    }
    void Paint(const Painter &p) override {
        const float mid = (rect.top + rect.bottom) * .5f;
        p.FillRound(Rect(rect.left, mid - 1.5f, 16, 3), 1.5f, ink);
        p.Text(GetText(), {rect.left + 24, rect.top, rect.right, rect.bottom},
               p.font->body, p.pal->textPrimary);
    }
};

// Simulate a server-side range query. No 48-hour sample array lives in the UI.
struct ServerHistory : ChartDataSource {
    ChartRange Domain() const override { return {1704067200, 1704240000}; }
    void Query(ChartQuery q, Reply reply) override {
        const double start = (std::max)(Domain().min, q.x.min);
        const double end = (std::min)(Domain().max, q.x.max);
        Points points;
        if (end >= start) {
            const double stride = q.reduce ? (std::max)(1., std::ceil((end - start)/q.columns)) : 1.;
            for (double x = std::ceil(start); x <= end; x += stride) {
                const double t = x - Domain().min;
                points.push_back({x, 45 + 19 * std::sin(t/7300) + 9 * std::cos(t/611)
                                   + 3 * std::sin(t/55)});
            }
        }
        reply(std::move(points));
    }
};

struct ChartDemo : Window {
    const wchar_t *ClassName() const override { return L"Micula.ChartDemo"; }
    const wchar_t *Title() const override { return L"Micula  ·  Chart"; }
    void MinSize(int *w, int *h) const override { *w = 680; *h = 525; }

    Timer clock;
    PageHost *pages = nullptr;
    Chart *totals = nullptr, *layers = nullptr;
    View *monitor = nullptr, *daily = nullptr, *weekly = nullptr, *dense = nullptr, *history = nullptr, *radial = nullptr;
    Chart *network = nullptr, *gpu = nullptr;
    ChartSeries *upload = nullptr, *download = nullptr, *usage = nullptr;
    Label *reading = nullptr;
    Button *replay = nullptr;
    std::mt19937 random{42};
    int second = 0;
    bool running = true, continuous = false;

    void SyncWindow() {
        if (usage->Data().empty()) return;
        gpu->ScrollTo(usage->Data().back().x, false);
        if (running && continuous && gpu->animation.scroll && pages->Current() == monitor)
            gpu->StartScrolling();
    }

    void Motion(bool on) {
        replay->enabled = on && Animations();
        network->animation.appear = on ? ChartAppear::Reveal : ChartAppear::None;
        network->animation.morph = on;
        gpu->animation.appear = on ? ChartAppear::Fade : ChartAppear::None;
        gpu->animation.scroll = on;
        usage->pulseOnPush = on;
        SyncWindow();
        if (!on) {
            network->FinishAnimations();
            gpu->FinishAnimations();
        }
    }

    void Traffic() {
        std::vector<ChartPoint> up, down;
        std::uniform_real_distribution<double> noise(-13, 13);
        for (int i = 0; i <= 40; ++i) {
            const double value = 43 + 13 * std::sin(i * .51) + 11 * std::sin(i * 1.42)
                              + 30 * std::exp(-.3 * (i - 16) * (i - 16));
            up.push_back({double(i), value + noise(random)});
            down.push_back({double(i), value + noise(random)});
        }
        upload->SetData(up);
        download->SetData(down);
    }

    void Sample() {
        const int cycle = second % 60;
        int value = (cycle >= 28 && cycle <= 31) || (cycle >= 47 && cycle <= 57)
            ? 94 : int(74 + 3 * std::cos(second * .41));
        if (cycle == 6 || cycle == 7) value = cycle == 6 ? 41 : 16;
        value += std::uniform_int_distribution<int>(-4, 4)(random);
        const auto &data = usage->Data();
        const double stamp = data.empty() ? 0 : data.back().x + 1;
        usage->Push(gpu->Scrolling() ? (std::max)(gpu->xAxis.range.max, data.back().x + .001) : stamp, value);
        reading->SetText(std::to_wstring(value) + L"%");
    }

    void Build() {
        auto *stack = new StackLayout;
        stack->padY = 16;
        stack->spec.gap = 10;
        stack->maxWidth = 1060;
        SetLayout(stack);
        Add(new Segmented({L"实时监控", L"每日统计", L"分类对比", L"密集采样", L"历史查询", L"径向图表"}, 0, [this](int index) {
            View *targets[] = {monitor, daily, weekly, dense, history, radial};
            pages->Show(targets[index], PageTransition::None);
            SyncWindow();
            if (targets[index] == weekly) {
                totals->Replay();
                layers->Replay();
            }
        }));
        pages = Add(new PageHost);
        monitor = pages->AddPage(new View);
        auto *column = new StackLayout;
        column->padX = 0;
        column->spec.gap = 10;
        monitor->SetLayout(column);
        auto *tools = monitor->Add(new View);
        tools->SetLayout(new RowLayout);
        tools->Add(new ToggleSwitch(L"动画", true, [this](bool on) { Motion(on); }));
        tools->Add(new ToggleSwitch(L"实时采样", true, [this](bool on) { running = on; SyncWindow(); }));
        tools->Add(new ToggleSwitch(L"匀速", false, [this](bool on) { continuous = on; SyncWindow(); }));
        tools->Add(new View);
        replay = tools->Add(new Button(L"重播入场", ButtonStyle::Standard, [this] {
            network->Replay();
            gpu->Replay();
        }));
        tools->Add(new Button(L"更新流量", ButtonStyle::Accent, [this] { Traffic(); }));

        auto *legend = monitor->Add(new View);
        legend->SetLayout(new RowLayout);
        legend->Add(new Label(L"网络流量", TextRole::Strong));
        legend->Add(new View);
        network = monitor->Add(new Chart);
        network->SetAccessibleName(L"上传与下载流量");
        network->height = 0;
        network->background = Rgb(0x2e303e);
        network->gridColor = Rgb(0xffffff, .13f);
        network->xAxis.gridVisible = false;
        network->yAxis.range = {0, 100};
        network->animation.duration = .45f;
        upload = &network->AddLine();
        download = &network->AddLine();
        upload->color = Rgb(0xe08b16);
        download->color = Rgb(0x0094ff);
        legend->Add(new KeyLabel(L"下载", *download->color));
        legend->Add(new KeyLabel(L"上传", *upload->color));
        for (auto *s : {upload, download}) {
            s->thickness = 3;
            s->interpolation = ChartInterpolation::Monotone;
        }

        auto *header = monitor->Add(new View);
        header->SetLayout(new RowLayout);
        header->Add(new Label(L"GPU  ·  3D", TextRole::Strong));
        header->Add(new View);
        reading = header->Add(new Label(L"", TextRole::Strong));
        gpu = monitor->Add(new Chart);
        gpu->SetAccessibleName(L"最近 60 次 GPU 使用率采样");
        gpu->height = 0;
        gpu->background = Rgb(0xffffff);
        gpu->gridColor = Rgb(0xe9e9e9);
        gpu->borderVisible = true;
        gpu->borderColor = Rgb(0x787878);
        gpu->xAxis = {{0, 59}, 15};
        gpu->yAxis = {{0, 100}, 10};
        usage = &gpu->AddArea();
        usage->SetCapacity(60);
        usage->color = Rgb(0x8200ff);
        usage->fill = Rgb(0x8200ff, .18f);
        usage->thickness = 1;

        daily = pages->AddPage(new View);
        auto *layout = new StackLayout;
        layout->padX = 0;
        daily->SetLayout(layout);
        auto *bar = daily->Add(new View);
        bar->SetLayout(new RowLayout);
        auto *chart = daily->Add(new Chart);
        chart->interaction = {true, true, true, true, ChartDrag::Pan};
        chart->animation.range = true;
        chart->animation.visibility = chart->animation.highlight = true;
        chart->guides.push_back({90, Rgb(0xb76a14), L"目标"});
        bar->Add(new Segmented({L"平移", L"框选"}, 0, [chart](int mode) {
            chart->interaction.drag = mode ? ChartDrag::BoxZoom : ChartDrag::Pan;
        }));
        bar->Add(new View);
        bar->Add(new Label(L"滚轮缩放，单击选点，双击复位", TextRole::Caption));
        bar->Add(new Button(L"复位", ButtonStyle::Standard, [chart] { chart->ResetZoom(); }));
        chart->height = 0;
        chart->title = L"每小时流量";
        chart->SetAccessibleName(L"每小时下载与上传流量");
        chart->legendVisible = true;
        chart->xAxis = {{0, 24}, 8};
        chart->yAxis = {{0, 120}, 6};
        chart->xAxis.labelsVisible = chart->yAxis.labelsVisible = true;
        chart->xAxis.ticksVisible = chart->yAxis.ticksVisible = true;
        chart->yAxis.title = L"MB";
        chart->xAxis.format = [](double hour) {
            const int minutes = int(std::round(std::fmod(hour, 24.) * 60) + 1440) % 1440;
            const int part = minutes % 60;
            return std::to_wstring(minutes/60) + (part < 10 ? L":0" : L":") + std::to_wstring(part);
        };
        auto &received = chart->AddArea();
        received.name = L"下载";
        received.color = Rgb(0x1384df);
        received.interpolation = ChartInterpolation::Monotone;
        received.markerRadius = 3;
        received.labelsVisible = true;
        auto &sent = chart->AddLine();
        sent.name = L"上传";
        sent.color = Rgb(0xdc811b);
        sent.markerRadius = 3;
        bar->Add(new ToggleSwitch(L"上传", true, [&sent](bool show) { sent.SetVisible(show); }));
        const int amounts[] = {18, 14, 40, 76, 56, 83, 104, 71};
        for (int i = 0; i < 8; ++i) {
            received.Push(1.5 + 3*i, amounts[i]);
            sent.Push(1.5 + 3*i, 5 + amounts[i]/3);
        }
        weekly = pages->AddPage(new View);
        auto *weekLayout = new StackLayout;
        weekLayout->padX = 0;
        weekLayout->spec.gap = 18;
        weekly->SetLayout(weekLayout);
        totals = weekly->Add(new Chart);
        totals->SetAccessibleName(L"本周传输量与平均延迟");
        totals->height = 0;
        totals->animation.appear = ChartAppear::Grow;
        totals->animation.duration = .45f;
        totals->title = L"传输量与延迟";
        totals->legendVisible = true;
        totals->interaction.tooltip = true;
        totals->xAxis.SetCategories({L"周一", L"周二", L"周三", L"周四", L"周五", L"周六", L"周日"});
        totals->xAxis.gridVisible = false;
        totals->yAxis.range = {0, 160};
        totals->yAxis.title = L"GB";
        totals->rightAxis.range = {0, 80};
        totals->rightAxis.title = L"ms";
        totals->rightAxis.labelsVisible = totals->yAxis.labelsVisible = true;
        auto &in = totals->AddBar();
        in.name = L"下载";
        in.color = Rgb(0x267ccc);
        auto &out = totals->AddBar();
        out.name = L"上传";
        out.color = Rgb(0x64c7c0);
        out.StackOn(in);
        auto &latency = totals->AddScatter();
        latency.name = L"延迟";
        latency.useRightAxis = true;
        latency.color = Rgb(0xe57715);
        latency.markerRadius = 4;
        layers = weekly->Add(new Chart);
        layers->height = 0;
        layers->animation.appear = ChartAppear::Grow;
        layers->animation.duration = .45f;
        layers->SetAccessibleName(L"本周流量构成");
        layers->title = L"流量构成 (GB)";
        layers->legendVisible = true;
        layers->interaction.tooltip = true;
        layers->xAxis.SetCategories(totals->xAxis.categories);
        layers->xAxis.range = {0, 6};
        layers->yAxis = totals->yAxis;
        layers->yAxis.title.clear();
        auto &local = layers->AddArea();
        local.name = L"局域网";
        local.color = Rgb(0x008e83);
        local.fill = Rgb(0x00b897, .35f);
        auto &cloud = layers->AddArea();
        cloud.name = L"互联网";
        cloud.color = Rgb(0x8361ca);
        cloud.fill = Rgb(0x916be3, .32f);
        cloud.StackOn(local);
        const double volumes[] = {74, 93, 64, 108, 87, 51, 69};
        const double uploads[] = {20, 31, 26, 34, 19, 13, 22};
        for (int i = 0; i < 7; ++i) {
            in.Push(volumes[i]);
            out.Push(uploads[i]);
            latency.Push(48 + 14 * std::sin(1.6*i));
            local.Push(uploads[i] * 2);
            cloud.Push(volumes[i] - uploads[i]);
        }

        dense = pages->AddPage(new View);
        auto *traceLayout = new StackLayout;
        traceLayout->padX = 0;
        dense->SetLayout(traceLayout);
        dense->Add(new Label(L"滚轮放大尖峰，拖动平移，双击复位。悬停查看原始样本。"));
        auto *scope = dense->Add(new Chart);
        scope->SetAccessibleName(L"十万点波形");
        scope->height = 0;
        scope->title = L"100,000 个样本";
        scope->interaction = {true, true, true, true, ChartDrag::Pan};
        scope->xAxis = {{0, 100000}, 5};
        scope->xAxis.autoTicks = true;
        scope->yAxis = {{-1.2, 1.2}, 6};
        scope->yAxis.autoTicks = true;
        scope->xAxis.labelsVisible = scope->yAxis.labelsVisible = true;
        auto &signal = scope->AddLine();
        signal.downsample = true;
        signal.thickness = 1;
        signal.color = Rgb(0x1781d6);
        std::vector<ChartPoint> samples;
        samples.reserve(100000);
        for (int i = 0; i < 100000; ++i) {
            const double value = .35 * std::sin(i * .00048) + .16 * std::cos(i * .027)
                               + .07 * std::sin(i * .58);
            samples.push_back({double(i), i % 13601 == 6200 ? 1.1 : value});
        }
        signal.SetData(samples);
        history = pages->AddPage(new View);
        auto *historyLayout = new StackLayout;
        historyLayout->padX = 0;
        history->SetLayout(historyLayout);
        history->Add(new Label(L"模拟 48 小时服务器负载。滚轮放大，拖动查询其他时间段，双击复位。"));
        auto *server = history->Add(new Chart(std::make_shared<ServerHistory>()));
        server->SetAccessibleName(L"服务器历史负载");
        server->height = 0;
        server->title = L"CPU  ·  UTC";
        server->Series().color = Rgb(0x168a80);
        server->Series().downsample = true;
        server->interaction = {true, true, false, true, ChartDrag::Pan};
        server->xAxis.autoTicks = server->xAxis.labelsVisible = true;
        server->xAxis.time = ChartTime::UtcDateTime;
        server->yAxis.range = {0, 100};
        server->yAxis.labelsVisible = true;
        server->yAxis.title = L"%";
        radial = pages->AddPage(MakeRadialPage());
        pages->Show(monitor, PageTransition::None);
        Motion(true);
        Traffic();
        for (second = 0; second < 60; ++second) Sample();
    }

    void StartSampling() {
        clock.Start(this, 1000, [this] {
            if (!running || pages->Current() != monitor) return;
            Sample();
            ++second;
            if (!gpu->Scrolling()) gpu->ScrollTo(usage->Data().back().x);
        });
    }
};

} // namespace


int WINAPI wWinMain(HINSTANCE, HINSTANCE, wchar_t *, int) {
    micula::App app;
    ChartDemo window;
    app.Add(window);
    window.Build();
    if (!window.Create(900, 680, true, nullptr)) return 1;
    window.StartSampling();
    return app.Run();
}
