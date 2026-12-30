/**
 * @file NativeHelpers.hpp
 * @brief Inline VM yield, sleep, and error-raising helpers for Pawn native implementations.
 */

#pragma once

#include "systems/ScriptingSystem.hpp"
#include "types/ScriptTypes.hpp"

namespace pawn_bindings::natives
{

namespace detail
{

/// Bridges friend access to ScriptingSystem::raiseError without forward-declaring inline free functions in
/// ScriptingSystem.hpp.
struct VmAccess
{
    static void raiseError(ScriptError err)
    {
        ScriptingSystem::getInstance().raiseError(err);
    }
};

} // namespace detail

/**
 * @brief Raises a Pawn VM error or control signal on the active running native call.
 */
inline void raiseError(ScriptError err)
{
    detail::VmAccess::raiseError(err);
}

/**
 * @brief Signals the active Pawn VM to yield until the next frame and re-run this native on resume.
 */
inline void yield()
{
    raiseError(ScriptError::VM_YIELD);
}

/**
 * @brief Signals the active Pawn VM to enter SLEEPING state and continue at the next instruction on resume.
 */
inline void sleep()
{
    raiseError(ScriptError::VM_SLEEP);
}

/**
 * @brief Yields if @p condition is true, returning @p condition so callers can write `if (yieldIf(cond)) return;`.
 */
[[nodiscard]] inline bool yieldIf(bool condition)
{
    if (condition)
    {
        yield();
    }
    return condition;
}

/**
 * @brief Sleeps if @p condition is true, returning @p condition so callers can write `if (sleepIf(cond)) return;`.
 */
[[nodiscard]] inline bool sleepIf(bool condition)
{
    if (condition)
    {
        sleep();
    }
    return condition;
}

} // namespace pawn_bindings::natives
