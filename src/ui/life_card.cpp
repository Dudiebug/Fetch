#include "ui/life_card.h"
#include "match/hsm_hud_style.h"
#include "ui/fetch_menu.h"
#include "ui/umg.h"
#include "log.h"

namespace fetch::ui {
using namespace hsm::ui;
using namespace hsm::style;

namespace {
constexpr int kZOrder = 68;   // under the overlay and the menu
constexpr float kWidth = 300;

struct Widgets {
    uint32_t hud = 0;
    bool built = false, ok = false, shown = false;
    Fixed box;
    Text title, who, figures, shares, how;
} w;

Text Line(Kit& kit, Box& column, float size, hsm::Rgba color, Margin pad) {
    Text t = kit.MakeText();
    if (!t) return t;
    t.Font(size, 1, {0, 0, 0, 0.9f});
    t.Color(color);
    t.Align(Justify::Left);
    t.Wrap(true);
    column.Add(t).Align(HAlign::Fill, VAlign::Top).Padding(pad);
    return t;
}

bool Build(Kit& kit) {
    w.built = true;
    Canvas root = kit.Root();
    if (!root) return false;
    w.box = kit.MakeFixed();
    if (!w.box) return false;
    w.box.Width(kWidth);
    root.Add(w.box).Anchor({{0, 1}, {0, 1}}, {0, 1}).Position({16, -96}).AutoSize().Z(kZOrder);
    Panel back = kit.MakePanel();
    if (!back) return false;
    back.Color({kMenuBg.r, kMenuBg.g, kMenuBg.b, 0.86f});
    back.Padding({14, 10, 14, 12});
    w.box.Content(back).Align(HAlign::Fill, VAlign::Top);
    Box column = kit.MakeColumn();
    if (!column) return false;
    back.Content(column).Align(HAlign::Fill, VAlign::Top);
    w.title = Line(kit, column, 13, kMenuAccentInk, {0, 0, 0, 2});
    w.who = Line(kit, column, 17, kBone, {0, 0, 0, 4});
    w.figures = Line(kit, column, 14, kMenuText, {0, 0, 0, 2});
    w.shares = Line(kit, column, 14, kMenuText, {0, 0, 0, 4});
    w.how = Line(kit, column, 12, kMenuDim, {0, 0, 0, 0});
    if (!w.title || !w.who || !w.figures || !w.shares || !w.how) return false;
    w.box.Show(false);
    return true;
}
}  // namespace

void LifeCardTick(bool show, const LifeCardView& v) {
    if (!show) {
        if (w.shown && HudStill(w.hud)) w.box.Show(false);
        w.shown = false;
        return;
    }
    Kit* kit = nullptr;
    uint32_t hud = 0;
    if (!HudKit(kit, hud)) return;
    if (!w.built || hud != w.hud) { w = Widgets{}; w.hud = hud; w.ok = Build(*kit); if (!w.ok) HSM_LOG("fetch: life card: could not make its widgets"); }
    if (!w.ok) return;
    w.title.Set(v.title);
    w.who.Set(v.who);
    w.figures.Set(v.figures);
    w.shares.Set(v.shares);
    w.how.Set(v.how);
    w.box.Show(true);
    w.shown = true;
}

}  // namespace fetch::ui
