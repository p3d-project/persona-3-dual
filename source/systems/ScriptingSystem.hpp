/**
 * @file ScriptingSystem.hpp
 * @brief System for loading, managing, and executing Pawn scripts.
 * @author Joey Luu (Nothing)
 */

#pragma once

#include "etl/array.h"
#include "etl/optional.h"
#include "etl/string_view.h"

#include "managers/IOManager.hpp"
#include "scripting/NativeBinding.hpp"
#include "scripting/PublicCall.hpp"
#include "types/ScriptTypes.hpp"
#include <aegis/system.hpp>
#include <amx.h>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>

namespace pawn_bindings::natives::detail
{
struct VmAccess;
} // namespace pawn_bindings::natives::detail

/**
 * @brief System managing the Pawn AMX virtual machine runtime.
 *
 * @details The ScriptingSystem integrates the Pawn scripting language into the Aegis engine.
 * It allocates a static memory buffer (@ref vmMemory) for bytecode execution on the Nintendo DS,
 * supports cooperative multitasking across engine frames via yielding (`AMX_ERR_YIELD`), and provides
 * bidirectional interop for calling public script functions and accessing script variables from C++.
 */
class ScriptingSystem : public ae::System, public ae::Singleton<ScriptingSystem>
{
  public:
    /**
     * @brief Initializes the scripting system.
     */
    void init() final;

    /**
     * @brief Engine per-frame update loop.
     *
     * Resumes script execution if the script is currently running or yielded.
     *
     * @param deltaTime Fixed-point delta time passed from the aegis engine loop.
     */
    void update(ae::q20_12_t deltaTime) final;

    /**
     * @brief Cleans up the VM and resets scripting state upon engine shutdown.
     */
    void shutdown() final;

    /**
     * @brief Loads a compiled AMX script from disk into VM memory.
     *
     * Validates the AMX header magic number, size bounds, and memory requirements
     * against @ref MAX_MEMORY_USAGE. Resets any previously loaded script, copies bytecode
     * into the VM memory buffer, and initializes the AMX instance.
     *
     * @param scriptPath Path to the compiled .amx script file.
     * @return Empty expected on success, or a @ref ScriptError on failure.
     */
    std::expected<void, ScriptError> loadScript(const std::string& scriptPath);

    /**
     * @brief Reloads the currently loaded script from its original file path.
     *
     * @return Empty expected on success, or a @ref ScriptError on failure.
     */
    std::expected<void, ScriptError> reloadScript();

    /**
     * @brief Resets the virtual machine.
     */
    void reset();

    /**
     * @brief Begins execution of the loaded script's main entry point (`AMX_EXEC_MAIN`).
     *
     * @return Empty expected on success, or a @ref ScriptError on failure.
     */
    std::expected<void, ScriptError> runScript();

    /**
     * @brief Resumes execution of a paused or yielded script.
     *
     * @return Empty expected on success, or a @ref ScriptError on failure.
     */
    std::expected<void, ScriptError> resumeScript();

    /**
     * @brief Explicitly stops script execution and sets status to @ref VmStatus::STOPPED.
     * @see ScriptingSystem::resumeScript
     */
    void stopScript();

    /**
     * @brief Pauses execution of a running script, setting status to @ref VmStatus::SLEEPING.
     */
    void pauseScript();

    /**
     * @brief Checks if a script binary on disk can fit into the static VM memory buffer.
     *
     * Inspects the file's AMX header to determine memory requirements without fully loading it.
     *
     * @param scriptPath Path to the script file.
     * @return true if the script can fit within @ref MAX_MEMORY_USAGE, false otherwise.
     */
    [[nodiscard]] bool canScriptFit(const std::string& scriptPath) const;

    /**
     * @brief Checks whether a public function exists in the currently loaded script.
     *
     * @param funcName Name of the exported public function.
     * @return true if the function exists, false otherwise.
     */
    [[nodiscard]] bool hasPublicFunction(const std::string& funcName) const;

    /**
     * @brief Gets a public function if it exists in the currently loaded script.
     *
     * @param funcName Name of the exported public function.
     * @return the named function if it exists or none.
     */
    [[nodiscard]] etl::optional<int> getPublicFunctionIndex(const std::string& funcName);

