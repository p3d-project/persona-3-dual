#pragma once

#include <amx.h>
#include <etl/span.h>

namespace pawn_bindings::natives
{

/**
 * @brief Returns the fixed compile-time table of Pawn native functions exposed by the engine.
 */
[[nodiscard]] etl::span<const AMX_NATIVE_INFO> getNativeTable();

} // namespace pawn_bindings::natives
