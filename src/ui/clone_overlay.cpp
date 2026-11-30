#include "ui/clone_overlay.h"
#include "match/hsm_hud_style.h"
#include "ui/fetch_menu.h"
#include "ui/umg.h"
#include "log.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace fetch::ui {
using namespace hsm;
using namespace hsm::ui;
using namespace hsm::style;
namespace clone = hsm::clone;

namespace {
constexpr int kZOrder = 69;            // over the HUD's own widgets, under the menu
}  // namespace

namespace old_panel {   // mind_style=old: 0.5.x's panel
constexpr float kWidth = 320, kMapW = 284, kMapH = 112, kDot = 8, kRing = 14, kFoe = 10;
constexpr float kLabelW = 150, kBarW = 80;

// The colours a merged clone's players are told apart by (SourceColour).
constexpr std::array<Rgba, clone::kSourceColours> kSources = {{
    {0.95f, 0.32f, 0.26f, 1}, {0.40f, 0.55f, 1.0f, 1}, {0.30f, 0.80f, 0.30f, 1},
    {0.85f, 0.62f, 0.05f, 1}, {0.72f, 0.45f, 0.95f, 1}, {0.30f, 0.80f, 0.85f, 1}}};
Rgba SourceRgba(int c) { return c >= 0 && c < clone::kSourceColours ? kSources[size_t(c)] : kMenuAccentInk; }

struct BarRow { Box row; Text label, value; Bar bar; };
struct Dot { Icon icon; Slot slot{nullptr}; };
struct Widgets {
    uint32_t hud = 0;
    bool built = false, ok = false;
    Fixed box;
    Text playing, detail, mapTitle, barsTitle;
    Box legend;
    std::array<Text, clone::kSourceColours> legendNames;
    Fixed map;
    Dot foe, ring;
    std::array<Dot, clone::kTraceTop> dots;
    std::array<BarRow, kMindBars> bars;
    uint32_t seq = 0;
    bool seqKnown = false, shown = false;
} w;

Text MakeText(Kit& kit, Box& column, float size, Rgba color, Margin pad) {
    Text t = kit.MakeText();
    if (!t) return t;
    t.Font(size, 1, {0, 0, 0, 0.9f});
    t.Color(color);
    t.Align(Justify::Left);
    column.Add(t).Align(HAlign::Fill, VAlign::Top).Padding(pad);
    return t;
}

Dot MakeDot(Kit& kit, Box& stack, float size, Rgba color) {
    Dot d;
    d.icon = kit.MakeIcon();
    if (!d.icon) return d;
    d.icon.Color(color);
    d.icon.Size({size, size});
    d.slot = stack.Add(d.icon);
    d.slot.Align(HAlign::Left, VAlign::Top);
    d.icon.Show(false);
    return d;
}

// Where a spot on the map is drawn: which way across (left to right), how far up (the clone at the bottom, kMapMetres at the top).
void Place(Dot& d, clone::MapPoint p, float size) {
    if (!d.icon) return;
    const float x = std::clamp(p.y * kMapW - size / 2, 0.f, kMapW - size), y = std::clamp((1 - p.x) * kMapH - size / 2, 0.f, kMapH - size);
    d.slot.Padding({x, y, 0, 0});
    d.icon.Show(true);
}

bool Build(Kit& kit) {
    w.built = true;
    Canvas root = kit.Root();
    if (!root) return false;
    w.box = kit.MakeFixed();
    if (!w.box) return false;
    w.box.Width(kWidth);
    root.Add(w.box).Anchor({{0, 0.5}, {0, 0.5}}, {0, 0.5}).Position({16, 0}).AutoSize().Z(kZOrder);
    Panel back = kit.MakePanel();
    if (!back) return false;
    back.Color({kMenuBg.r, kMenuBg.g, kMenuBg.b, 0.82f});
    back.Padding({14, 10, 14, 12});
    w.box.Content(back).Align(HAlign::Fill, VAlign::Top);
    Box column = kit.MakeColumn();
    if (!column) return false;
    back.Content(column).Align(HAlign::Fill, VAlign::Top);
    MakeText(kit, column, 14, kMenuAccentInk, {0, 0, 0, 4}).Set("THE CLONE THINKING");
    w.playing = MakeText(kit, column, 17, kBone, {0, 0, 0, 0});
    w.detail = MakeText(kit, column, 13, kMenuText, {0, 0, 0, 6});
    w.legend = kit.MakeRow();
    if (!w.playing || !w.detail || !w.legend) return false;
    column.Add(w.legend).Align(HAlign::Left, VAlign::Top).Padding({0, 0, 0, 4});
    for (int i = 0; i < clone::kSourceColours; ++i) {
        Text& t = w.legendNames[size_t(i)];
        t = kit.MakeText();
        if (!t) return false;
        t.Font(13, 1, {0, 0, 0, 0.9f});
        t.Color(SourceRgba(i));
        w.legend.Add(t).Auto().Padding({0, 0, 10, 0});
    }
    w.legend.Show(false);
    w.mapTitle = MakeText(kit, column, 12, kMenuDim, {0, 2, 0, 2});
    w.mapTitle.Set("Match map: left to right which way the foe is, up how far (6 m). White: now");
    w.mapTitle.Wrap(true);
    w.map = kit.MakeFixed();
    if (!w.map) return false;
    w.map.Width(kMapW);
    w.map.Height(kMapH);
    column.Add(w.map).Align(HAlign::Left, VAlign::Top).Padding({0, 0, 0, 6});
    Box stack = kit.MakeStack();
    if (!stack) return false;
    w.map.Content(stack).Align(HAlign::Fill, VAlign::Fill);
    Icon field = kit.MakeIcon();
    if (!field) return false;
    field.Color(kMenuCard);
    stack.Add(field).Align(HAlign::Fill, VAlign::Fill);
    Icon ahead = kit.MakeIcon();   // straight ahead of the clone
    if (!ahead) return false;
    ahead.Color(kMenuFrameHover);
    ahead.Size({1, kMapH});
    stack.Add(ahead).Align(HAlign::Center, VAlign::Fill);
    w.ring = MakeDot(kit, stack, kRing, kBone);   // under the dot picked
    for (Dot& d : w.dots) d = MakeDot(kit, stack, kDot, kMenuText);
    w.foe = MakeDot(kit, stack, kFoe, {1, 1, 1, 1});
    if (!w.ring.icon || !w.foe.icon || std::any_of(w.dots.begin(), w.dots.end(), [](const Dot& d) { return !d.icon; })) return false;
    w.barsTitle = MakeText(kit, column, 12, kMenuDim, {0, 2, 0, 2});
    if (!w.barsTitle) return false;
    for (BarRow& b : w.bars) {
        b.row = kit.MakeRow();
        b.label = kit.MakeText();
        b.value = kit.MakeText();
        b.bar = kit.MakeBar();
        Fixed labelBox = kit.MakeFixed(), barBox = kit.MakeFixed();
        if (!b.row || !b.label || !b.value || !b.bar || !labelBox || !barBox) return false;
        column.Add(b.row).Align(HAlign::Fill, VAlign::Top).Padding({0, 1, 0, 1});
        for (Text* t : {&b.label, &b.value}) t->Font(12, 1, {0, 0, 0, 0.9f});
        labelBox.Width(kLabelW);
        labelBox.Content(b.label).Align(HAlign::Left, VAlign::Center);
        barBox.Width(kBarW);
        barBox.Height(10);
        barBox.Content(b.bar).Align(HAlign::Fill, VAlign::Fill);
        b.row.Add(labelBox).Auto().Align(HAlign::Left, VAlign::Center);
        b.row.Add(barBox).Auto().Align(HAlign::Left, VAlign::Center).Padding({4, 0, 6, 0});
        b.row.Add(b.value).Fill(1).Align(HAlign::Fill, VAlign::Center);
        b.row.Show(false);
    }
    w.box.Show(false);
    HSM_LOG("fetch: mind: the overlay is on UI_HUD");
    return true;
}

void Draw(const MindView& v) {
    w.playing.Set(v.playing.empty() ? std::string("waiting for its first look") : v.playing);
    w.detail.Set(v.detail);
    w.legend.Show(v.sources.size() > 1 && !v.model);
    for (size_t i = 0; i < w.legendNames.size(); ++i) {
        w.legendNames[i].Show(i < v.sources.size());
        if (i < v.sources.size()) w.legendNames[i].Set(v.sources[i]);
    }
    w.mapTitle.Show(!v.model);
    w.map.Show(!v.model);
    w.barsTitle.Set(v.model ? "What it may do next, and how likely (the one played marked >)"
                            : "What each moment cost: shorter fits better (the one played marked >)");
    if (w.seqKnown && v.seq == w.seq) return;   // the map and bars change only with a look
    w.seq = v.seq; w.seqKnown = true;
    if (!v.model) {
        if (v.foeKnown) Place(w.foe, v.foe, kFoe); else w.foe.icon.Show(false);
        bool ringed = false;
        for (size_t i = 0; i < w.dots.size(); ++i) {
            Dot& d = w.dots[i];
            if (i >= v.dots.size()) { d.icon.Show(false); continue; }
            d.icon.Color(SourceRgba(v.dots[i].colour));
            Place(d, v.dots[i].at, kDot);
            if (v.dots[i].picked && !ringed) { Place(w.ring, v.dots[i].at, kRing); ringed = true; }
        }
        if (!ringed) w.ring.icon.Show(false);
    }
    for (size_t i = 0; i < w.bars.size(); ++i) {
        BarRow& b = w.bars[i];
        b.row.Show(i < v.bars.size());
        if (i >= v.bars.size()) continue;
        const MindBar& m = v.bars[i];
        b.label.Set((m.picked ? "> " : "  ") + m.label);
        b.label.Color(m.picked ? kBone : kMenuText);
        b.value.Set(m.value);
        b.value.Color(m.picked ? kBone : kMenuDim);
        b.bar.Percent(std::clamp(m.share, 0.f, 1.f));
        b.bar.FillColor(m.colour < 0 ? (m.picked ? kMenuAccentInk : kMenuAccent) : SourceRgba(m.colour));
    }
}
void Tick(bool show, const MindView& view) {
    if (!show) {
        if (w.shown && HudStill(w.hud)) w.box.Show(false);   // a HUD that went took the widgets with it
        w.shown = false;
        return;
    }
    Kit* kit = nullptr;
    uint32_t hud = 0;
    if (!HudKit(kit, hud)) return;
    if (!w.built || hud != w.hud) { w = Widgets{}; w.hud = hud; w.ok = Build(*kit); if (!w.ok) HSM_LOG("fetch: mind: could not make the overlay's widgets"); }
    if (!w.ok) return;
    w.box.Show(true);
    w.shown = true;
    Draw(view);
}
}  // namespace old_panel