    /**
     * @brief Runs an exported public function in the loaded script.
     *
     * @note Pushes parameters onto the AMX stack in reverse order per Pawn calling conventions
     * and executes the function.
     *
     * @param funcName Name of the exported public function.
     * @param args Arguments to pass to the function.
     * @return Return the returned value or void on success, or a @ref ScriptError on failure.
     */
    template <pawn_bindings::ScriptReturn Ret = cell, pawn_bindings::ScriptPushArg... Args>
    std::expected<Ret, ScriptError> callPublic(const std::string& funcName, Args&&... args)
    {
        static_assert(!(pawn_bindings::ScriptOutputHandle<Args> || ...));

        // Check if we can even call a function right now
        if (!isLoaded())
        {
            lastError = ScriptError::NOT_LOADED;
            return std::unexpected(lastError);
        }
        if (!isCallable())
        {
            lastError = ScriptError::VM_INVALID_STATE;
            return std::unexpected(lastError);
        }

        // Find the function
        auto optIndex = getPublicFunctionIndex(funcName);
        if (!optIndex)
        {
            return std::unexpected(lastError);
        }

        // Push the parameters
        int index = *optIndex;
        const cell savedStk = amx.stk;
        pawn_bindings::HeapMark mark = pawn_bindings::pushArgs(&amx, std::forward<Args>(args)...);

        // Finally call it
        auto result = execPublicIndex(index);
        if (!result)
        {
            // Restore the stack if there's an error
            amx.stk = savedStk;
            amx.paramcount = 0;
            amx.error = AMX_ERR_NONE;
            return std::unexpected(result.error());
        }

        // Return whatever the public function returns if it exists
        // if we yielded or sleeping, return the current status
        if (isPaused())
        {
            currentHeapMark = std::move(mark);
            return std::unexpected(isSleeping() ? ScriptError::VM_SLEEP : ScriptError::VM_YIELD);
        }

        if constexpr (std::is_void_v<Ret>)
        {
            return {};
        }
        else
        {
            return pawn_bindings::fromCell<Ret>(*result);
        }
    }

    //std::expected<cell, ScriptError> callPublic(const std::string& funcName, etl::span<const cell> params = {});

    /**
    * @brief Checks whether a public variable exists in the currently loaded script.
    *
    * @param varName Name of the exported public variable.
    * @return true if the variable exists, false otherwise.
    */
    [[nodiscard]] bool hasPublicVariable(const std::string& varName) const;

    /**
     * @brief Retrieves the value of a public script variable.
     *
     * @param varName Name of the public variable.
     * @return Cell value of the variable, or a @ref ScriptError on failure.
     */
    std::expected<cell, ScriptError> getPublicVariable(const std::string& varName) const;

    /**
     * @brief Sets the value of a public script variable.
     *
     * @param varName Name of the public variable.
     * @param value Value to write to the variable cell.
     * @return Empty expected on success, or a @ref ScriptError on failure.
     */
    std::expected<void, ScriptError> setPublicVariable(const std::string& varName, cell value);

    /**
    * @brief Retrieves a const pointer to a public variable's cell in VM memory.
    * @warning You should probably use getPublicVariable() or setPublicVariable() unless you know what you are doing.
    *
    * @param varName Name of the public variable.
    * @return Pointer to the variable's cell, or nullptr if not found or not loaded.
    * @see getPublicVariable(), setPublicVariable()
    * @see getPublicVariableAddress(const std::string&)
    */
    [[nodiscard]] const cell* getPublicVariableAddress(const std::string& varName) const;

    /**
    * @brief Retrieves a mutable pointer to a public variable's cell in VM memory.
    * @warning You should probably use getPublicVariable() or setPublicVariable() unless you know what you are doing.
    *
    * @param varName Name of the public variable.
    * @return Pointer to the variable's cell, or nullptr if not found or not loaded.
    * @see getPublicVariable(), setPublicVariable()
    * @see getPublicVariableAddress(const std::string&) const
    */
    cell* getPublicVariableAddress(const std::string& varName);

    /**
     * @brief Gets the current execution status of the virtual machine.
     *
     * @return Current @ref VmStatus.
     */
    [[nodiscard]] VmStatus getStatus() const
    {
        return status;
    }

    /**
     * @brief Gets the filesystem path of the currently loaded script.
     *
     * @return Reference to the script path string.
     */
    [[nodiscard]] const std::string& getCurrentScript() const
    {
        return currentScript;
    }

    /**
     * @brief Checks if a script is currently loaded and initialized.
     *
     * @return true if loaded and ready, false otherwise.
     */
    [[nodiscard]] bool isLoaded() const
    {
        return status != VmStatus::UNINITIALIZED && amx.base != nullptr && status != VmStatus::ERROR;
    }

    /**
     * @brief Checks if the script is currently active (running or yielded).
     *
     * @return true if status is RUNNING or YIELDED, false otherwise.
     */
    [[nodiscard]] bool isRunning() const
    {
        return status == VmStatus::RUNNING || status == VmStatus::YIELDED;
    }

    /**
     * @brief Checks if the script is in a sleeping state.
     *
     * @return true if status is SLEEPING, false otherwise.
     */
    [[nodiscard]] bool isSleeping() const
    {
        return status == VmStatus::SLEEPING;
    }

    /**
     * @brief Checks if the script has completed execution.
     *
     * @return true if status is FINISHED, false otherwise.
     */
    [[nodiscard]] bool isFinished() const
    {
        return status == VmStatus::FINISHED;
    }

