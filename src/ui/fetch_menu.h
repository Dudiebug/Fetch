// The Fetch menu on screen (; in game, 0.6.0): a window over the HUD with six tabs, a line for each setting (a toggle, a choice
// with its dropdown, or a button), a status strip, and the mouse. What a key or a click does is shared/clone/hsm_fetch_menu.h;
// this draws the page it gives and says what was clicked. Built once on each HUD and shown or hidden. Game thread.
#pragma once
#include "clone/hsm_fetch_menu.h"
#include "clone/hsm_online_menu.h"
#include "ui/umg.h"
#include <array>
#include <cstdint>
#include <map>
#include <string>

namespace fetch::ui {

constexpr int kStatusParts = 3;   // recording, clone, last life

struct MenuView {
    hsm::clone::MenuPage page;
    std::array<std::string, kStatusParts> status;
    std::string key;       // the key that opens and closes it, MenuKeyName
    bool typing = false;   // a name is being typed on the chosen line
    bool paused = false;   // Fetch paused the game while the menu is open
    // The ONLINE tab (page.tab == Online): its page, and the photos (id -> (updated, PNG)) the tiles show.
    bool web = false;
    hsm::clone::online::OnlinePage online;
    const std::map<std::string, std::pair<int64_t, std::string>>* photos = nullptr;
};

// What the mouse did this tick (one thing at most).
struct MenuClick {
    enum class Kind : uint8_t { None, Tab, Row, Item, MergeItem, Close, Away, Tool, Tile };
    Kind kind = Kind::None;
    int index = -1;   // Tab: the tab; Row: the row in the tab; Item: of all the dropdown's items; MergeItem: MenuLine::item; Tool: the ONLINE toolbar card; Tile: the shown tile
};

// Whether the HUD the menu sits on is on screen now (the game swaps it on a respawn). Looks at most once a second.
bool MenuCanShow();
// Draws the menu (open) or hides it, and reads its buttons while it is open. The HUD and its root canvas are made to pass clicks
// on while it is open (put back on close).
MenuClick MenuTick(bool open, const MenuView& view);
// The HUD the menu is on, for Fetch's other widgets (the clone overlay, the life card): its kit (which takes no clicks), whose
// root canvas they go on, and a number that changes with each HUD the widgets are made on (those on an old one went with it).
// False while there is none on screen.
bool HudKit(hsm::ui::Kit*& kit, uint32_t& hud);
// Whether widgets made on HudKit's `hud` are still on screen (else they went with their HUD, and must not be touched).
bool HudStill(uint32_t hud);

}  // namespace fetch::ui
