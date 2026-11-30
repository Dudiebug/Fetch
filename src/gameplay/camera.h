// The pilot's camera (camera.cpp): a CameraActor of its own that orbits a fighter or flies free, and the view put on it and
// back. Game thread.
#pragma once
#include "gameplay/adapter.h"
#include "match/hsm_freecam.h"
#include "ue/engine.h"

namespace fetch::camera {

// The camera orbits target's head (smoothed; pulled in short of a wall, looking through target and alsoIgnore). snap: cut to
// it at once. The camera, nullptr when it could not be spawned (logged once).
hsm::ue::UObject* FollowCamera(hsm::game::Adapter& a, hsm::ue::UObject* target, hsm::ue::UObject* alsoIgnore, bool snap, float dtSeconds,
                               const hsm::freecam::Orbit& orbit);
// The camera at a free-flight pose.
hsm::ue::UObject* FreeCamera(hsm::game::Adapter& a, const hsm::freecam::Pose& pose);
// Where the camera was last put (false: not yet).
bool CameraPose(hsm::freecam::Pose& out);
// The mouse since the last call (dx right, dy up) and the wheel's notches, from the local controller.
struct MouseDelta { double dx = 0, dy = 0, wheel = 0; };
bool ReadMouse(hsm::game::Adapter& a, MouseDelta& out);
// The camera destroyed (hand-back, a level change).
void EndFollowCamera(hsm::game::Adapter& a);
// The local view on target, blended over blendSeconds; ResetViewToPawn: back on the local player's own fighter.
bool SetViewTarget(hsm::game::Adapter& a, hsm::ue::UObject* target, float blendSeconds);
bool ResetViewToPawn(hsm::game::Adapter& a);

}  // namespace fetch::camera
