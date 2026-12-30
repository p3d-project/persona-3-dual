/**
 * @file ScriptTypes.hpp
 * @brief Type definitions, status enumerations, and error codes for the ScriptingSystem.
 * @author Joey Luu (Nothing)
 */

#pragma once

#include "etl/string_view.h"
#include <amx.h>
#include <cstdint>

/**
 * @brief Execution status of the Pawn virtual machine.
 */
enum class VmStatus : uint8_t
{
    UNINITIALIZED, ///< The VM is uninitialized or has been reset; no script has been loaded.
    READY,         ///< A script is loaded and initialized in memory, ready for execution.
    RUNNING,       ///< The VM is currently executing the loaded script
    SLEEPING, ///< The Script has been put to sleep stopping execution until it is resumed. Similar to Stopped except with the expectation that it will resume.
    YIELDED,  ///< Script has yielded execution back to the engine until the next frame.
    STOPPED,  ///< Script execution has been explicitly stopped.
    FINISHED, ///< Script execution completed successfully.
    ERROR,    ///< An unrecoverable error occurred.
};

/**
 * @brief Unified error codes for the ScriptingSystem
 *
 * Encompasses both the system errors (codes 1-99) and
 * underlying Pawn AMX virtual machine interpreter errors (codes 100+).
 */
enum class ScriptError : uint8_t
{
    NONE = 0, ///< No error occurred.

    // System Lifecycle & Asset Errors (1 - 99)
    FILE_NOT_FOUND = 1,      ///< Script file could not be found or opened from disk.
    FILE_TOO_SMALL = 2,      ///< Script file size is smaller than the required AMX header.
    INVALID_HEADER = 3,      ///< File corrupted or contains invalid AMX header metadata.
    EXCEEDS_MAX_MEMORY = 4,  ///< Script required memory exceeds the static VM memory buffer limit.
    NOT_LOADED = 5,          ///< Attempted an operation requiring a loaded script when none is loaded.
    NO_SCRIPT_TO_RELOAD = 6, ///< Cannot reload because no previous script path was recorded.
    NOT_RESUMABLE = 7,       ///< Script is not in a resumable state (must be SLEEPING, STOPPED, or YIELDED).
    FUNCTION_NOT_FOUND = 8,  ///< Exported public function was not found in the script.
    VARIABLE_NOT_FOUND = 9,  ///< Exported public variable was not found in the script.

    // Pawn VM Interpreter Errors (100+)
    VM_EXIT = 100 + AMX_ERR_EXIT,                    ///< Forced script termination (101).
    VM_ASSERT = 100 + AMX_ERR_ASSERT,                ///< Script assertion check failed (102).
    VM_STACK_COLLISION = 100 + AMX_ERR_STACKERR,     ///< Stack and heap collided; out of VM memory (103).
    VM_BOUNDS = 100 + AMX_ERR_BOUNDS,                ///< Array index out of bounds check failed (104).
    VM_MEM_ACCESS = 100 + AMX_ERR_MEMACCESS,         ///< Invalid or unauthorized memory access (105).
    VM_INVALID_INSTRUCTION = 100 + AMX_ERR_INVINSTR, ///< Unrecognized or invalid VM bytecode instruction (106).
    VM_STACK_UNDERFLOW = 100 + AMX_ERR_STACKLOW,     ///< Stack underflow occurred (107).
    VM_HEAP_UNDERFLOW = 100 + AMX_ERR_HEAPLOW,       ///< Heap underflow occurred (108).
    VM_CALLBACK = 100 + AMX_ERR_CALLBACK,            ///< Error occurred during native callback dispatch (109).
    VM_NATIVE_FAILED = 100 + AMX_ERR_NATIVE,         ///< Native function execution failed or reported error (110).
    VM_DIVIDE_BY_ZERO = 100 + AMX_ERR_DIVIDE,        ///< Division or modulo by zero (111).
    VM_SLEEP = 100 + AMX_ERR_SLEEP,                  ///< Execution paused by sleep instruction (112).
    VM_INVALID_STATE = 100 + AMX_ERR_INVSTATE,       ///< VM entered an invalid internal state (113).
    VM_OUT_OF_MEMORY = 100 + AMX_ERR_MEMORY,         ///< Dynamic memory allocation failed in VM (116).
    VM_BAD_FORMAT = 100 + AMX_ERR_FORMAT,            ///< Unsupported or incompatible P-code format (117).
    VM_VERSION_MISMATCH = 100 + AMX_ERR_VERSION,     ///< Incompatible P-code / AMX core version (118).
    VM_SYMBOL_NOT_FOUND = 100 + AMX_ERR_NOTFOUND,    ///< Required symbol could not be found (119).
    VM_BAD_INDEX = 100 + AMX_ERR_INDEX,              ///< Invalid public entry point index (120).
    VM_DEBUG = 100 + AMX_ERR_DEBUG,                  ///< Debugger hook or breakpoint error (121).
    VM_NOT_INITIALIZED = 100 + AMX_ERR_INIT,         ///< AMX instance was not initialized before execution (122).
    VM_USER_DATA = 100 + AMX_ERR_USERDATA,           ///< User data table limit reached (123).
    VM_INIT_JIT = 100 + AMX_ERR_INIT_JIT,            ///< JIT compiler initialization failure (124).
    VM_PARAMS = 100 + AMX_ERR_PARAMS,                ///< Parameter error passed to native or public function (125).
    VM_DOMAIN = 100 + AMX_ERR_DOMAIN,                ///< Domain error in mathematical calculation (126).
    VM_GENERAL = 100 + AMX_ERR_GENERAL,              ///< Unclassified general VM runtime error (127).
    VM_OVERLAY = 100 + AMX_ERR_OVERLAY,              ///< Overlay section load/execution error (128).
    VM_YIELD = 100 + AMX_ERR_YIELD,                  ///< Script yielded execution to engine frame loop (129).
};

