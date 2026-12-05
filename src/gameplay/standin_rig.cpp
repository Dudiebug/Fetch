#include "gameplay/standin_rig.h"
#include "combat/hsm_handloss.h"
#include "sync/hsm_grip.h"
#include "sync/hsm_pose_codec.h"
#include "util/hsm_names.h"
#include "log.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <set>
#include <string>

namespace hsm::game {
using namespace hsm::ue;
using sync::Q4;
using sync::V3;

namespace {
struct FObjArray { UObject** data = nullptr; int32_t num = 0, max = 0; };

constexpr const char* kWeaponFields[sync::kPoseWeapons] = {"Weapon R", "Weapon L"};
constexpr const char* kSlotFields[FighterRig::kSheathSlots] = {"Weapon Slot R 1", "Weapon Slot R 2", "Weapon Slot Back",
                                                               "Weapon Slot L 1", "Weapon Slot L 2"};
constexpr const char* kGripBoolFields[] = {"L Hand In Offhand Attached", "R Alt Grip", "Mordhau Grip", "2H Switched Hands (Temp)",
                                            "R Hand Reverse Grip"};
static_assert(sizeof(kGripBoolFields) / sizeof(kGripBoolFields[0]) == 5, "GripState has five flags");
constexpr const char* kFistsPrefix = "Weapon_Fists";
constexpr int kHandBone[2] = {sync::kBoneHandR, sync::kBoneHandL};

constexpr double kHeldMaxUu = 150.0;
constexpr const char* kFlailTag = "Flail";
constexpr int kHeadScanEvery = 15;
constexpr int32_t kFlailMaxBones = 64;

double SteadyMs() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

V3 ToV3(const FVector& v) { return {v.x, v.y, v.z}; }
FVector ToF(const V3& v) { return {v.x, v.y, v.z}; }
Q4 ToQ4(const FQuat& q) { return {q.x, q.y, q.z, q.w}; }
V3 Sub(const V3& a, const V3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
double Len(const V3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

double SegmentDistance(const V3& p, const V3& a, const V3& b) {
    const V3 ab = Sub(b, a), ap = Sub(p, a);
    const double len2 = ab.x * ab.x + ab.y * ab.y + ab.z * ab.z;
    const double t = len2 > 1e-9 ? std::clamp((ap.x * ab.x + ap.y * ab.y + ap.z * ab.z) / len2, 0.0, 1.0) : 0.0;
    return Len(Sub(ap, V3{ab.x * t, ab.y * t, ab.z * t}));
}

UObject* ObjField(UObject* o, const char* name) { UObject** p = Field<UObject*>(o, name); return p ? *p : nullptr; }
bool Live(const UObject* o, int32_t index) { return o && index >= 0 && ObjectAt(index) == o; }

FProperty* TypedField(const UClass* cls, const char* name, const char* type) {
    static std::set<std::string> said;
    FProperty* p = FindProperty(cls, name);
    if (!p) { if (said.insert(name).second) HSM_LOG("rig: Willie has no field '%s' (said once)", name); return nullptr; }
    const std::string t = PropertyType(p);
    if (t != type) { if (said.insert(name).second) HSM_LOG("rig: Willie field '%s' is %s, not %s (said once)", name, t.c_str(), type); return nullptr; }
    return p;
}

bool HasBone(UObject* mesh, const char* bone) {
    Call index(mesh, "GetBoneIndex");
    index.setName("BoneName", MakeName(bone));
    return index.invoke() && index.get<int32_t>("ReturnValue") >= 0;
}

UObject* FlailComponent(UObject* actor) {
    UClass* skel = FindClass("SkeletalMeshComponent");
    if (!skel) return nullptr;
    auto first = [](Call& c, bool joint) -> UObject* {
        UObject* found = nullptr;
        if (!c.invoke()) return nullptr;
        void* value = c.paramPtr("ReturnValue");
        const FObjArray* arr = static_cast<const FObjArray*>(value);
        if (arr && arr->data && arr->num > 0 && arr->num <= 64) {
            if (!joint) found = arr->data[0];
            else
                for (int32_t i = 0; i < arr->num && !found; ++i)
                    if (UObject* o = arr->data[i]; o && HasBone(o, "Joint1")) found = o;
        }
        if (FProperty* prop = FindProperty(c.function(), "ReturnValue"); prop && value) ClearPropertyValue(prop, value);
        return found;
    };
    Call byTag(actor, "GetComponentsByTag");
    byTag.set<UClass*>("ComponentClass", skel).setName("Tag", MakeName(kFlailTag));
    if (UObject* c = first(byTag, false)) return c;
    Call byClass(actor, "K2_GetComponentsByClass");
    byClass.set<UClass*>("ComponentClass", skel);
    return first(byClass, true);
}

int ObjectType(UObject* c) {
    if (!c) return -1;
    Call t(c, "GetCollisionObjectType");
    return t.invoke() ? int(t.get<uint8_t>("ReturnValue")) : -1;
}
}  // namespace

bool FighterRig::Bind(UObject* willie) {
    if (willie && willie == willie_ && StillValid()) return true;
    UObject* const quiet = failLogged_;
    Unbind();
    failLogged_ = quiet;
    const bool log = willie != failLogged_;
    UObject* mesh = willie ? ObjField(willie, "Mesh") : nullptr;
    if (!mesh) return false;
    for (int i = 0; i < sync::kPoseBones; ++i) {
        const FName n = MakeName(sync::kPoseBoneNames[i]);
        Call c(mesh, "GetBoneIndex");
        c.setName("BoneName", n);
        if (!c.invoke() || c.get<int32_t>("ReturnValue") < 0) {
            if (log) HSM_LOG("rig: %s has no bone %s", ObjectName(willie).c_str(), sync::kPoseBoneNames[i]);
            failLogged_ = willie;
            return false;
        }
        bones_[i] = n;
    }
    const UClass* mc = ClassOf(mesh);
    socket_ = PreparedCall(mc, "GetSocketTransform", {"InSocketName", "TransformSpace", "ReturnValue"});
    linVelAt_ = PreparedCall(mc, "GetPhysicsLinearVelocityAtPoint", {"Point", "BoneName", "ReturnValue"});
    angVel_ = PreparedCall(mc, "GetPhysicsAngularVelocityInDegrees", {"BoneName", "ReturnValue"});
    if (!socket_.valid() || !linVelAt_.valid() || !angVel_.valid()) {
        if (log) HSM_LOG("rig: %s: per-frame engine calls did not resolve", ObjectName(willie).c_str());
        Unbind();
        failLogged_ = willie;
        return false;
    }
    const UClass* wc = ClassOf(willie);
    for (int w = 0; w < sync::kPoseWeapons; ++w)
        if (FProperty* p = TypedField(wc, kWeaponFields[w], "ObjectProperty")) weaponOffset_[w] = PropertyOffset(p);
    for (int k = 0; k < kSheathSlots; ++k)
        if (FProperty* p = TypedField(wc, kSlotFields[k], "ObjectProperty")) slotOffset_[k] = PropertyOffset(p);
    if (uint8_t* p = Field<uint8_t>(willie, "R_GripType_Current")) gripTypeOffset_[0] = int32_t(p - reinterpret_cast<uint8_t*>(willie));
    if (uint8_t* p = Field<uint8_t>(willie, "L_GripType_Current")) gripTypeOffset_[1] = int32_t(p - reinterpret_cast<uint8_t*>(willie));
    for (int i = 0; i < 5; ++i) gripFlag_[i] = TypedField(wc, kGripBoolFields[i], "BoolProperty");
    willie_ = willie;
    willieIndex_ = ObjectIndex(willie);
    mesh_ = mesh;
    meshIndex_ = ObjectIndex(mesh);
    HSM_LOG("rig: bound %s (%d bones)", ObjectName(willie).c_str(), sync::kPoseBones);
    return true;
}

void FighterRig::Unbind() {
    *this = FighterRig();
}

bool FighterRig::StillValid() const { return Live(willie_, willieIndex_) && Live(mesh_, meshIndex_); }

UObject* FighterRig::FieldAt(int32_t offset) const {
    return offset >= 0 ? *reinterpret_cast<UObject* const*>(reinterpret_cast<const uint8_t*>(willie_) + offset) : nullptr;
}

void FighterRig::RefreshWeapon(int w) {
    Weapon& wp = weapons_[w];
    UObject* actor = FieldAt(weaponOffset_[w]);
    if (w == 1 && actor && actor == FieldAt(weaponOffset_[0])) actor = nullptr;
    if (actor == wp.actor && (!actor || Live(actor, wp.index))) return;
    if (wp.actor && actor != wp.actor && !FieldAt(weaponOffset_[w])) CheckHandLoss(w, wp);
    wp = Weapon{};
    if (!actor) return;
    wp.actor = actor;
    wp.index = ObjectIndex(actor);
    const std::string cls = ObjectName(reinterpret_cast<UObject*>(ClassOf(actor)));
    wp.classHash = sync::WeaponClassHash(cls.c_str());
    wp.fists = StartsWithNameAscii(cls, kFistsPrefix);
    if (wp.fists) return;
    Call rc(actor, "K2_GetRootComponent");
    UObject* root = rc.invoke() ? rc.get<UObject*>("ReturnValue") : nullptr;
    if (!root) { HSM_LOG("rig: %s slot %d (%s) has no root component", ObjectName(willie_).c_str(), w, cls.c_str()); return; }
    const UClass* c = ClassOf(root);
    wp.toWorld = PreparedCall(c, "K2_GetComponentToWorld", {"ReturnValue"});
    wp.simulating = PreparedCall(c, "IsSimulatingPhysics", {"BoneName", "ReturnValue"});
    wp.linVelAt = PreparedCall(c, "GetPhysicsLinearVelocityAtPoint", {"Point", "BoneName", "ReturnValue"});
    wp.angVel = PreparedCall(c, "GetPhysicsAngularVelocityInDegrees", {"BoneName", "ReturnValue"});
    if (!wp.toWorld.valid() || !wp.simulating.valid() || !wp.linVelAt.valid() || !wp.angVel.valid()) {
        HSM_LOG("rig: %s slot %d (%s): root %s is not a physics body", ObjectName(willie_).c_str(), w, cls.c_str(),
                ObjectName(root).c_str());
        return;
    }
    wp.root = root;
    wp.rootIndex = ObjectIndex(root);
    wp.base = ObjField(actor, "Root Scene");
    wp.tip = ObjField(actor, "TippyTipScene");
    if (wp.base) wp.baseIndex = ObjectIndex(wp.base);
    if (wp.tip) wp.tipIndex = ObjectIndex(wp.tip);
    if (wp.base) wp.baseLoc = PreparedCall(ClassOf(wp.base), "K2_GetComponentLocation", {"ReturnValue"});
    if (wp.tip) wp.tipLoc = PreparedCall(ClassOf(wp.tip), "K2_GetComponentLocation", {"ReturnValue"});
    if (UObject* flail = FlailComponent(actor)) {
        const UClass* fc = ClassOf(flail);
        wp.headSocket = PreparedCall(fc, "GetSocketTransform", {"InSocketName", "TransformSpace", "ReturnValue"});
        wp.headSim = PreparedCall(fc, "IsSimulatingPhysics", {"BoneName", "ReturnValue"});
        wp.headLinVelAt = PreparedCall(fc, "GetPhysicsLinearVelocityAtPoint", {"Point", "BoneName", "ReturnValue"});
        wp.headAngVel = PreparedCall(fc, "GetPhysicsAngularVelocityInDegrees", {"BoneName", "ReturnValue"});
        if (wp.headSocket.valid() && wp.headSim.valid() && wp.headLinVelAt.valid() && wp.headAngVel.valid()) {
            wp.flail = flail;
            wp.flailIndex = ObjectIndex(flail);
        } else {
            HSM_LOG("rig: %s: flail chain %s found but its physics functions are missing", cls.c_str(), ObjectName(flail).c_str());
        }
    }
    HSM_LOG("rig: %s slot %d = %s (root %s, base %s, tip %s, flail %s)", ObjectName(willie_).c_str(), w, cls.c_str(),
            ObjectName(root).c_str(), wp.base ? "yes" : "no", wp.tip ? "yes" : "no", wp.flail ? ObjectName(wp.flail).c_str() : "no");
}

void FighterRig::CheckHandLoss(int w, const Weapon& wp) {
    if (wp.fists || !wp.actor || !Live(wp.actor, wp.index)) return;
    combat::HandLossInput in;
    in.ownLive = true;
    in.wasHeld = true;
    in.gone = true;
    if (w == 0) {
        GetBool(willie_, "R Grab Pressed", in.grabPressed);
        GetBool(willie_, "Dropping R", in.dropping);
    } else {
        GetBool(willie_, "L Grab Pressed", in.grabPressed);
        GetBool(willie_, "Dropping L", in.dropping);
    }
    for (int k = 0; k < kSheathSlots; ++k)
        if (FieldAt(slotOffset_[k]) == wp.actor) in.sheathed = true;
    Call dying(wp.actor, "IsActorBeingDestroyed");
    in.destroyed = dying.invoke() && dying.get<bool>("ReturnValue");
    if (!combat::LeftHandUnasked(in)) return;
    HSM_LOG("rig: own %s left the hand (frame %.0f ms, no release pressed)", ObjectName(wp.actor).c_str(), readGapMs_);
}

bool FighterRig::ReadWeapon(int w, const V3& hand) {
    Weapon& wp = weapons_[w];
    wp.read = wp.haveTip = wp.farFromHand = false;
    if (!wp.root || !Live(wp.actor, wp.index) || !Live(wp.root, wp.rootIndex)) return false;
    wp.simulating.put(0, FName{});
    if (!wp.simulating.invoke(wp.root) || !wp.simulating.take<bool>(1)) return false;
    if (!wp.toWorld.invoke(wp.root)) return false;
    const FTransform t = wp.toWorld.take<FTransform>(0);
    wp.pos = ToV3(t.translation);
    wp.rot = ToQ4(t.rotation);
    wp.scale = ToV3(t.scale);
    wp.basePos = wp.tipPos = wp.pos;
    if (Live(wp.base, wp.baseIndex) && wp.baseLoc.invoke(wp.base)) wp.basePos = ToV3(wp.baseLoc.take<FVector>(0));
    if (Live(wp.tip, wp.tipIndex) && wp.tipLoc.invoke(wp.tip)) { wp.tipPos = ToV3(wp.tipLoc.take<FVector>(0)); wp.haveTip = true; }
    wp.farFromHand = SegmentDistance(hand, wp.pos, wp.tipPos) > kHeldMaxUu;
    if (wp.farFromHand) return false;
    wp.read = true;
    return true;
}

bool FighterRig::ReadHead(Weapon& wp, sync::BoneSample& out) {
    if (wp.head) {
        if (!Live(wp.head, wp.headIndex) || !Live(wp.actor, wp.index)) {
            wp.parts.clear(); wp.partIndex.clear(); wp.head = nullptr; wp.headIndex = -1;
            return false;
        }
        wp.headSim.put(0, FName{});
        if (!wp.headSim.invoke(wp.head) || !wp.headSim.take<bool>(1)) return false;
        if (!wp.headToWorld.invoke(wp.head)) return false;
        const FTransform t = wp.headToWorld.take<FTransform>(0);
        out = sync::BoneSample{ToV3(t.translation), ToQ4(t.rotation), V3{}, V3{}};
        wp.headLinVelAt.put(0, t.translation).put(1, FName{});
        if (wp.headLinVelAt.invoke(wp.head)) out.vel = ToV3(wp.headLinVelAt.take<FVector>(2));
        wp.headAngVel.put(0, FName{});
        if (wp.headAngVel.invoke(wp.head)) out.angVelDeg = ToV3(wp.headAngVel.take<FVector>(1));
        return true;
    }
    if (!wp.flail || !Live(wp.flail, wp.flailIndex)) {
        if (wp.root && !wp.fists && wp.headTries++ % kHeadScanEvery == 0) ScanParts(wp);
        return false;
    }
    if (!wp.haveHeadBone) {
        if (wp.headTries++ % kHeadScanEvery != 0) return false;
        Call count(wp.flail, "GetNumBones");
        const int32_t n = count.invoke() ? std::min(count.get<int32_t>("ReturnValue"), kFlailMaxBones) : 0;
        for (int32_t b = n - 1; b >= 0; --b) {
            Call name(wp.flail, "GetBoneName");
            name.set<int32_t>("BoneIndex", b);
            if (!name.invoke()) continue;
            const FName bone = name.get<FName>("ReturnValue");
            wp.headSim.put(0, bone);
            if (!wp.headSim.invoke(wp.flail) || !wp.headSim.take<bool>(1)) continue;
            wp.headBone = bone;
            wp.haveHeadBone = true;
            HSM_LOG("rig: %s flail head = bone %s (%d of %d)", ObjectName(willie_).c_str(), NameToString(bone).c_str(), b, n);
            break;
        }
        if (!wp.haveHeadBone) return false;
    }
    wp.headSim.put(0, wp.headBone);
    if (!wp.headSim.invoke(wp.flail) || !wp.headSim.take<bool>(1)) return false;
    wp.headSocket.put(0, wp.headBone);
    if (!wp.headSocket.invoke(wp.flail)) return false;
    const FTransform t = wp.headSocket.take<FTransform>(2);
    out = sync::BoneSample{ToV3(t.translation), ToQ4(t.rotation), V3{}, V3{}};
    wp.headLinVelAt.put(0, t.translation).put(1, wp.headBone);
    if (wp.headLinVelAt.invoke(wp.flail)) out.vel = ToV3(wp.headLinVelAt.take<FVector>(2));
    wp.headAngVel.put(0, wp.headBone);
    if (wp.headAngVel.invoke(wp.flail)) out.angVelDeg = ToV3(wp.headAngVel.take<FVector>(1));
    return true;
}

void FighterRig::ScanParts(Weapon& wp) {
    if (!primitiveClass_) primitiveClass_ = FindClass("PrimitiveComponent");
    if (!primitiveClass_ || !wp.actor || !wp.root) return;
    Call byClass(wp.actor, "K2_GetComponentsByClass");
    byClass.set<UClass*>("ComponentClass", primitiveClass_);
    if (!byClass.valid() || !byClass.invoke()) return;
    void* value = byClass.paramPtr("ReturnValue");
    const FObjArray* arr = static_cast<const FObjArray*>(value);
    std::vector<UObject*> found;
    if (arr && arr->data && arr->num > 0 && arr->num <= 64)
        for (int32_t i = 0; i < arr->num; ++i) {
            UObject* c = arr->data[i];
            if (!c || c == wp.root || c == wp.base || c == wp.tip) continue;
            Call sim(c, "IsSimulatingPhysics");
            sim.setName("BoneName", FName{});
            if (sim.valid() && sim.invoke() && sim.get<bool>("ReturnValue")) found.push_back(c);
        }
    if (FProperty* prop = FindProperty(byClass.function(), "ReturnValue"); prop && value) ClearPropertyValue(prop, value);
    if (found.empty()) return;
    UObject* head = nullptr;
    for (UObject* c : found)
        if (StartsWithNameAscii(ObjectName(c), "Blade")) { head = c; break; }
    if (!head) {
        double farthest = -1.0;
        for (UObject* c : found) {
            Call at(c, "K2_GetComponentLocation");
            if (!at.invoke()) continue;
            const double d = Len(Sub(ToV3(at.get<FVector>("ReturnValue")), wp.pos));
            if (d > farthest) { farthest = d; head = c; }
        }
        if (!head) return;
    }
    const UClass* hc = ClassOf(head);
    wp.headToWorld = PreparedCall(hc, "K2_GetComponentToWorld", {"ReturnValue"});
    wp.headSim = PreparedCall(hc, "IsSimulatingPhysics", {"BoneName", "ReturnValue"});
    wp.headLinVelAt = PreparedCall(hc, "GetPhysicsLinearVelocityAtPoint", {"Point", "BoneName", "ReturnValue"});
    wp.headAngVel = PreparedCall(hc, "GetPhysicsAngularVelocityInDegrees", {"BoneName", "ReturnValue"});
    if (!wp.headToWorld.valid() || !wp.headSim.valid() || !wp.headLinVelAt.valid() || !wp.headAngVel.valid()) {
        wp.headTries = 1;
        return;
    }
    wp.parts = found;
    wp.partIndex.clear();
    for (UObject* c : found) wp.partIndex.push_back(ObjectIndex(c));
    wp.head = head;
    wp.headIndex = ObjectIndex(head);
    wp.headBone = FName{};
    wp.haveHeadBone = false;
}

bool FighterRig::Read(uint32_t tsMs, uint16_t stepUs, sync::PoseFrame* frame, sync::FighterNow*) {
    if (!StillValid() || !frame) return false;
    {
        const double t = SteadyMs();
        readGapMs_ = lastReadMs_ >= 0.0 ? t - lastReadMs_ : 0.0;
        lastReadMs_ = t;
    }
    frame->tsMs = tsMs;
    frame->stepUs = stepUs;
    V3 hand[2]{};
    for (int i = 0; i < sync::kPoseBones; ++i) {
        socket_.put(0, bones_[i]);
        if (!socket_.invoke(mesh_)) return false;
        const FTransform t = socket_.take<FTransform>(2);
        const V3 pos = ToV3(t.translation);
        const Q4 rot = ToQ4(t.rotation);
        if (i == kHandBone[0]) hand[0] = pos;
        if (i == kHandBone[1]) hand[1] = pos;
        sync::BoneSample& b = frame->bones[i];
        b = sync::BoneSample{pos, rot, V3{}, V3{}};
        if (sync::kPoseHasBody[i]) {
            linVelAt_.put(0, t.translation).put(1, bones_[i]);
            if (linVelAt_.invoke(mesh_)) b.vel = ToV3(linVelAt_.take<FVector>(2));
            angVel_.put(0, bones_[i]);
            if (angVel_.invoke(mesh_)) b.angVelDeg = ToV3(angVel_.take<FVector>(1));
        }
    }
    for (int w = 0; w < sync::kPoseWeapons; ++w) {
        RefreshWeapon(w);
        Weapon& wp = weapons_[w];
        const bool wasHeld = wp.wasHeld;
        const bool held = ReadWeapon(w, hand[w]);
        wp.wasHeld = held;
        if (wasHeld && !held && wp.farFromHand) CheckHandLoss(w, wp);
        sync::BoneSample head{};
        const bool haveHead = held && ReadHead(wp, head);
        sync::WeaponSample& s = frame->weapons[w];
        s = sync::WeaponSample{};
        if (held) {
            s.present = true;
            s.hand = static_cast<uint8_t>(w);
            s.classHash = wp.classHash;
            s.pos = wp.pos;
            s.rot = wp.rot;
            wp.linVelAt.put(0, ToF(wp.pos)).put(1, FName{});
            if (wp.linVelAt.invoke(wp.root)) s.vel = ToV3(wp.linVelAt.take<FVector>(2));
            wp.angVel.put(0, FName{});
            if (wp.angVel.invoke(wp.root)) s.angVelDeg = ToV3(wp.angVel.take<FVector>(1));
            s.base = wp.basePos;
            s.tip = wp.tipPos;
            s.hasHead = haveHead;
            if (haveHead) s.head = head;
        }
    }
    frame->grip = ReadGrip();
    const sync::GripState& g = frame->grip;
    const int toggles = sync::SeatKey(g.altGrip, g.mordhau, g.reverseR) | (g.switched2H ? 8 : 0);
    if (toggles != ownToggles_) {
        ownToggles_ = toggles;
        HSM_LOG("rig: %s sends grips R %u L %u%s%s%s%s", ObjectName(willie_).c_str(), unsigned(g.gripR), unsigned(g.gripL),
                g.altGrip ? " alt" : "", g.mordhau ? " mordhau" : "", g.switched2H ? " switched" : "", g.reverseR ? " reverse" : "");
    }
    if (!typesLogged_) {
        typesLogged_ = true;
        auto type = [this](int w) { const Weapon& wp = weapons_[w]; return Live(wp.root, wp.rootIndex) ? ObjectType(wp.root) : -1; };
        HSM_LOG("rig: %s collision object types: mesh %d, weapon R %d, weapon L %d", ObjectName(willie_).c_str(), ObjectType(mesh_),
                type(0), type(1));
    }
    return true;
}

sync::GripState FighterRig::ReadGrip() const {
    sync::GripState g;
    if (!willie_) return g;
    const auto* base = reinterpret_cast<const uint8_t*>(willie_);
    if (gripTypeOffset_[0] >= 0) g.gripR = base[gripTypeOffset_[0]];
    if (gripTypeOffset_[1] >= 0) g.gripL = base[gripTypeOffset_[1]];
    bool* const flags[5] = {&g.offhand, &g.altGrip, &g.mordhau, &g.switched2H, &g.reverseR};
    for (int i = 0; i < 5; ++i) {
        bool v = false;
        if (gripFlag_[i] && GetBoolValue(gripFlag_[i], base + PropertyOffset(gripFlag_[i]), v)) *flags[i] = v;
    }
    return g;
}

}  // namespace hsm::game
