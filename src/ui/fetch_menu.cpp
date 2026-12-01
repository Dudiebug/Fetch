#include "ui/fetch_menu.h"
#include "match/hsm_hud_style.h"
#include "ui/umg.h"
#include "log.h"
#include <windows.h>
#include <map>

namespace fetch::ui {
using namespace hsm;
using namespace hsm::ue;
using namespace hsm::ui;
using namespace hsm::style;
namespace clone = hsm::clone;
namespace online = hsm::clone::online;

namespace {
constexpr ULONGLONG kScanEveryMs = 1000;
constexpr int kZOrder = 70;            // over the HUD's own widgets
constexpr float kWindowW = 920, kValueW = 240;   // the window grows down to fit its lines
constexpr Rgba kClear{1, 1, 1, 0};     // a button's own look: none (its frame and face are panels)
constexpr Rgba kShade{0, 0, 0, 0.55f}; // the backdrop over the game

// A button drawn as HSMMod's cards are: a 2 px frame round a face, coloured by hand on hover and when chosen.
struct Card {
    Button button;
    Panel frame, face;
};
struct Line {
    Card card;
    Text label, help, value;
    Fixed toggle, valueBox;
    Panel track, knob;
};
struct DropRow {
    Card card;
    Text label, hint;
};
struct Drop {
    Panel box;
    std::array<DropRow, clone::kDropShown> items;
    Text more;
};
// The ONLINE tab: a toolbar card, a photo tile, and the open card's head (big photo, title, detail, description).
struct Tool {
    Card card;
    Text label;
};
struct TileW {
    Card card;
    Icon photo;
    Text band, name, sub;
};
constexpr float kTilePhotoW = 120, kTilePhotoH = 160, kCardPhotoW = 180, kCardPhotoH = 240;
// A photo made into a texture, kept while the engine has it (ImportBufferAsTexture2D's textures are not rooted: an Image
// holding one keeps it; the rest may go, and are made again).
struct Tex {
    int64_t updated = 0;
    UObject* texture = nullptr;
    int32_t index = -1;
    UClass* cls = nullptr;
    bool failed = false;
};
struct Widgets {
    UClass* hudClass = nullptr;
    UObject* hud = nullptr; int32_t hudIndex = -1;
    ULONGLONG nextScan = 0, nextLive = 0;
    bool built = false, ok = false;            // the HUD kit (the overlay's)
    Kit kit;
    bool menuBuilt = false, menuOk = false;    // the menu's own kit, which takes clicks
    Kit menuKit;
    Button backdrop;
    Fixed window;
    Text subtitle, note, hint;
    Panel pill;
    Button close;
    std::array<Card, clone::kMenuTabs> tabs;
    std::array<Text, clone::kMenuTabs> tabText;
    std::array<Line, clone::kMenuLines> lines;
    std::array<Drop, clone::kTabRowsMax> drops;
    std::array<Text, kStatusParts> status;
    Box statusParts;
    Text webStatus;
    // ONLINE
    Box web, tools, cardHead;
    Grid grid;
    std::array<Tool, online::kTools> tool;
    std::array<TileW, online::kTilesShown> tiles;
    Text webTitle, webMore, cardTitle, cardInfo, cardText;
    Icon cardPhoto;
    std::map<std::string, Tex> textures;
    // While the menu is open: the HUD's and its root canvas's visibility, put back on close (-1: left as it was).
    bool shown = false;
    int hudVis = -1, rootVis = -1;
    bool clickLogged = false;
} w;
uint32_t g_builds = 0;   // HudKit: one more each time the widgets are made on a HUD
bool g_visLogged = false;

Text MakeText(Kit& kit, float size, Rgba color) {
    Text t = kit.MakeText();
    if (!t) return t;
    t.Font(size, 0);
    t.Color(color);
    t.Align(Justify::Left);
    return t;
}

bool MakeCard(Kit& kit, Card& c, Margin pad) {
    c.button = kit.MakeButton();
    c.frame = kit.MakePanel();
    c.face = kit.MakePanel();
    if (!c.button || !c.frame || !c.face) return false;
    c.button.Background(kClear);
    c.button.Content(c.frame).Padding({0, 0, 0, 0}).Align(HAlign::Fill, VAlign::Fill);
    c.frame.Color(kMenuFrame);
    c.frame.Padding({2, 2, 2, 2});
    c.frame.Content(c.face).Align(HAlign::Fill, VAlign::Fill);
    c.face.Color(kMenuCard);
    c.face.Padding(pad);
    return true;
}

void Paint(Card& c, bool chosen, bool hovered) {
    c.frame.Color(chosen ? kMenuAccent : hovered ? kMenuFrameHover : kMenuFrame);
    c.face.Color(hovered ? kMenuCardHover : kMenuCard);
}

// The HUD kit: the overlay and the life card go on it. It takes no clicks.
bool BuildHud() {
    w.built = true;
    ++g_builds;
    w.kit = Kit(w.hud, Vis::HitTestInvisible);
    if (!w.kit.Root()) { HSM_LOG("fetch: menu: UI_HUD root is not a CanvasPanel; no menu"); return false; }
    if (!ProbeFont(w.kit, w.hud)) HSM_LOG("fetch: menu: no font could be copied from the game; the menu uses the engine's own");
    return true;
}

bool BuildLine(Box& column, Line& l) {
    Kit& k = w.menuKit;
    if (!MakeCard(k, l.card, {16, 9, 14, 9})) return false;
    column.Add(l.card.button).Align(HAlign::Fill, VAlign::Top).Padding({0, 3, 0, 3});
    Box row = k.MakeRow();
    Box words = k.MakeColumn();
    l.label = MakeText(k, 17, kMenuText);
    l.help = MakeText(k, 12, kMenuDim);
    l.value = MakeText(k, 15, kMenuText);
    l.toggle = k.MakeFixed();
    l.valueBox = k.MakeFixed();
    l.track = k.MakePanel();
    l.knob = k.MakePanel();
    Panel field = k.MakePanel();
    Fixed knobBox = k.MakeFixed();
    if (!row || !words || !l.label || !l.help || !l.value || !l.toggle || !l.valueBox || !l.track || !l.knob || !field || !knobBox) return false;
    l.card.face.Content(row).Align(HAlign::Fill, VAlign::Center);
    row.Add(words).Fill(1).Align(HAlign::Fill, VAlign::Center);
    words.Add(l.label).Align(HAlign::Fill, VAlign::Top);
    words.Add(l.help).Align(HAlign::Fill, VAlign::Top).Padding({0, 2, 0, 0});
    l.help.Wrap(true);
    // A toggle: a 44x24 track with an 18 px knob at its left (off) or right (on).
    l.toggle.Width(44); l.toggle.Height(24);
    row.Add(l.toggle).Auto().Align(HAlign::Right, VAlign::Center).Padding({16, 0, 0, 0});
    l.toggle.Content(l.track).Align(HAlign::Fill, VAlign::Fill);
    l.track.Padding({3, 3, 3, 3});
    knobBox.Width(18); knobBox.Height(18);
    l.track.Content(knobBox).Align(HAlign::Left, VAlign::Center);
    knobBox.Content(l.knob).Align(HAlign::Fill, VAlign::Fill);
    l.knob.Color(kMenuText);
    // A choice or a button: its value in a 240 px field.
    l.valueBox.Width(kValueW);
    row.Add(l.valueBox).Auto().Align(HAlign::Right, VAlign::Center).Padding({16, 0, 0, 0});
    l.valueBox.Content(field).Align(HAlign::Fill, VAlign::Fill);
    field.Color(kMenuPanel);
    field.Padding({12, 6, 12, 6});
    field.Content(l.value).Align(HAlign::Fill, VAlign::Center);
    return true;
}

bool BuildDrop(Box& column, Drop& d) {
    Kit& k = w.menuKit;
    d.box = k.MakePanel();
    Box list = k.MakeColumn();
    if (!d.box || !list) return false;
    column.Add(d.box).Align(HAlign::Fill, VAlign::Top).Padding({kWindowW - 48 - kValueW - 30, 0, 0, 4});
    d.box.Color(kMenuFrame);
    d.box.Padding({2, 2, 2, 2});
    d.box.Content(list).Align(HAlign::Fill, VAlign::Top);
    for (DropRow& r : d.items) {
        if (!MakeCard(k, r.card, {12, 5, 12, 5})) return false;
        list.Add(r.card.button).Align(HAlign::Fill, VAlign::Top);
        Box row = k.MakeRow();
        r.label = MakeText(k, 15, kMenuText);
        r.hint = MakeText(k, 12, kMenuDim);
        if (!row || !r.label || !r.hint) return false;
        r.card.face.Content(row).Align(HAlign::Fill, VAlign::Center);
        row.Add(r.label).Fill(1).Align(HAlign::Fill, VAlign::Center);
        row.Add(r.hint).Auto().Align(HAlign::Right, VAlign::Center).Padding({10, 0, 0, 0});
    }
    d.more = MakeText(k, 12, kMenuDim);
    if (!d.more) return false;
    list.Add(d.more).Align(HAlign::Fill, VAlign::Top).Padding({12, 3, 12, 3});
    d.box.Show(false);
    return true;
}

bool BuildTile(Grid& grid, TileW& t, int at) {
    Kit& k = w.menuKit;
    if (!MakeCard(k, t.card, {6, 6, 6, 6})) return false;
    grid.Add(t.card.button, at / online::kTilesAcross, at % online::kTilesAcross).Align(HAlign::Fill, VAlign::Fill);
    Box col = k.MakeColumn();
    Fixed box = k.MakeFixed();
    t.photo = k.MakeIcon();
    t.band = MakeText(k, 11, kMenuAccentInk);
    t.name = MakeText(k, 14, kMenuText);
    t.sub = MakeText(k, 11, kMenuDim);
    if (!col || !box || !t.photo || !t.band || !t.name || !t.sub) return false;
    t.card.face.Content(col).Align(HAlign::Fill, VAlign::Top);
    box.Width(kTilePhotoW); box.Height(kTilePhotoH);
    col.Add(box).Align(HAlign::Center, VAlign::Top);
    box.Content(t.photo).Align(HAlign::Fill, VAlign::Fill);
    t.photo.Size({kTilePhotoW, kTilePhotoH});
    t.photo.Color(kMenuPanel);
    t.band.Wrap(true);
    col.Add(t.band).Align(HAlign::Fill, VAlign::Top).Padding({0, 4, 0, 0});
    col.Add(t.name).Align(HAlign::Fill, VAlign::Top).Padding({0, 2, 0, 0});
    col.Add(t.sub).Align(HAlign::Fill, VAlign::Top);
    return true;
}

// ONLINE's own widgets, between the tabs and the lines: a title, the toolbar, the tiles and the open card's head.
bool BuildWeb(Box& column) {
    Kit& k = w.menuKit;
    w.web = k.MakeColumn();
    w.tools = k.MakeRow();
    w.grid = k.MakeGrid();
    w.cardHead = k.MakeRow();
    w.webTitle = MakeText(k, 17, kBone);
    w.webMore = MakeText(k, 12, kMenuDim);
    if (!w.web || !w.tools || !w.grid || !w.cardHead || !w.webTitle || !w.webMore) return false;
    column.Add(w.web).Align(HAlign::Fill, VAlign::Top);
    w.web.Add(w.webTitle).Align(HAlign::Fill, VAlign::Top).Padding({2, 0, 0, 6});
    w.web.Add(w.tools).Align(HAlign::Fill, VAlign::Top).Padding({0, 0, 0, 6});
    for (int i = 0; i < online::kTools; ++i) {
        Tool& t = w.tool[size_t(i)];
        if (!MakeCard(k, t.card, {10, 6, 10, 6})) return false;
        w.tools.Add(t.card.button).Fill(1).Align(HAlign::Fill, VAlign::Fill).Padding({i ? 3.f : 0.f, 0, i + 1 == online::kTools ? 0.f : 3.f, 0});
        t.label = MakeText(k, 14, kMenuText);
        if (!t.label) return false;
        t.label.Align(Justify::Center);
        t.card.face.Content(t.label).Align(HAlign::Center, VAlign::Center);
    }
    w.web.Add(w.grid).Align(HAlign::Fill, VAlign::Top);
    w.grid.SlotPadding({3, 3, 3, 3});
    for (int i = 0; i < online::kTilesShown; ++i)
        if (!BuildTile(w.grid, w.tiles[size_t(i)], i)) return false;
    w.web.Add(w.webMore).Align(HAlign::Fill, VAlign::Top).Padding({2, 4, 0, 0});
    // The open card: its photo at the left; title, detail and description at the right.
    Fixed box = k.MakeFixed();
    Box words = k.MakeColumn();
    w.cardPhoto = k.MakeIcon();
    w.cardTitle = MakeText(k, 22, kMenuAccentInk);
    w.cardInfo = MakeText(k, 14, kMenuText);
    w.cardText = MakeText(k, 13, kMenuDim);
    if (!box || !words || !w.cardPhoto || !w.cardTitle || !w.cardInfo || !w.cardText) return false;
    w.web.Add(w.cardHead).Align(HAlign::Fill, VAlign::Top).Padding({0, 0, 0, 8});
    box.Width(kCardPhotoW); box.Height(kCardPhotoH);
    w.cardHead.Add(box).Auto().Align(HAlign::Left, VAlign::Top);
    box.Content(w.cardPhoto).Align(HAlign::Fill, VAlign::Fill);
    w.cardPhoto.Size({kCardPhotoW, kCardPhotoH});
    w.cardHead.Add(words).Fill(1).Align(HAlign::Fill, VAlign::Top).Padding({16, 0, 0, 0});
    words.Add(w.cardTitle).Align(HAlign::Fill, VAlign::Top);
    words.Add(w.cardInfo).Align(HAlign::Fill, VAlign::Top).Padding({0, 4, 0, 0});
    words.Add(w.cardText).Align(HAlign::Fill, VAlign::Top).Padding({0, 8, 0, 0});
    w.cardInfo.Wrap(true);
    w.cardText.Wrap(true);
    w.web.Show(false);
    return true;
}

// A photo's texture: from the cache while the engine still has it, else made from its PNG (one a tick: `budget`).
UObject* PhotoTexture(const std::string& id, const MenuView& view, int& budget) {
    if (!view.photos) return nullptr;
    const auto have = view.photos->find(id);
    if (have == view.photos->end()) return nullptr;
    Tex& t = w.textures[id];
    if (t.updated != have->second.first) t = Tex{have->second.first};
    if (t.texture && ObjectAt(t.index) == t.texture && ClassOf(t.texture) == t.cls) return t.texture;
    t.texture = nullptr;
    if (t.failed || budget <= 0) return nullptr;
    --budget;
    const std::string& png = have->second.second;
    UObject* cls = FindObject("KismetRenderingLibrary", "Class");
    UObject* lib = cls ? DefaultObject(reinterpret_cast<UClass*>(cls)) : nullptr;
    if (!lib || png.empty()) { t.failed = true; return nullptr; }
    std::string bytes = png;   // read by the engine; ours
    FByteArray buffer{reinterpret_cast<uint8_t*>(bytes.data()), int32_t(bytes.size()), int32_t(bytes.size())};
    Call c(lib, "ImportBufferAsTexture2D");
    c.set<UObject*>("WorldContextObject", w.hud).set("Buffer", buffer);
    UObject* tex = c.invoke() ? c.get<UObject*>("ReturnValue") : nullptr;
    if (!tex) {
        t.failed = true;
        HSM_LOG("fetch: online: the photo of %s could not be made into a texture", id.c_str());
        return nullptr;
    }
    t.texture = tex;
    t.index = ObjectIndex(tex);
    t.cls = ClassOf(tex);
    if (w.textures.size() > 200) {   // old ones: dropped (the engine collects them)
        for (auto it = w.textures.begin(); it != w.textures.end();) it = it->first == id ? std::next(it) : w.textures.erase(it);
    }
    return tex;
}

void ShowPhoto(Icon& icon, UObject* tex) {
    icon.Texture(tex);
    icon.Color(tex ? Rgba{1, 1, 1, 1} : kMenuPanel);
}

// The menu: built the first time it opens on each HUD, on a kit of its own whose widgets take the mouse.
bool BuildMenu() {
    w.menuBuilt = true;
    w.menuKit = Kit(w.hud, Vis::Visible);
    Kit& k = w.menuKit;
    Canvas root = k.Root();
    if (!root) return false;
    ProbeFont(k, w.hud);
    // The backdrop: the whole screen, dimmed; a click on it is a click on none of the menu.
    w.backdrop = k.MakeButton();
    Panel shade = k.MakePanel();
    if (!w.backdrop || !shade) return false;
    w.backdrop.Background(kClear);
    root.Add(w.backdrop).Anchor({{0, 0}, {1, 1}}, {0, 0}).Offsets({0, 0, 0, 0}).Z(kZOrder);
    w.backdrop.Content(shade).Padding({0, 0, 0, 0}).Align(HAlign::Fill, VAlign::Fill);
    shade.Color(kShade);
    // The window.
    w.window = k.MakeFixed();
    Panel frame = k.MakePanel(), back = k.MakePanel();
    Box column = k.MakeColumn();
    if (!w.window || !frame || !back || !column) return false;
    w.window.Width(kWindowW);
    root.Add(w.window).Anchor({{0.5, 0.5}, {0.5, 0.5}}, {0.5, 0.5}).AutoSize().Z(kZOrder + 1);
    w.window.Content(frame).Align(HAlign::Fill, VAlign::Fill);
    frame.Color(kMenuFrame);
    frame.Padding({2, 2, 2, 2});
    frame.Content(back).Align(HAlign::Fill, VAlign::Fill);
    back.Color(kMenuBg);
    back.Padding({24, 16, 24, 14});
    back.Content(column).Align(HAlign::Fill, VAlign::Fill);
    // Header: FETCH and a line under it; GAME PAUSED; the close button.
    Box header = k.MakeRow(), titles = k.MakeColumn();
    Text name = MakeText(k, 28, kMenuAccentInk);
    w.subtitle = MakeText(k, 13, kMenuDim);
    w.pill = k.MakePanel();
    Text pillText = MakeText(k, 12, kBone);
    w.close = k.MakeButton();
    Panel closeFace = k.MakePanel();
    Text closeText = MakeText(k, 18, kMenuText);
    if (!header || !titles || !name || !w.subtitle || !w.pill || !pillText || !w.close || !closeFace || !closeText) return false;
    column.Add(header).Align(HAlign::Fill, VAlign::Top).Padding({0, 0, 0, 12});
    header.Add(titles).Fill(1).Align(HAlign::Fill, VAlign::Center);
    titles.Add(name).Align(HAlign::Left, VAlign::Top);
    name.Set("FETCH");
    titles.Add(w.subtitle).Align(HAlign::Left, VAlign::Top);
    header.Add(w.pill).Auto().Align(HAlign::Right, VAlign::Center).Padding({0, 0, 14, 0});
    w.pill.Color(kMenuAccent);
    w.pill.Padding({10, 4, 10, 4});
    w.pill.Content(pillText).Align(HAlign::Center, VAlign::Center);
    pillText.Set("GAME PAUSED");
    header.Add(w.close).Auto().Align(HAlign::Right, VAlign::Center);
    w.close.Background(kClear);
    w.close.Content(closeFace).Padding({0, 0, 0, 0}).Align(HAlign::Fill, VAlign::Fill);
    closeFace.Color(kMenuCard);
    closeFace.Padding({12, 4, 12, 4});
    closeFace.Content(closeText).Align(HAlign::Center, VAlign::Center);
    closeText.Set("X");
    // Tabs.
    Box tabs = k.MakeRow();
    if (!tabs) return false;
    column.Add(tabs).Align(HAlign::Fill, VAlign::Top).Padding({0, 0, 0, 10});
    for (int t = 0; t < clone::kMenuTabs; ++t) {
        Card& c = w.tabs[size_t(t)];
        if (!MakeCard(k, c, {6, 7, 6, 7})) return false;
        tabs.Add(c.button).Fill(1).Align(HAlign::Fill, VAlign::Fill).Padding({t == 0 ? 0.f : 3.f, 0, t + 1 == clone::kMenuTabs ? 0.f : 3.f, 0});
        Text& tx = w.tabText[size_t(t)];
        tx = MakeText(k, 13, kMenuDim);
        if (!tx) return false;
        tx.Align(Justify::Center);
        c.face.Content(tx).Align(HAlign::Center, VAlign::Center);
        tx.Set(clone::TabName(clone::MenuTab(t)));
    }
    if (!BuildWeb(column)) return false;
    // The lines; a dropdown under each of the first kTabRowsMax (a tab's rows).
    Box lines = k.MakeColumn();
    if (!lines) return false;
    column.Add(lines).Fill(1).Align(HAlign::Fill, VAlign::Top);
    for (int i = 0; i < clone::kMenuLines; ++i) {
        if (!BuildLine(lines, w.lines[size_t(i)])) return false;
        if (i < clone::kTabRowsMax && !BuildDrop(lines, w.drops[size_t(i)])) return false;
    }
    w.note = MakeText(k, 14, kMenuWarn);
    if (!w.note) return false;
    column.Add(w.note).Align(HAlign::Fill, VAlign::Top).Padding({2, 4, 0, 4});
    // Status strip: recording, clone, last life.
    Panel strip = k.MakePanel();
    Box parts = k.MakeRow();
    if (!strip || !parts) return false;
    column.Add(strip).Align(HAlign::Fill, VAlign::Bottom).Padding({0, 6, 0, 8});
    strip.Color(kMenuPanel);
    strip.Padding({14, 8, 14, 8});
    Box stripCol = k.MakeColumn();
    w.webStatus = MakeText(k, 14, kMenuText);
    if (!stripCol || !w.webStatus) return false;
    strip.Content(stripCol).Align(HAlign::Fill, VAlign::Center);
    stripCol.Add(parts).Align(HAlign::Fill, VAlign::Center);
    stripCol.Add(w.webStatus).Align(HAlign::Fill, VAlign::Center);
    w.webStatus.Show(false);
    w.statusParts = parts;
    static constexpr const char* kCaptions[kStatusParts] = {"RECORDING", "CLONE", "LAST LIFE"};
    for (int i = 0; i < kStatusParts; ++i) {
        Box part = k.MakeColumn();
        Text cap = MakeText(k, 11, kMenuDim);
        Text& v = w.status[size_t(i)];
        v = MakeText(k, 14, kMenuText);
        if (!part || !cap || !v) return false;
        parts.Add(part).Fill(1).Align(HAlign::Fill, VAlign::Center).Padding({i ? 12.f : 0.f, 0, 0, 0});
        part.Add(cap).Align(HAlign::Fill, VAlign::Top);
        part.Add(v).Align(HAlign::Fill, VAlign::Top);
        cap.Set(kCaptions[i]);
    }
    w.hint = MakeText(k, 12, kMenuDim);
    if (!w.hint) return false;
    column.Add(w.hint).Align(HAlign::Fill, VAlign::Bottom);
    w.backdrop.Show(false);
    w.window.Show(false);
    HSM_LOG("fetch: menu: added to UI_HUD (mouse and keys)");
    return true;
}

void Reset() { UClass* cls = w.hudClass; w = Widgets{}; w.hudClass = cls; }

// Sits on the UI_HUD that is on screen: the game swaps it on a respawn or a new round, and the widgets go with the old one.
bool Attach() {
    const ULONGLONG now = GetTickCount64();
    if (!w.hudClass) {
        if (now < w.nextScan) return false;
        if (!(w.hudClass = FindClass("UI_HUD_C"))) { w.nextScan = now + kScanEveryMs; return false; }
    }
    if (!w.hud || ObjectAt(w.hudIndex) != w.hud || ClassOf(w.hud) != w.hudClass) {
        if (w.hud) Reset();
        if (now < w.nextScan) return false;
        w.nextScan = now + kScanEveryMs;
        w.hud = OnScreen(FindInstances("UI_HUD_C"));
        if (!w.hud) return false;
        w.hudIndex = ObjectIndex(w.hud);
    }
    if (now >= w.nextLive) {
        w.nextLive = now + kScanEveryMs;
        if (!InViewport(w.hud)) {
            UObject* on = OnScreen(FindInstances("UI_HUD_C"));
            if (!on) { Reset(); return false; }
            if (on != w.hud) { Reset(); w.hud = on; w.hudIndex = ObjectIndex(on); w.nextLive = now + kScanEveryMs; }
        }
    }
    return true;
}

bool Ready() {
    if (!Attach()) return false;
    if (!w.built) w.ok = BuildHud();
    return w.ok;
}

// A HitTestInvisible HUD or root canvas passes no click to anything under it, the menu's buttons included: while the menu is
// open they are SelfHitTestInvisible (themselves still take no clicks; their children may).
int Passable(UObject* widget) {
    uint8_t* v = widget ? Field<uint8_t>(widget, "Visibility") : nullptr;
    if (!v) return -2;
    const int was = *v;
    if (was == int(Vis::HitTestInvisible)) Call(widget, "SetVisibility").set<uint8_t>("InVisibility", uint8_t(Vis::SelfHitTestInvisible)).invoke();
    return was;
}
void PutBack(UObject* widget, int was) {
    if (widget && was == int(Vis::HitTestInvisible)) Call(widget, "SetVisibility").set<uint8_t>("InVisibility", uint8_t(was)).invoke();
}

void Show(bool on) {
    if (on == w.shown) return;
    w.shown = on;
    UObject* root = w.menuKit.Root().get();
    if (on) {
        w.hudVis = Passable(w.hud);
        w.rootVis = Passable(root);
        if (!g_visLogged) {
            g_visLogged = true;
            HSM_LOG("fetch: menu: UI_HUD visibility %d, its root canvas %d (3 = passes no clicks: made 4 while the menu is open; -2 not read)",
                    w.hudVis, w.rootVis);
        }
    } else {
        PutBack(w.hud, w.hudVis);
        PutBack(root, w.rootVis);
        w.hudVis = w.rootVis = -1;
    }
    w.backdrop.Show(on);
    w.window.Show(on);
}

void Draw(Line& l, const clone::MenuLine& m, bool hovered) {
    l.label.Set(m.label);
    l.label.Color(!m.enabled ? kMenuDim : m.chosen ? kBone : kMenuText);
    l.help.Set(m.help);
    const bool toggle = m.kind == clone::LineKind::Toggle;
    l.toggle.Show(toggle);
    l.valueBox.Show(!toggle && !m.value.empty());
    if (toggle) {
        l.track.Color(m.on ? kMenuAccent : kMenuFrame);
        l.track.ContentAlign(m.on ? HAlign::Right : HAlign::Left, VAlign::Center);
        l.knob.Color(m.enabled ? kMenuText : kMenuDim);
    } else {
        l.value.Set(m.value);
        l.value.Color(!m.enabled ? kMenuDim : m.armed ? kMenuWarn : m.on ? kMenuOk : m.kind == clone::LineKind::Button ? kMenuAccentInk : kMenuText);
    }
    Paint(l.card, m.chosen, hovered && m.enabled);
}
}  // namespace

bool MenuCanShow() { return Attach(); }

bool HudKit(Kit*& kit, uint32_t& hud) {
    if (!Ready()) return false;
    kit = &w.kit; hud = g_builds;
    return true;
}

bool HudStill(uint32_t hud) { return Attach() && w.built && w.ok && g_builds == hud; }

MenuClick MenuTick(bool open, const MenuView& view) {
    MenuClick click;
    if (!open) { if (w.menuOk) Show(false); return click; }
    if (!Ready()) return click;
    if (!w.menuBuilt) {
        w.menuOk = BuildMenu();
        if (!w.menuOk) HSM_LOG("fetch: menu: could not make the menu's widgets; the keys still work, nothing is drawn");
    }
    if (!w.menuOk) return click;
    Show(true);
    const clone::MenuPage& p = view.page;
    w.subtitle.Set(p.merge ? p.title : view.web ? std::string("Recordings other players shared, and yours") : std::string("Settings are kept in Fetch.ini as you change them"));
    w.pill.Show(view.paused);
    auto take = [&](MenuClick::Kind kind, int index) {
        if (click.kind == MenuClick::Kind::None) click = {kind, index};
    };
    // Every shown button is read each tick (a click is a press and a release over it); the first click wins.
    for (int t = 0; t < clone::kMenuTabs; ++t) {
        Card& c = w.tabs[size_t(t)];
        const bool tabShown = t != int(clone::MenuTab::Online) || p.onlineTab;
        c.button.Show(tabShown);
        if (!tabShown) continue;
        if (c.button.Clicked()) take(MenuClick::Kind::Tab, t);
        const bool on = !p.merge && int(p.tab) == t;
        Paint(c, on, c.button.Hovered());
        w.tabText[size_t(t)].Color(on ? kMenuAccentInk : c.button.Hovered() ? kMenuText : kMenuDim);
    }
    // ONLINE: its title, toolbar and tiles (Browse) or the open card's head; its lines go in the menu's lines below.
    const online::OnlinePage& o = view.online;
    w.web.Show(view.web);
    if (view.web) {
        int budget = 1;
        const bool browse = o.view == online::OnlineView::Browse, card = o.view == online::OnlineView::Card;
        w.webTitle.Show(!card && !o.title.empty());
        w.webTitle.Set(o.title);
        w.tools.Show(browse);
        w.grid.Show(browse && !o.empty);
        for (size_t i = 0; i < w.tool.size(); ++i) {
            Tool& t = w.tool[i];
            const bool has = browse && i < o.tools.size();
            t.card.button.Show(has);
            if (!has) continue;
            if (t.card.button.Clicked()) take(MenuClick::Kind::Tool, int(i));
            t.label.Set(o.tools[i]);
            t.label.Color(int(i) == o.toolChosen ? kMenuAccentInk : kMenuText);
            Paint(t.card, int(i) == o.toolChosen, t.card.button.Hovered());
        }
        for (size_t i = 0; i < w.tiles.size(); ++i) {
            TileW& t = w.tiles[i];
            const bool has = browse && i < o.tiles.size();
            t.card.button.Show(has);
            if (!has) continue;
            const online::Tile& m = o.tiles[i];
            if (t.card.button.Clicked()) take(MenuClick::Kind::Tile, int(i));
            ShowPhoto(t.photo, m.photo ? PhotoTexture(m.id, view, budget) : nullptr);
            t.band.Set(m.band);
            t.name.Set(m.name);
            t.name.Color(m.chosen ? kBone : kMenuText);
            std::string sub = m.uploader + "   " + m.likes + (m.liked ? " (you)" : "");
            if (m.mine) sub += "   yours";
            if (m.modded) sub += "   modded";
            t.sub.Set(sub);
            Paint(t.card, m.chosen, t.card.button.Hovered());
        }
        w.webMore.Show(browse && (o.empty || o.more));
        w.webMore.Set(o.empty ? std::string("Nothing shared yet") : std::string("More below: go down past the last row"));
        w.cardHead.Show(card);
        if (card) {
            w.cardTitle.Set(o.title);
            w.cardInfo.Set(o.info);
            w.cardText.Set(o.description);
            ShowPhoto(w.cardPhoto, o.photoId.empty() ? nullptr : PhotoTexture(o.photoId, view, budget));
        }
    }
    const std::vector<clone::MenuLine>& lineSrc = view.web ? o.lines : p.lines;
    for (size_t i = 0; i < w.lines.size(); ++i) {
        Line& l = w.lines[i];
        const bool shown = i < lineSrc.size();
        l.card.button.Show(shown);
        if (!shown) continue;
        const clone::MenuLine& m = lineSrc[i];
        if (l.card.button.Clicked()) {
            if (p.merge && !view.web) take(MenuClick::Kind::MergeItem, m.item);
            else take(MenuClick::Kind::Row, int(i));
        }
        Draw(l, m, l.card.button.Hovered());
    }
    for (size_t r = 0; r < w.drops.size(); ++r) {
        Drop& d = w.drops[r];
        const bool shown = p.drop.open && !p.merge && !view.web && int(r) == p.drop.rowIndex;
        d.box.Show(shown);
        if (!shown) continue;
        for (size_t i = 0; i < d.items.size(); ++i) {
            DropRow& it = d.items[i];
            const bool has = i < p.drop.items.size();
            it.card.button.Show(has);
            if (!has) continue;
            const int item = p.drop.first + int(i);
            if (it.card.button.Clicked()) take(MenuClick::Kind::Item, item);
            it.label.Set(p.drop.items[i].label);
            it.label.Color(item == p.drop.current ? kMenuAccentInk : kMenuText);
            it.hint.Set(p.drop.items[i].hint);
            Paint(it.card, item == p.drop.cursor, it.card.button.Hovered());
        }
        const bool more = p.drop.count > int(p.drop.items.size());
        d.more.Show(more);
        if (more) d.more.Set(std::to_string(p.drop.first + 1) + "-" + std::to_string(p.drop.first + int(p.drop.items.size())) + " of " +
                             std::to_string(p.drop.count) + "   Up/Down for more");
    }
    if (w.close.Clicked()) take(MenuClick::Kind::Close, -1);
    if (w.backdrop.Clicked()) take(MenuClick::Kind::Away, -1);
    w.note.Set(p.note);
    for (int i = 0; i < kStatusParts; ++i) w.status[size_t(i)].Set(view.status[size_t(i)]);
    w.statusParts.Show(!view.web);
    w.webStatus.Show(view.web);
    if (view.web) w.webStatus.Set(o.status);
    if (view.web)
        w.hint.Set(view.typing ? std::string("Type   Backspace: erase   Enter: keep it   Esc: leave it")
                   : o.view == online::OnlineView::Browse
                       ? "Arrows: choose   Enter or a click: open   Tab: next tab   " + view.key + " or Esc: close"
                       : "Up/Down: choose   Enter or a click: do it   Esc: back   " + view.key + ": close");
    else w.hint.Set(view.typing ? std::string("Type a name   Backspace: erase   Enter: keep it   Esc: leave it")
               : p.merge   ? "Up/Down: choose   Enter or a click: pick   Esc: back   Tab: next tab   " + view.key + ": close"
                           : "Tab: next tab   Up/Down: choose a row   Left/Right or Enter: change it   " + view.key +
                                 " or Esc: close   Or click anything");
    if (click.kind != MenuClick::Kind::None && !w.clickLogged) {
        w.clickLogged = true;
        HSM_LOG("fetch: menu: first click (kind %d, %d): the mouse reaches the menu", int(click.kind), click.index);
    }
    return click;
}

}  // namespace fetch::ui
