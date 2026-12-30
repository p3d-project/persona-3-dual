#include "Camera.hpp"

#include "NativeHelpers.hpp"
#include "core/logger.hpp"
#include "systems/CameraSystem.hpp"
#include <format>
#include <utility>

namespace pawn_bindings::natives
{

void waitFrames(int waitTime)
{
    static int waitCounter = 0;

    if (yieldIf(waitCounter < waitTime))
    {
        waitCounter++;
        return;
    }

    waitCounter = 0;
}

CameraMode getCameraMode()
{
    return CameraSystem::getInstance().getMode();
}

void setCameraMode(CameraMode newMode)
{
    logMessage(LogSeverity::DEBUG, std::format("Setting camara to: {}", std::to_underlying(newMode)));
    ae::broadcastEvent(Event::SetCameraMode{newMode});
}

} // namespace pawn_bindings::natives
