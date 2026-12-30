#pragma once

#include "types/CameraTypes.hpp"

namespace pawn_bindings::natives
{

void waitFrames(int waitTime);

[[nodiscard]] CameraMode getCameraMode();

void setCameraMode(CameraMode newMode);

} // namespace pawn_bindings::natives