    /**
     * @brief Checks if the script can be resumed from its current state.
     *
     * @return true if status is SLEEPING, STOPPED, or YIELDED; false otherwise.
     */
    [[nodiscard]] bool isResumable() const
    {
        return status == VmStatus::SLEEPING || status == VmStatus::STOPPED || status == VmStatus::YIELDED;
    }

    /**
     * @brief Checks if the script has stopped in the middle of the execution
     *
     * @return true if status is SLEEPING or YIELDED; false otherwise.
     */
    [[nodiscard]] bool isPaused() const
    {
        return status == VmStatus::SLEEPING || status == VmStatus::YIELDED;
    }

    /**
     * @brief Checks if the script is ready to run a function
     *
     * @return true if status is it's not currently running but has loaded a script
     */
    [[nodiscard]] bool isCallable() const
    {
        return status == VmStatus::READY || status == VmStatus::FINISHED;
    }

    /**
     * @brief Gets the most recent error recorded by the scripting subsystem.
     *
     * @return Last @ref ScriptError encountered.
     */
    [[nodiscard]] ScriptError getLastError() const
    {
        return lastError;
    }

    /**
     * @brief Gets a human-readable description of the last recorded error.
     *
     * @return String view describing the error.
     */
    [[nodiscard]] etl::string_view getLastErrorString() const
    {
        return toString(lastError);
    }

    /**
     * @brief Gets the total memory footprint configured by the loaded AMX binary.
     *
     * @return Total memory requirement in bytes (`hdr->stp`), or 0 if not loaded.
     */
    [[nodiscard]] size_t getMemoryUsage() const
    {
        if (amx.base == nullptr)
        {
            return 0;
        }
        const auto* hdr = reinterpret_cast<const AMX_HEADER*>(amx.base);

        return static_cast<size_t>(hdr->stp);
    }

    /**
     * @brief Gets the current dynamic heap usage within the VM.
     *
     * @return Heap allocation in bytes (`hea - hlw`), or 0 if not loaded.
     */
    [[nodiscard]] size_t getHeapUsage() const
    {
        if (amx.base == nullptr || amx.hea < amx.hlw)
        {
            return 0;
        }

        return static_cast<size_t>(amx.hea - amx.hlw);
    }

    /**
     * @brief Gets the remaining stack headroom before colliding with the heap.
     *
     * @return Stack headroom in bytes (`stk - hea`), or 0 if not loaded.
     */
    [[nodiscard]] size_t getStackRemaining() const
    {
        if (amx.base == nullptr || amx.stk <= amx.hea)
        {
            return 0;
        }

        return static_cast<size_t>(amx.stk - amx.hea);
    }

    /**
     * @brief Gets the maximum compile-time memory buffer allocated for the VM.
     *
     * @return Maximum memory size in bytes.
     */
    static constexpr size_t getMaxMemory()
    {
        return MAX_MEMORY_USAGE;
    }

    /**
     * @brief Controls whether this system is enabled.
     * @see aegis::System::active
     */
    void setActive(bool isActive)
    {
        active = isActive;
    }

  private:
    friend class Singleton<ScriptingSystem>;
    friend struct pawn_bindings::natives::detail::VmAccess;
    ScriptingSystem() = default;

    /// Maximum memory limit in bytes allocated for VM execution in cells.
    static constexpr size_t MAX_MEMORY_USAGE = 6400 * sizeof(cell);

    VmStatus status = VmStatus::UNINITIALIZED;              ///< Current VM execution status.
    ScriptError lastError = ScriptError::NONE;              ///< Last error recorded by the scripting system.
    std::string currentScript;                              ///< Filesystem path to the currently loaded script.
    etl::optional<pawn_bindings::HeapMark> currentHeapMark; ///< RAII Helper

    AMX amx{}; ///< Underlying Pawn AMX virtual machine instance.
    alignas(cell) inline static etl::array<uint8_t, MAX_MEMORY_USAGE> vmMemory; ///< Static memory buffer for the VM.
    IOManager& io = IOManager::getInstance();                                   ///< Reference to engine I/O manager.

    /**
     * @brief Sets the current VM Status along with active state based on that status
     *
     * @param newStatus The new VM status
     */
    void setStatus(VmStatus newStatus);

    std::expected<cell, ScriptError> execPublicIndex(int funcIndex);

    /**
     * @brief Raises a mapped VM error or pause signal on the active running AMX instance.
     *
     * @param err Script error or control status (`VM_YIELD`, `VM_SLEEP`, etc.) to raise.
     */
    void raiseError(ScriptError err);

    /**
     * @brief Executes AMX bytecode from the specified entry point index.
     *
     * @param execIndex AMX execution index (e.g. AMX_EXEC_MAIN, AMX_EXEC_CONT, or function index).
     * @return Empty expected on success, or a @ref ScriptError on failure.
     */
    std::expected<void, ScriptError> execute(int execIndex);
};
