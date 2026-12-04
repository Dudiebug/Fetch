#include "ui/gauntlet_hud.h"
#include "match/hsm_hud_style.h"
#include "ui/fetch_menu.h"
#include "ui/umg.h"
#include "log.h"

namespace fetch::ui {
using namespace hsm::ui;
using namespace hsm::style;

namespace {
constexpr int kZOrder = 67;   // under the life card, the overlay and the menu

struct Widgets {
    uint32_t hud = 0;
    bool built = false, ok = false, shown = false;
    Fixed box;
    Text line;
    std::string said;
} w;

bool Build(Kit& kit) {
    w.built = true;
    Canvas root = kit.Root();
    if (!root) return false;
    w.box = kit.MakeFixed();
    if (!w.box) return false;
    root.Add(w.box).Anchor({{.5f, 0}, {.5f, 0}}, {.5f, 0}).Position({0, 12}).AutoSize().Z(kZOrder);
    Panel back = kit.MakePanel();
    if (!back) return false;
    back.Color({kMenuBg.r, kMenuBg.g, kMenuBg.b, 0.8f});
    back.Padding({12, 5, 12, 6});
    w.box.Content(back).Align(HAlign::Fill, VAlign::Top);
    w.line = kit.MakeText();
    if (!w.line) return false;
    w.line.Font(14, 1, {0, 0, 0, 0.9f});
    w.line.Color(kMenuAccentInk);
    w.line.Align(Justify::Center);
    back.Content(w.line).Align(HAlign::Fill, VAlign::Top);
    w.box.Show(false);
    return true;
}
}  // namespace

void GauntletHudTick(bool show, const std::string& text) {
    if (!show) {
        if (w.shown && HudStill(w.hud)) w.box.Show(false);
        w.shown = false;
        return;
    }
    Kit* kit = nullptr;
    uint32_t hud = 0;
    if (!HudKit(kit, hud)) return;
    if (!w.built || hud != w.hud) { w = Widgets{}; w.hud = hud; w.ok = Build(*kit); if (!w.ok) HSM_LOG("fetch: lab gauntlet: could not make its line"); }
    if (!w.ok) return;
    if (text != w.said) { w.line.Set(text); w.said = text; }
    if (!w.shown) w.box.Show(true);
    w.shown = true;
}

}  // namespace fetch::ui