/**
 * @brief Checks if an error code originated from the Pawn virtual machine interpreter.
 *
 * @param err The script error to check.
 * @return true if the error code is 100 or greater (Pawn VM interpreter error), false otherwise.
 */
[[nodiscard]] constexpr bool isVmError(ScriptError err)
{
    return static_cast<uint8_t>(err) >= 100;
}

/**
 * @brief Translates an AMX error code to a strongly-typed ScriptError.
 *
 * @param amxErr Raw error code from the Pawn AMX runtime (e.g. AMX_ERR_*).
 * @return Corresponding @ref ScriptError enum value.
 */
[[nodiscard]] constexpr ScriptError toScriptError(int amxErr)
{
    switch (amxErr)
    {
    case AMX_ERR_NONE:
        return ScriptError::NONE;
    case AMX_ERR_EXIT:
        return ScriptError::VM_EXIT;
    case AMX_ERR_ASSERT:
        return ScriptError::VM_ASSERT;
    case AMX_ERR_STACKERR:
        return ScriptError::VM_STACK_COLLISION;
    case AMX_ERR_BOUNDS:
        return ScriptError::VM_BOUNDS;
    case AMX_ERR_MEMACCESS:
        return ScriptError::VM_MEM_ACCESS;
    case AMX_ERR_INVINSTR:
        return ScriptError::VM_INVALID_INSTRUCTION;
    case AMX_ERR_STACKLOW:
        return ScriptError::VM_STACK_UNDERFLOW;
    case AMX_ERR_HEAPLOW:
        return ScriptError::VM_HEAP_UNDERFLOW;
    case AMX_ERR_CALLBACK:
        return ScriptError::VM_CALLBACK;
    case AMX_ERR_NATIVE:
        return ScriptError::VM_NATIVE_FAILED;
    case AMX_ERR_DIVIDE:
        return ScriptError::VM_DIVIDE_BY_ZERO;
    case AMX_ERR_SLEEP:
        return ScriptError::VM_SLEEP;
    case AMX_ERR_INVSTATE:
        return ScriptError::VM_INVALID_STATE;
    case AMX_ERR_MEMORY:
        return ScriptError::VM_OUT_OF_MEMORY;
    case AMX_ERR_FORMAT:
        return ScriptError::VM_BAD_FORMAT;
    case AMX_ERR_VERSION:
        return ScriptError::VM_VERSION_MISMATCH;
    case AMX_ERR_NOTFOUND:
        return ScriptError::VM_SYMBOL_NOT_FOUND;
    case AMX_ERR_INDEX:
        return ScriptError::VM_BAD_INDEX;
    case AMX_ERR_DEBUG:
        return ScriptError::VM_DEBUG;
    case AMX_ERR_INIT:
        return ScriptError::VM_NOT_INITIALIZED;
    case AMX_ERR_USERDATA:
        return ScriptError::VM_USER_DATA;
    case AMX_ERR_INIT_JIT:
        return ScriptError::VM_INIT_JIT;
    case AMX_ERR_PARAMS:
        return ScriptError::VM_PARAMS;
    case AMX_ERR_DOMAIN:
        return ScriptError::VM_DOMAIN;
    case AMX_ERR_GENERAL:
        return ScriptError::VM_GENERAL;
    case AMX_ERR_OVERLAY:
        return ScriptError::VM_OVERLAY;
    case AMX_ERR_YIELD:
        return ScriptError::VM_YIELD;
    default:
        return ScriptError::VM_GENERAL;
    }
}

