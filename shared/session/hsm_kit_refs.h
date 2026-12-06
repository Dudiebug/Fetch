// What a loadout blob (hsm_gvas.h's passport save) dresses a fighter in, read from the bytes alone: each armour piece, weapon in
// hand and sheathed weapon of its "Free Mode Player Character 1", with every class or object path it names. The game loads a
// path to an asset it does not have (a mod the recording's player had installed) as nothing, so the caller checks each path
// and gives a stock stand-in for the pieces that would come up empty (clone/hsm_pilot_kit.h). Pure, no engine types.
//
// The layout (UE 5.4 tagged properties, complete type names; read from a Steam build 26820056 GameProgress.sav): the passport
// is a struct of tagged properties ending "None"; its Equipment struct holds the maps ArmorinSlots (ArmorSlots_Enum ->
// Str_Passport_Armor1), WeaponinHands and WeaponsinSlots (-> Str_Passport_Weapon1). A map value is its count of keys to
// remove, its count, then key and value pairs: an enum byte key is its "Enum::NewEnumeratorN" name, a struct value its own
// tagged properties. An object or class property is its path as a string. Every property says its size, so anything not
// read here is skipped by it, and nothing is read past it. Call CheckPassportSave first: this only reads.
//
// An enumerator's name says nothing of its value: the game's ArmorSlots_Enum has NewEnumerator14 as 0 (Head 1) and
// NewEnumerator2 as 16. So no slot or tier is read off a name here: the caller finds an entry by its place in its map (the
// engine fills a map in the order its file lists it) and reads the slot and tier off the loaded passport.
#pragma once
#include "session/hsm_gvas.h"
#include <cstdint>
#include <string>
#include <vector>

namespace hsm {

enum class KitPlace : uint8_t { Armour, Hand, Sheath };
constexpr const char* KitPlaceName(KitPlace p) { return p == KitPlace::Armour ? "armour" : p == KitPlace::Hand ? "hand" : "sheath"; }

struct KitEntry {
    KitPlace place = KitPlace::Armour;
    int index = -1;                   // its place in its map, from 0, in file order
    std::string keyName;              // the map's key as written ("ArmorSlots_Enum::NewEnumerator14"), for the log only
    std::string name;                 // a weapon's Name ("Hafted"): the game's family of it
    std::string weaponClass, head, grip;   // a weapon's WeaponClass, HeadModule and GripModule paths (empty: none)
    std::vector<std::string> paths;   // every path the entry names, in file order (its nested maps' included)
    std::vector<std::string> fields;  // the property each path is in, side by side with paths ("" inside a nested map or array)
};

// The last part of a path, after its '.', or the whole: "/Game/A/B.B_C" -> "B_C".
inline std::string KitAssetName(const std::string& path) {
    const size_t dot = path.rfind('.');
    return dot == std::string::npos ? path : path.substr(dot + 1);
}

namespace kit_detail {
constexpr size_t kMaxPath = 1024;
constexpr int kMaxDepth = 12;
constexpr int32_t kMaxElements = 256;

inline bool Prefix(const std::string& s, const char* p) { return s.rfind(p, 0) == 0; }

// A type tree's root ("MapProperty" of "MapProperty(A,B)") and its direct parameters.
inline std::string Root(const std::string& t) { return t.substr(0, t.find('(')); }
inline std::vector<std::string> Params(const std::string& t) {
    std::vector<std::string> out;
    const size_t open = t.find('(');
    if (open == std::string::npos || t.empty() || t.back() != ')') return out;
    int depth = 0;
    size_t start = open + 1;
    for (size_t i = open + 1; i + 1 < t.size(); ++i) {
        if (t[i] == '(') ++depth;
        else if (t[i] == ')') --depth;
        else if (t[i] == ',' && depth == 0) { out.push_back(t.substr(start, i - start)); start = i + 1; }
    }
    out.push_back(t.substr(start, t.size() - 1 - start));
    return out;
}
// A struct the game made in the editor (its own tagged properties) rather than an engine one written as raw bytes (Vector).
inline bool UserStruct(const std::string& structType) {
    const std::vector<std::string> p = Params(structType);
    return Root(structType) == "StructProperty" && !p.empty() && p[0].find("(/Game/") != std::string::npos;
}
inline bool PathType(const std::string& root) {
    return root == "ObjectProperty" || root == "ClassProperty" || root == "SoftObjectProperty" || root == "SoftClassProperty" ||
           root == "WeakObjectProperty" || root == "LazyObjectProperty";
}

struct Walk {
    gvas_detail::Cursor c;
    std::vector<KitEntry>* out;
    long entry = -1;          // the equipment entry being read (an index into *out), -1 outside one
    const char* why = nullptr;

    bool Fail(const char* w) { if (!why) why = w; c.ok = false; return false; }
    KitEntry* Cur() { return entry >= 0 ? &(*out)[size_t(entry)] : nullptr; }

    // The strings in [c.p, end) that are paths, until one does not read as a string.
    void Paths(size_t end, const std::string& field) {
        while (c.ok && c.p + 4 <= end) {
            gvas_detail::Cursor probe{c.d, end, c.p};
            const std::string s = probe.str(kMaxPath);
            if (!probe.ok) break;
            c.p = probe.p;
            if (s.empty() || s[0] != '/') continue;
            if (KitEntry* e = Cur()) {
                e->paths.push_back(s);
                e->fields.push_back(field);
                if (Prefix(field, "WeaponClass_")) e->weaponClass = s;
                else if (Prefix(field, "HeadModule_")) e->head = s;
                else if (Prefix(field, "GripModule_")) e->grip = s;
            }
        }
    }

