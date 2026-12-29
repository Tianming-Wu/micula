#include <micula/micula.h>

#include <shobjidl.h>

#include <string>

#pragma comment(lib, "shell32.lib")

using namespace micula;

namespace {

bool  autoClean = true;
int   olderThan = 3;               // which line of the list under it, not days
float freeGb    = 20.0f;
std::wstring archive = L"D:\\Archive\\Downloads";

int   when      = 1;               // when a cleanup starts: at sign-in, daily, weekly
int   hour      = 1;
bool  onBattery = false;

bool  downloads = true, desktop = false, screenshots = true;

const wchar_t *const kOlder[] = { L"1 day", L"1 week", L"2 weeks", L"30 days", L"60 days",
                                  L"90 days" };
const wchar_t *const kTimes[] = { L"Midnight", L"2:00", L"4:00", L"6:00", L"Noon", L"18:00" };
const wchar_t *const kWhen[]  = { L"At sign-in", L"Daily", L"Weekly" };

const NavItem kNav[] = {
    { glyph::kSettings, L"General" },
    { glyph::kCalendar, L"Schedule" },
    { glyph::kFolder,   L"Folders" },
    { glyph::kInfo,     L"About" },
};

std::wstring Gb(float v) {
    wchar_t b[16];
    swprintf(b, 16, L"%d GB", (int)(v + 0.5f));
    return b;
}

std::wstring PickFolder(HWND owner, const std::wstring &start) {
    std::wstring out;
    IFileOpenDialog *dlg = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(FileOpenDialog), nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&dlg))))
        return out;
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    IShellItem *at = nullptr;
    if (!start.empty() &&
        SUCCEEDED(SHCreateItemFromParsingName(start.c_str(), nullptr, IID_PPV_ARGS(&at)))) {
        dlg->SetFolder(at);
        at->Release();
    }
    IShellItem *item = nullptr;
    if (SUCCEEDED(dlg->Show(owner)) && SUCCEEDED(dlg->GetResult(&item))) {
        PWSTR path = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
            out = path;
            CoTaskMemFree(path);
        }
        item->Release();
    }
    dlg->Release();
    return out;
}

Card *Setting(ScrollView *sheet, Icon icon, const wchar_t *title, const wchar_t *detail) {
    return sheet->Add(new Card(icon, title, detail));
}

void ToggleCard(ScrollView *sheet, Icon icon, const wchar_t *title, const wchar_t *detail,
                bool *state) {
    Card *card = Setting(sheet, icon, title, detail);
    card->Set(new ToggleSwitch(L"", *state, [state](bool v) { *state = v; }));
    card->value = [state] { return *state ? L"On" : L"Off"; };
}

void GeneralPage(ScrollView *sheet) {
    ToggleCard(sheet, glyph::kDelete, L"Clean up automatically",
               L"Move files you haven't opened in a while", &autoClean);

    Card *older = Setting(sheet, glyph::kRecent, L"Move files older than",
                          L"Counted from when a file was last opened");
    older->Set(new DropDown({ kOlder[0], kOlder[1], kOlder[2], kOlder[3], kOlder[4], kOlder[5] },
                            olderThan, [](int i) { olderThan = i; }));

    Card *free = Setting(sheet, glyph::kDrive, L"Keep free space above",
                         L"Start early when space runs low");
    free->Set(new Slider(freeGb, 5.0f, 100.0f, 5.0f, [](float v) { freeGb = v; }));
    free->value = [] { return Gb(freeGb); };

    Card *where = Setting(sheet, glyph::kFolder, L"Archive folder", L"Where moved files go");
    auto *line = new View();
    line->SetLayout(new RowLayout());
    TextBox *path = line->Add(new TextBox());
    path->SetText(archive);
    path->pathField = true;
    path->onChange = [](const std::wstring &s) { archive = s; };
    line->Add(new Button(L"Browse", ButtonStyle::Standard, [path] {
        const std::wstring picked = PickFolder(nullptr, archive);
        if (picked.empty()) return;
        archive = picked;
        path->SetText(picked);
    }))->SetTips(L"Pick the folder with the shell's own dialog");
    where->Set(line);

    sheet->Add(new Heading(L"Appearance"));
    Card *theme = Setting(sheet, glyph::kColor, L"Theme", L"Follow Windows or pick one");
    theme->Set(new Segmented({ L"System", L"Light", L"Dark" }, (int)ThemeSetting(), [sheet](int i) {
        Theme((ThemeMode)i);
        if (Surface *w = sheet->surface()) w->ReloadTheme();
    }));

    sheet->Add(new Label(L"Last cleanup 2 hours ago, 1.4 GB moved", TextRole::Caption))->secondary =
        true;
    auto *actions = new View();
    actions->SetLayout(new RowLayout());
    actions->Add(new Button(L"Clean up now", ButtonStyle::Accent, [] {}))
        ->SetTips(L"Move everything the rules above match, and say so afterwards");
    actions->Add(new Button(L"View log", ButtonStyle::Standard, [] {}))->SetTips(L"What the last cleanup did, file by file");
    sheet->Add(actions);
}

