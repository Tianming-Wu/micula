#include <micula/micula.h>
#include <psapi.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>

using namespace micula;
using Microsoft::WRL::ComPtr;
using Clock = std::chrono::steady_clock;

static void Require(bool ok) {
    if (!ok) {
        std::fprintf(stderr, "Tree benchmark initialization or validation failed\n");
        std::exit(1);
    }
}

static double PrivateMiB() {
    PROCESS_MEMORY_COUNTERS_EX info{};
    Require(GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&info),
                                 sizeof(info)) != 0);
    return double(info.PrivateUsage) / (1024 * 1024);
}

static double Ms(Clock::time_point start, Clock::time_point end) {
    return std::chrono::duration<double, std::milli>(end - start).count();
}

struct BenchmarkWindow : Window {
    const wchar_t *ClassName() const override { return L"Micula.TreeBenchmark"; }
    const wchar_t *Title() const override { return L"Tree benchmark"; }
};

int main(int argc, char **argv) {
    const int groups = argc > 1 ? std::atoi(argv[1]) : 100;
    Require(groups > 0 && groups <= 1000);
    BenchmarkWindow window;
    window.showCommand = SW_HIDE;
    Require(window.Create(800, 720, true, nullptr));
    ComPtr<ID2D1DeviceContext> dc;
    Require(SUCCEEDED(Device().d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc)));
    ComPtr<ID2D1SolidColorBrush> brush;
    Require(SUCCEEDED(dc->CreateSolidColorBrush(Rgb(0), &brush)));
    Painter p{dc.Get(), brush.Get(), &window.fonts, &window.pal};
    ComPtr<ID2D1Bitmap1> target;
    auto props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    Require(SUCCEEDED(dc->CreateBitmap(D2D1::SizeU(800, 720), nullptr, 0, &props, &target)));
    dc->SetTarget(target.Get());

    auto &tree = *window.EnsureContent()->Add(new TreeView);
    tree.rect = tree.drawn = Rect(0, 0, 800, 720);
    tree.placed = true;
    Room room{};
    room.width = 800;
    room.height = 720;
    room.spec = &tree.layout->spec;
    int peak = 0, created = 0;
    tree.createRow = [&](TreeNode &node) -> Widget * {
        ++created;
        return new Label(node.TextSource());
    };
    auto layout = [&] {
        tree.layout->Arrange(room, tree.rect);
        tree.layout->Glide(0);
        tree.Tick(1.f / 60);
        peak = (std::max)(peak, tree.RealizedCount());
    };
    auto draw = [&] {
        dc->BeginDraw();
        dc->Clear(Rgb(0xffffff));
        PaintTree(p, &tree, 0, 0);
        Require(SUCCEEDED(dc->EndDraw()));
    };
    auto run = [&](const char *name, int frames, auto edit) {
        std::vector<double> cpu, access, paint, total;
        created = peak = 0;
        for (int i = 0; i < frames; ++i) {
            auto start = Clock::now();
            edit(i);
            layout();
            auto afterLayout = Clock::now();
            window.UiaAnnounce();
            auto afterUia = Clock::now();
            draw();
            auto end = Clock::now();
            cpu.push_back(Ms(start, afterLayout));
            access.push_back(Ms(afterLayout, afterUia));
            paint.push_back(Ms(afterUia, end));
            total.push_back(Ms(start, end));
        }
        auto quantile = [](auto &values, int percent) {
            std::sort(values.begin(), values.end());
            return values[(values.size() * percent + 99) / 100 - 1];
        };
        std::printf("%-12s %4d frames  p50(ms) edit+layout %.3f UIA %.3f draw %.3f total %.3f  p95 %.3f  peak %d created %d\n",
                    name, frames, quantile(cpu, 50), quantile(access, 50), quantile(paint, 50), quantile(total, 50),
                    quantile(total, 95), peak, created);
        Require(peak > 0 && peak < 150);
    };
    Animations(false);
    const auto &uia = uiaapi::Get();
    std::printf("UIA available %d, listening %d\n", int(uia.Ready()), int(uia.Ready() && uia.ClientsAreListening()));
    auto before = PrivateMiB();
    auto start = Clock::now();
    for (int g = 0; g < groups; ++g) {
        auto *group = tree.Add(L"Group " + std::to_wstring(g));
        for (int i = 0; i < 1000; ++i)
            group->Add(L"Record " + std::to_wstring(g * 1000 + i))->SetHeight(i % 2 ? 48.f : 32.f);
    }
    tree.ExpandAll();
    Require(tree.VisibleCount() == groups * 1001 && tree.ContentHeight() == groups * 40036.f);
    std::printf("%d rows, build+index %.2f ms, private delta %.2f MiB\n", tree.VisibleCount(),
                Ms(start, Clock::now()), PrivateMiB() - before);
    run("warmup", 10, [](int) {});
    std::printf("After warmup private delta %.2f MiB\n", PrivateMiB() - before);
    Animations(true);
    run("scroll", 300, [&](int i) { tree.ScrollTo(float(i * 96), false); });
    run("jump", 100, [&](int i) { tree.ScrollTo(i % 2 ? 0.f : tree.ScrollMax(), false); });
    Animations(false);
    auto *group = tree.At(groups / 2);
    auto *first = tree.At(0, group);
    run("rename", 40, [&](int i) { first->SetText(i % 2 ? L"Name A" : L"Name B"); });
    run("collapse", 40, [&](int i) { group->Expand(i % 2 != 0); });
    TreeNode *added = nullptr;
    run("insert/erase", 40, [&](int i) {
        if (i % 2) tree.Remove(added);
        else added = tree.Insert(group, 500, L"Temporary");
    });
    auto *moved = tree.At(0, group);
    run("move", 40, [&](int i) { Require(tree.Move(moved, group, i % 2 ? 0 : 999)); });
    Require(tree.VisibleCount() == groups * 1001);
    tree.checkMode = TreeCheckMode::Independent;
    window.UiaAnnounce();
    run("toggle", 40, [&](int i) { first->SetChecked(i % 2 == 0); });
    auto *nav = window.EnsureContent()->Add(new SideNav);
    for (int i = 0; i < 1000; ++i)
        nav->items.push_back({glyph::kHome, L"Page"});
    window.UiaAnnounce();
    auto navStart = Clock::now();
    for (int i = 0; i < 100; ++i) window.UiaAnnounce();
    std::printf("UIA with 1000 navigation rows: %.3f ms per unchanged frame\n", Ms(navStart, Clock::now()) / 100);
    dc->SetTarget(nullptr);
    DestroyWindow(window.hwnd);
}