    // One map key or element that is not a struct; false when this reader does not know its type (the map is then skipped).
    // text: what it says, for the log (an enum's or name's text, a number's digits).
    bool Plain(const std::string& type, size_t end, std::string* text) {
        const std::string root = Root(type);
        std::string t;
        if ((root == "ByteProperty" && !Params(type).empty()) || root == "EnumProperty" || root == "NameProperty" || root == "StrProperty") t = c.str(256);
        else if (root == "ByteProperty" || root == "BoolProperty") t = std::to_string(c.u8());
        else if (root == "IntProperty") t = std::to_string(c.i32());
        else if (PathType(root)) Paths(end, "");
        else return false;
        if (text) *text = t;
        return c.ok && c.p <= end;
    }

    bool Map(const std::string& field, const std::string& type, size_t end, int depth) {
        const std::vector<std::string> kv = Params(type);
        if (kv.size() != 2) { c.p = end; return true; }
        const int32_t removed = c.i32(), num = c.i32();
        if (!c.ok || removed != 0 || num < 0 || num > kMaxElements) { if (!c.ok) return Fail("map header"); c.p = end; return true; }
        const bool equipment = entry < 0 && (Prefix(field, "ArmorinSlots_") || Prefix(field, "WeaponinHands_") || Prefix(field, "WeaponsinSlots_"));
        const KitPlace place = Prefix(field, "ArmorinSlots_") ? KitPlace::Armour : Prefix(field, "WeaponinHands_") ? KitPlace::Hand : KitPlace::Sheath;
        for (int32_t i = 0; i < num; ++i) {
            std::string key;
            if (UserStruct(kv[0]) || !Plain(kv[0], end, &key)) { if (!c.ok) return Fail("map key"); c.p = end; return true; }
            if (equipment) { KitEntry e; e.place = place; e.index = i; e.keyName = key; out->push_back(e); entry = long(out->size() - 1); }
            const bool ok = UserStruct(kv[1]) ? List(end, depth + 1) : Plain(kv[1], end, nullptr);
            if (equipment) entry = -1;
            if (!c.ok) return false;
            if (!ok) { c.p = end; return true; }
        }
        return true;
    }

    bool Array(const std::string& type, size_t end, int depth) {
        const std::vector<std::string> p = Params(type);
        const int32_t num = c.i32();
        if (!c.ok) return Fail("array header");
        if (p.size() != 1 || num < 0 || num > kMaxElements) { c.p = end; return true; }
        for (int32_t i = 0; i < num; ++i) {
            const bool ok = UserStruct(p[0]) ? List(end, depth + 1) : Plain(p[0], end, nullptr);
            if (!c.ok) return false;
            if (!ok) { c.p = end; return true; }
        }
        return true;
    }

    // One property's value, in [c.p, end).
    bool Value(const std::string& field, const std::string& type, size_t end, int depth) {
        const std::string root = Root(type);
        if (root == "StructProperty") { if (UserStruct(type) && !List(end, depth + 1)) return false; }
        else if (root == "MapProperty") { if (!Map(field, type, end, depth)) return false; }
        else if (root == "ArrayProperty" || root == "SetProperty") { if (root == "ArrayProperty" && !Array(type, end, depth)) return false; }
        else if (PathType(root)) Paths(end, field);
        else if (KitEntry* e = Cur(); e && Prefix(field, "Name_") && root == "NameProperty") {
            e->name = c.str(256);
            if (!c.ok) return Fail("value");
        }
        if (!c.ok || c.p > end) return Fail("value overran its size");
        c.p = end;
        return true;
    }

    // Tagged properties up to "None", all within end. depth 0: the save's own properties, where only the passport is read.
    bool List(size_t end, int depth) {
        if (depth > kMaxDepth) return Fail("nested too deep");
        for (int props = 0;; ++props) {
            if (props > 512) return Fail("too many properties");
            const std::string name = c.str(256);
            if (!c.ok || c.p > end) return Fail("truncated");
            if (name == "None") return true;
            const std::string type = c.typeName();
            const int32_t size = c.i32();
            const uint8_t flags = c.u8();
            if (!c.ok || size < 0) return Fail("property tag");
            if (flags & 0x01) c.i32();
            if (flags & 0x02) c.skip(16);
            if (!c.ok || size_t(size) > end - c.p) return Fail("property overruns");
            const size_t vend = c.p + size_t(size);
            if (depth == 0 && name != kPassportSaveProperty) { c.p = vend; continue; }
            if (!Value(name, type, vend, depth)) return false;
        }
    }
};
}  // namespace kit_detail

// The kit's pieces, in file order. False, with why, when the bytes are not a save this reader follows (out then holds what was
// read before the problem, which the caller must not trust).
inline bool ReadKitEntries(const uint8_t* d, size_t n, std::vector<KitEntry>& out, std::string* why = nullptr) {
    out.clear();
    auto fail = [why](const char* w) { if (why) *why = w; return false; };
    if (!d || n < 64) return fail("size");
    kit_detail::Walk w{gvas_detail::Cursor{d, n}, &out};
    if (const char* bad = gvas_detail::ReadSaveHeader(w.c)) return fail(bad);
    if (!w.List(n, 0)) return fail(w.why ? w.why : "unreadable");
    return true;
}

}  // namespace hsm
