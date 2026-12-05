// Read-only pose reader for one fighter: binds the 23 pose bones of its Mesh and the held weapons' root bodies
// with per-frame engine calls resolved once (ue::PreparedCall), and reads them into sync::PoseFrame. Game thread only.
#pragma once
#include "sync/hsm_pose.h"
#include "ue/engine.h"
#include <array>
#include <cstdint>
#include <vector>

namespace hsm::sync { struct FighterNow; }

namespace hsm::game {

class FighterRig {
public:
    static constexpr int kSheathSlots = 5;   // "Weapon Slot R 1" ... "Weapon Slot L 2"
    bool Bind(ue::UObject* willie);
    void Unbind();
    bool Bound() const { return willie_ != nullptr; }
    ue::UObject* Willie() const { return willie_; }
    bool StillValid() const;
    bool Read(uint32_t tsMs, uint16_t stepUs, sync::PoseFrame* frame, sync::FighterNow* now);

private:
    sync::GripState ReadGrip() const;
    struct Weapon {
        ue::UObject* actor = nullptr;
        int32_t index = -1;
        ue::UObject* root = nullptr;
        int32_t rootIndex = -1;
        ue::UObject* base = nullptr;
        int32_t baseIndex = -1;
        ue::UObject* tip = nullptr;
        int32_t tipIndex = -1;
        bool fists = false;
        uint32_t classHash = 0;
        ue::PreparedCall toWorld, simulating, linVelAt, angVel, baseLoc, tipLoc;
        ue::UObject* flail = nullptr;
        int32_t flailIndex = -1;
        ue::FName headBone{};
        bool haveHeadBone = false;
        int headTries = 0;
        ue::PreparedCall headSocket, headSim, headLinVelAt, headAngVel;
        std::vector<ue::UObject*> parts;
        std::vector<int32_t> partIndex;
        ue::UObject* head = nullptr;
        int32_t headIndex = -1;
        ue::PreparedCall headToWorld;
        bool read = false, haveTip = false;
        bool wasHeld = false, farFromHand = false;
        sync::V3 pos{}, basePos{}, tipPos{}, scale{1, 1, 1};
        sync::Q4 rot{};
    };
    ue::UObject* FieldAt(int32_t offset) const;
    void RefreshWeapon(int w);
    bool ReadWeapon(int w, const sync::V3& handPos);
    void CheckHandLoss(int w, const Weapon& wp);
    bool ReadHead(Weapon& wp, sync::BoneSample& out);
    void ScanParts(Weapon& wp);

    ue::UObject* willie_ = nullptr;
    int32_t willieIndex_ = -1;
    ue::UObject* mesh_ = nullptr;
    int32_t meshIndex_ = -1;
    std::array<ue::FName, sync::kPoseBones> bones_{};
    ue::PreparedCall socket_, linVelAt_, angVel_;
    std::array<Weapon, sync::kPoseWeapons> weapons_{};
    int32_t weaponOffset_[sync::kPoseWeapons] = {-1, -1};
    int32_t slotOffset_[kSheathSlots] = {-1, -1, -1, -1, -1};
    int32_t gripTypeOffset_[2] = {-1, -1};
    ue::FProperty* gripFlag_[5] = {};
    int ownToggles_ = -1;
    double lastReadMs_ = -1.0, readGapMs_ = 0.0;
    bool typesLogged_ = false;
    ue::UObject* failLogged_ = nullptr;
    ue::UClass* primitiveClass_ = nullptr;
};

}  // namespace hsm::game
