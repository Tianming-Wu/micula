#include <micula/micula.h>
using namespace micula;

struct RadialDemo : Window {
    const wchar_t *ClassName() const override { return L"Micula.RadialDemo"; }
    const wchar_t *Title() const override { return L"Micula  ·  径向图表"; }
    void MinSize(int *w, int *h) const override { *w = 660; *h = 480; }
    PageHost *pages = nullptr;
    View *page[6]{};
    RadialChart *charts[6]{};
    int current = 0;
    bool expanded = false;

    void Build() {
        auto *layout = new StackLayout;
        layout->padY = 16;
        SetLayout(layout);
        Add(new Segmented({L"饼图", L"环形图", L"立体投影", L"旭日图", L"玫瑰图", L"多环图"},0,[this](int i) {
            current = i;
            pages->Show(page[i], PageTransition::None);
            charts[i]->Replay();
        }));
        auto *tools = Add(new View);
        tools->SetLayout(new RowLayout);
        tools->Add(new ToggleSwitch(L"动画",true,[this](bool on) {
            for (auto *c : charts) {
                c->animation = {on,on,on,on,.42f,true};
                if (!on) c->FinishAnimations();
            }
        }));
        tools->Add(new View);
        tools->Add(new Button(L"重播", ButtonStyle::Standard,[this] { charts[current]->Replay(); }));
        tools->Add(new Button(L"更新数据", ButtonStyle::Accent,[this] {
            expanded = !expanded;
            for (auto *c : charts) {
                auto *n = &c->Root();
                while (n->Count()) n = &n->Child(0);
                n->SetValue(expanded ? 9 : 42);
            }
        }));
        pages = Add(new PageHost);
        charts[0] = new PieChart;
        charts[1] = new PieChart;
        charts[2] = new PieChart;
        charts[3] = new SunburstChart;
        charts[4] = new RoseChart;
        charts[5] = new MultiRingChart;
        auto populate = [](RadialNode &n) {
            n.Add(L"照片",42);
            n.Add(L"视频",26);
            n.Add(L"文档",16);
            n.Add(L"音乐",10);
            n.Add(L"其他",6);
        };
        for (int i=0; i<6; ++i) {
            page[i] = pages->AddPage(new View);
            auto *stack = new StackLayout;
            stack->padX = 0;
            page[i]->SetLayout(stack);
            auto &c = *page[i]->Add(charts[i]);
            c.height = 0;
            c.gap = 3;
            c.cornerRadius = 3;
            c.labels = RadialLabel::NamePercent;
            c.SetAccessibleName(L"存储空间分类");
            c.centerText = L"存储";
            if (i == 3) {
                auto &photo = c.Root().Add(L"照片");
                auto &trip = photo.Add(L"旅行");
                trip.Add(L"海边",42);
                trip.Add(L"山间",16);
                photo.Add(L"生活",24);
                auto &video = c.Root().Add(L"视频");
                video.Add(L"电影",38);
                video.Add(L"短片",22);
                c.Root().Add(L"文档",26);
                c.Root().Add(L"音乐",18);
                c.gap = 1.5f;
                c.cornerRadius = 1;
                c.centerText = L"磁盘";
            } else if (i == 5) {
                populate(c.Root().Add(L"本地"));
                populate(c.Root().Add(L"云端"));
                c.Root().Child(1).Child(0).SetValue(12);
            } else populate(c.Root());
            c.animation = {true,true,true,true,.42f,true};
            page[i]->Add(new Label(i == 3 ? L"点击目录下钻，点击中心返回上一级。占比以当前目录为准。" :
                i == 5 ? L"内圈为本地存储，外圈为云端存储。每一圈独立计算占比。" :
                i == 4 ? L"半径表示文件大小，所有类别使用相同角度。" :
                L"悬停查看大小，点击扇区突出显示，再次点击取消。"));
        }
        charts[1]->innerRadius = .62f;
        charts[2]->innerRadius = .38f;
        charts[2]->tilt = .58f;
        charts[2]->depth = 36;
        charts[2]->centerText.clear();
        charts[2]->selectionOffset = 16;
        pages->Show(page[0],PageTransition::None);
        charts[0]->Replay();
    }
};

int WINAPI wWinMain(HINSTANCE,HINSTANCE,wchar_t *,int) {
    RadialDemo window;
    window.Build();
    if (!window.Create(820,580,true,nullptr)) return 1;
    return window.Run();
}