// mind_style=new (0.6.1): the approved mock's panel (Thinking, the 0.6.0 UI mock). Top right, a 2 px frame round a dark face;
// the foe on a half disc in front of the clone, drawn from strips and dots (the kit draws no arcs); the cheapest moments it
// weighed, with a fit bar each. Made once on each HUD; a tick only sets text, sizes and places.
namespace panel {
constexpr float kWidth = 400, kInner = kWidth - 4 - 32;            // the frame's 2 px each side, the face's 16 px padding
constexpr float kRadarW = 330, kRadius = 150, kBase = 156, kRadarH = 162, kCx = kRadarW / 2;
constexpr float kStrip = 3;                                        // the half disc's fill, in strips this tall
constexpr int kStrips = int(kRadius / kStrip);
constexpr float kTimeW = 64, kModelLabelW = 150, kCostW = 40, kGap = 8, kBarH = 10;
constexpr Rgba kFill{0.0080f, 0.0070f, 0.0063f, 1};               // #171513: the disc, a bar's empty part
constexpr Rgba kRed{0.701f, 0.0497f, 0.0395f, 1};                  // #DA3F38: the foe, the moment playing
constexpr int kOuterStep = 2, kFourStep = 3, kTwoStep = 6;         // degrees between an arc's dots

struct Row { Box row; Fixed labelBox, barBox; Text label, value; Icon fill; };
struct Widgets {
    uint32_t hud = 0;
    bool built = false, ok = false, shown = false, seqKnown = false, model = false, modelKnown = false;
    uint32_t seq = 0;
    Fixed box;
    Text hide, plays, move, why, caption, rowsTitle, rowsUnit, footer, foeLabel;
    Fixed radar, foe;
    Slot foeSlot{nullptr}, foeLabelSlot{nullptr};
    std::array<Row, kMindBars> rows;
} w;

Text MakeText(Kit& kit, float size, Rgba color) {
    Text t = kit.MakeText();
    if (!t) return t;
    t.Font(size, 0);
    t.Color(color);
    t.Align(Justify::Left);
    return t;
}

// A block of colour at (x, y) in a stack, wide by high.
bool Block(Kit& kit, Box& stack, float x, float y, float wide, float high, Rgba color) {
    Icon i = kit.MakeIcon();
    if (!i) return false;
    i.Color(color);
    i.Size({wide, high});
    stack.Add(i).Align(HAlign::Left, VAlign::Top).Padding({x, y, 0, 0});
    return true;
}

// The dots of an arc of radius r about the clone, every `step` degrees from its left to its right.
bool Arc(Kit& kit, Box& stack, float r, int step, float dot, Rgba color) {
    for (int deg = 0; deg <= 180; deg += step) {
        const float a = float(deg) * 3.14159265f / 180.f;
        const float x = kCx - r * std::cos(a) - dot / 2, y = kBase - r * std::sin(a) - dot / 2;
        if (!Block(kit, stack, std::max(0.f, x), std::max(0.f, y), dot, dot, color)) return false;
    }
    return true;
}

bool BuildRadar(Kit& kit, Box& column) {
    w.radar = kit.MakeFixed();
    Box stack = kit.MakeStack();
    if (!w.radar || !stack) return false;
    w.radar.Width(kRadarW);
    w.radar.Height(kRadarH);
    w.radar.Content(stack).Align(HAlign::Fill, VAlign::Fill);
    column.Add(w.radar).Align(HAlign::Center, VAlign::Top).Padding({0, 0, 0, 4});
    // The half disc, strip by strip from its base up.
    for (int i = 0; i < kStrips; ++i) {
        const float mid = (float(i) + .5f) * kStrip, half = std::sqrt(std::max(0.f, kRadius * kRadius - mid * mid));
        if (!Block(kit, stack, kCx - half, kBase - float(i + 1) * kStrip, 2 * half, kStrip, kFill)) return false;
    }
    if (!Block(kit, stack, kCx - kRadius, kBase, 2 * kRadius, 2, kMenuFrame)) return false;          // its base line
    if (!Block(kit, stack, kCx, kBase - kRadius, 1, kRadius, kMenuFrame)) return false;              // straight ahead
    if (!Arc(kit, stack, kRadius, kOuterStep, 2, kMenuFrame) || !Arc(kit, stack, kRadius * 2 / 3, kFourStep, 2, kMenuFrame) ||
        !Arc(kit, stack, kRadius / 3, kTwoStep, 2, kMenuFrame))
        return false;
    const std::pair<const char*, float> bands[] = {{"2 m", kCx + kRadius / 3 + 3}, {"4 m", kCx + kRadius * 2 / 3 + 3}};
    for (const auto& [metres, x] : bands) {
        Text t = MakeText(kit, 10, kMenuDim);
        if (!t) return false;
        t.Set(metres);
        stack.Add(t).Align(HAlign::Left, VAlign::Top).Padding({x, kBase - 15, 0, 0});
    }
    if (!Block(kit, stack, kCx - 5, kBase - 5, 10, 10, kMenuText)) return false;                     // the clone
    // The foe: a round dot, of three blocks.
    w.foe = kit.MakeFixed();
    Box dot = kit.MakeStack();
    if (!w.foe || !dot) return false;
    w.foe.Width(14);
    w.foe.Height(14);
    w.foe.Content(dot).Align(HAlign::Fill, VAlign::Fill);
    for (Vec2 s : {Vec2{14, 6}, Vec2{10, 10}, Vec2{6, 14}}) {
        Icon i = kit.MakeIcon();
        if (!i) return false;
        i.Color(kRed);
        i.Size(s);
        dot.Add(i).Align(HAlign::Center, VAlign::Center);
    }
    w.foeSlot = stack.Add(w.foe);
    w.foeSlot.Align(HAlign::Left, VAlign::Top);
    w.foeLabel = MakeText(kit, 11, kMenuText);
    if (!w.foeLabel) return false;
    w.foeLabel.Set("foe");
    w.foeLabelSlot = stack.Add(w.foeLabel);
    w.foeLabelSlot.Align(HAlign::Left, VAlign::Top);
    w.foe.Show(false);
    w.foeLabel.Show(false);
    return true;
}

bool Build(Kit& kit) {
    w.built = true;
    Canvas root = kit.Root();
    if (!root) return false;
    w.box = kit.MakeFixed();
    Panel frame = kit.MakePanel(), face = kit.MakePanel();
    Box column = kit.MakeColumn(), header = kit.MakeRow();
    if (!w.box || !frame || !face || !column || !header) return false;
    w.box.Width(kWidth);
    root.Add(w.box).Anchor({{1, 0}, {1, 0}}, {1, 0}).Position({-24, 24}).AutoSize().Z(kZOrder);
    frame.Color(kMenuFrame);
    frame.Padding({2, 2, 2, 2});
    w.box.Content(frame).Align(HAlign::Fill, VAlign::Top);
    face.Color({kMenuBg.r, kMenuBg.g, kMenuBg.b, 0.88f});
    face.Padding({16, 14, 16, 16});
    frame.Content(face).Align(HAlign::Fill, VAlign::Top);
    face.Content(column).Align(HAlign::Fill, VAlign::Top);

    Text title = MakeText(kit, 12, kMenuAccentInk);
    w.hide = MakeText(kit, 11, kMenuDim);
    if (!title || !w.hide) return false;
    title.Set("THE CLONE THINKING");
    column.Add(header).Align(HAlign::Fill, VAlign::Top).Padding({0, 0, 0, 12});
    header.Add(title).Fill(1).Align(HAlign::Left, VAlign::Bottom);
    header.Add(w.hide).Auto().Align(HAlign::Right, VAlign::Bottom);

    w.plays = MakeText(kit, 15, kMenuText);
    w.move = MakeText(kit, 12, kMenuDim);
    w.why = MakeText(kit, 12, kMenuDim);
    if (!w.plays || !w.move || !w.why) return false;
    for (Text* t : {&w.plays, &w.move, &w.why}) t->Wrap(true);
    column.Add(w.plays).Align(HAlign::Fill, VAlign::Top).Padding({0, 0, 0, 4});
    column.Add(w.move).Align(HAlign::Fill, VAlign::Top).Padding({0, 0, 0, 2});
    column.Add(w.why).Align(HAlign::Fill, VAlign::Top).Padding({0, 0, 0, 12});

    if (!BuildRadar(kit, column)) return false;
    w.caption = MakeText(kit, 11, kMenuDim);
    if (!w.caption) return false;
    w.caption.Set("In front of it, out to 6 m");
    column.Add(w.caption).Align(HAlign::Center, VAlign::Top).Padding({0, 0, 0, 12});

    Box rowsHead = kit.MakeRow();
    w.rowsTitle = MakeText(kit, 11, kMenuDim);
    w.rowsUnit = MakeText(kit, 11, kMenuDim);
    if (!rowsHead || !w.rowsTitle || !w.rowsUnit) return false;
    column.Add(rowsHead).Align(HAlign::Fill, VAlign::Top).Padding({0, 0, 0, 6});
    rowsHead.Add(w.rowsTitle).Fill(1).Align(HAlign::Left, VAlign::Center);
    rowsHead.Add(w.rowsUnit).Auto().Align(HAlign::Right, VAlign::Center);
    for (Row& r : w.rows) {
        r.row = kit.MakeRow();
        r.labelBox = kit.MakeFixed();
        r.barBox = kit.MakeFixed();
        Fixed costBox = kit.MakeFixed();
        Box bar = kit.MakeStack();
        Icon back = kit.MakeIcon();
        r.fill = kit.MakeIcon();
        r.label = MakeText(kit, 12, kMenuText);
        r.value = MakeText(kit, 12, kMenuText);
        if (!r.row || !r.labelBox || !r.barBox || !costBox || !bar || !back || !r.fill || !r.label || !r.value) return false;
        column.Add(r.row).Align(HAlign::Fill, VAlign::Top).Padding({0, 0, 0, 6});
        r.labelBox.Width(kTimeW);
        r.labelBox.Content(r.label).Align(HAlign::Left, VAlign::Center);
        r.barBox.Width(kInner - kTimeW - kCostW - 2 * kGap);
        r.barBox.Height(kBarH);
        r.barBox.Content(bar).Align(HAlign::Fill, VAlign::Fill);
        back.Color(kFill);
        bar.Add(back).Align(HAlign::Fill, VAlign::Fill);
        r.fill.Size({0, kBarH});
        bar.Add(r.fill).Align(HAlign::Left, VAlign::Fill);
        costBox.Width(kCostW);
        r.value.Align(Justify::Right);
        costBox.Content(r.value).Align(HAlign::Right, VAlign::Center);
        r.row.Add(r.labelBox).Auto().Align(HAlign::Left, VAlign::Center);
        r.row.Add(r.barBox).Auto().Align(HAlign::Left, VAlign::Center).Padding({kGap, 0, kGap, 0});
        r.row.Add(costBox).Auto().Align(HAlign::Right, VAlign::Center);
        r.row.Show(false);
    }
    w.footer = MakeText(kit, 11, kMenuDim);
    if (!w.footer) return false;
    w.footer.Wrap(true);
    column.Add(w.footer).Align(HAlign::Fill, VAlign::Top);
    w.box.Show(false);
    HSM_LOG("fetch: mind: the overlay is on UI_HUD (top right, mind_style=new)");
    return true;
}

void Draw(const MindView& v) {
    w.hide.Set(v.hideKey.empty() ? std::string() : v.hideKey + " hides");
    w.plays.Set(v.plays.empty() ? std::string("Waiting for its first look") : v.plays);
    w.move.Set(v.move);
    w.move.Show(!v.move.empty());
    w.why.Set(v.why);
    w.why.Show(!v.why.empty());
    if (!w.modelKnown || v.model != w.model) {
        w.modelKnown = true; w.model = v.model;
        w.radar.Show(!v.model);
        w.caption.Show(!v.model);
        w.rowsTitle.Set(v.model ? "What it may do next" : "The cheapest moments to play next");
        w.rowsUnit.Set(v.model ? "odds" : "cost");
        w.footer.Set(v.model ? "The red one is playing. A longer bar is likelier." : "The red one is playing. A longer bar fits better.");
        const float label = v.model ? kModelLabelW : kTimeW;
        for (Row& r : w.rows) { r.labelBox.Width(label); r.barBox.Width(kInner - label - kCostW - 2 * kGap); }
    }
    if (w.seqKnown && v.seq == w.seq) return;   // the disc and the rows change only with a look
    w.seq = v.seq; w.seqKnown = true;
    if (!v.model && v.foeKnown) {
        const float x = kCx + v.radar.across * kRadius, y = kBase - v.radar.ahead * kRadius;
        w.foeSlot.Padding({std::clamp(x - 7, 0.f, kRadarW - 14), std::clamp(y - 7, 0.f, kRadarH - 14), 0, 0});
        w.foeLabel.Set(v.radar.behind ? "foe, behind" : v.radar.beyond ? "foe, further" : "foe");
        w.foeLabelSlot.Padding({std::clamp(x + 10, 0.f, kRadarW - 70), std::clamp(y - 16, 0.f, kRadarH - 14), 0, 0});
        w.foe.Show(true);
        w.foeLabel.Show(true);
    } else { w.foe.Show(false); w.foeLabel.Show(false); }
    const float barW = kInner - (v.model ? kModelLabelW : kTimeW) - kCostW - 2 * kGap;
    for (size_t i = 0; i < w.rows.size(); ++i) {
        Row& r = w.rows[i];
        r.row.Show(i < v.bars.size());
        if (i >= v.bars.size()) continue;
        const MindBar& m = v.bars[i];
        r.label.Set(m.at.empty() ? m.label : m.at);
        r.label.Color(m.picked ? kMenuText : kMenuDim);
        r.value.Set(m.value);
        r.value.Color(m.picked ? kMenuText : kMenuDim);
        r.fill.Size({std::round(std::clamp(m.fit, 0.f, 1.f) * barW), kBarH});
        r.fill.Color(m.picked ? kRed : kMenuAccent);
    }
}

void Tick(bool show, const MindView& view) {
    if (!show) {
        if (w.shown && HudStill(w.hud)) w.box.Show(false);
        w.shown = false;
        return;
    }
    Kit* kit = nullptr;
    uint32_t hud = 0;
    if (!HudKit(kit, hud)) return;
    if (!w.built || hud != w.hud) { w = Widgets{}; w.hud = hud; w.ok = Build(*kit); if (!w.ok) HSM_LOG("fetch: mind: could not make the overlay's widgets"); }
    if (!w.ok) return;
    w.box.Show(true);
    w.shown = true;
    Draw(view);
}
}  // namespace panel

void MindTick(bool show, const MindView& view) {
    old_panel::Tick(show && view.oldStyle, view);
    panel::Tick(show && !view.oldStyle, view);
}

}  // namespace fetch::ui