/**
 * @brief Translates a ScriptError back into a raw AMX error code.
 *
 * @param err The script error to convert.
 * @return Matching `AMX_ERR_*` code (`AMX_ERR_NATIVE` fallback for engine-level errors).
 */
[[nodiscard]] constexpr int toAmxError(ScriptError err) noexcept
{
    if (err == ScriptError::NONE)
    {
        return AMX_ERR_NONE;
    }
    if (isVmError(err))
    {
        return static_cast<int>(err) - 100;
    }
    return AMX_ERR_NATIVE;
}

/**
 * @brief Converts a ScriptError into a human-readable descriptive string.
 *
 * @param err The script error to convert.
 * @return String view containing a human-readable description of the error.
 */
[[nodiscard]] constexpr etl::string_view toString(ScriptError err) noexcept
{
    using enum ScriptError;
    switch (err)
    {
    case NONE:
        return "None";
    // Engine errors
    case FILE_NOT_FOUND:
        return "Script file not found";
    case FILE_TOO_SMALL:
        return "Script file too small for AMX header";
    case INVALID_HEADER:
        return "Invalid or corrupted AMX header";
    case EXCEEDS_MAX_MEMORY:
        return "Script memory exceeds MAX_MEMORY_USAGE";
    case NOT_LOADED:
        return "No script is currently loaded";
    case NO_SCRIPT_TO_RELOAD:
        return "Cannot reload, no script path recorded";
    case NOT_RESUMABLE:
        return "Script is not in a resumable state";
    case FUNCTION_NOT_FOUND:
        return "Public function not found";
    case VARIABLE_NOT_FOUND:
        return "Public variable not found";
    // VM errors
    case VM_EXIT:
        return "VM: Forced exit";
    case VM_ASSERT:
        return "VM: Assertion failed";
    case VM_STACK_COLLISION:
        return "VM: Stack/heap collision";
    case VM_BOUNDS:
        return "VM: Array index out of bounds";
    case VM_MEM_ACCESS:
        return "VM: Invalid memory access";
    case VM_INVALID_INSTRUCTION:
        return "VM: Invalid instruction";
    case VM_STACK_UNDERFLOW:
        return "VM: Stack underflow";
    case VM_HEAP_UNDERFLOW:
        return "VM: Heap underflow";
    case VM_CALLBACK:
        return "VM: Callback error";
    case VM_NATIVE_FAILED:
        return "VM: Native function failed";
    case VM_DIVIDE_BY_ZERO:
        return "VM: Integer divide by zero";
    case VM_SLEEP:
        return "VM: Sleep mode";
    case VM_INVALID_STATE:
        return "VM: Invalid state";
    case VM_OUT_OF_MEMORY:
        return "VM: Out of memory";
    case VM_BAD_FORMAT:
        return "VM: Unsupported P-code format";
    case VM_VERSION_MISMATCH:
        return "VM: Incompatible P-code version";
    case VM_SYMBOL_NOT_FOUND:
        return "VM: Symbol not found";
    case VM_BAD_INDEX:
        return "VM: Invalid entry point index";
    case VM_DEBUG:
        return "VM: Debugger error";
    case VM_NOT_INITIALIZED:
        return "VM: Not initialized";
    case VM_USER_DATA:
        return "VM: User data table full";
    case VM_INIT_JIT:
        return "VM: JIT init error";
    case VM_PARAMS:
        return "VM: Parameter error";
    case VM_DOMAIN:
        return "VM: Domain error";
    case VM_GENERAL:
        return "VM: General error";
    case VM_OVERLAY:
        return "VM: Overlay error";
    case VM_YIELD:
        return "VM: Script yielded";
    default:
        return "Unknown script error";
    }
}
