#include "NativeFunctions.hpp"

#include "Camera.hpp"
#include "scripting/NativeBinding.hpp"

namespace pawn_bindings::natives
{
namespace
{
constexpr auto NATIVE_TABLE = pawn_bindings::makeNativeTable(pawn_bindings::native<&waitFrames>("WAIT"),
                                                             pawn_bindings::native<&getCameraMode>("GET_CAMERA_MODE"),
                                                             pawn_bindings::native<&setCameraMode>("SET_CAMERA_MODE"));
} // namespace

etl::span<const AMX_NATIVE_INFO> getNativeTable()
{
    return NATIVE_TABLE;
}

} // namespace pawn_bindings::natives