void SchedulePage(ScrollView *sheet) {
    Card *run = Setting(sheet, glyph::kCalendar, L"Run", L"When a cleanup starts");
    run->Set(new Segmented({ kWhen[0], kWhen[1], kWhen[2] }, when, [](int i) { when = i; }));

    Card *time = Setting(sheet, glyph::kRecent, L"Time of day", L"For daily and weekly cleanups");
    DropDown *day = new DropDown({ kTimes[0], kTimes[1], kTimes[2], kTimes[3], kTimes[4],
                                   kTimes[5] }, hour, [](int i) { hour = i; });
    day->wrapAround = true;
    time->Set(day);

    ToggleCard(sheet, glyph::kBolt, L"Run on battery power", L"Off by default to save battery",
               &onBattery);
}

void FoldersPage(ScrollView *sheet) {
    ToggleCard(sheet, glyph::kFolder, L"Downloads", L"Files saved by browsers and other apps",
               &downloads);
    ToggleCard(sheet, glyph::kFolder, L"Desktop", L"Loose files on the desktop", &desktop);
    ToggleCard(sheet, glyph::kCamera, L"Screenshots", L"Pictures\\Screenshots", &screenshots);

    Card *more = Setting(sheet, glyph::kAdd, L"More folders",
                         L"Any folder can be cleaned up the same way");
    more->Set(new Button(L"Add folder", ButtonStyle::Standard, [] {}));
}

void AboutPage(ScrollView *sheet) {
    Setting(sheet, glyph::kInfo, L"Folder Cleanup 1.0",
            L"An example program for Micula. It does not move or delete anything.");
    Setting(sheet, glyph::kSettings, L"Built with Micula " MICULA_VERSION_STRING,
            L"Header-only Fluent controls for Win32");
}

void BuildTree(Widget *root) {
    auto *whole = new StackLayout();
    whole->padX = 0.0f;
    root->SetLayout(whole);

    NavigationView *nav = root->Add(new NavigationView());
    nav->pane->style = PaneStyle::Fixed;
    nav->pane->ownToggle = false;
    nav->pane->openW = 184.0f;

    ScrollView *sheets[4] = {
        nav->AddPage(kNav[0], new ScrollView()),
        nav->AddPage(kNav[1], new ScrollView()),
        nav->AddPage(kNav[2], new ScrollView()),
        nav->AddPage(kNav[3], new ScrollView()),
    };
    for (int i = 0; i < 4; i++) sheets[i]->Add(new PageTitle(kNav[i].label.Source()));

    GeneralPage(sheets[0]);
    SchedulePage(sheets[1]);
    FoldersPage(sheets[2]);
    AboutPage(sheets[3]);

    nav->Select(0);
}
struct SettingsWindow : Window {
    Tips tips{ *this };

    const wchar_t *ClassName() const override { return L"MiculaSettings"; }
    const wchar_t *Title() const override { return L"Folder Cleanup"; }
    void MinSize(int *w, int *h) const override { *w = 680; *h = 600; }

    SettingsWindow() { BuildTree(EnsureContent()); }
};

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, wchar_t *, int) {
    micula::App app;
    SettingsWindow window;
    app.Add(window);
    if (!window.Create(780, 640, true, nullptr)) return 1;
    return app.Run();
}
