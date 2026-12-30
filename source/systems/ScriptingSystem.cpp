#include "ScriptingSystem.hpp"
#include "amx.h"
#include "etl/optional.h"
#include "scripting/nativeFunctions/NativeFunctions.hpp"
#include "types/ScriptTypes.hpp"
#include <cstring>
#include <expected>
#include <format>
#include <utility>

void ScriptingSystem::init()
{
    reset();
    std::string scriptPath = "fat:/data/scripts/example_event.amx";
    if (auto res = loadScript(scriptPath); res.has_value())
    {
        if (runScript().has_value())
        {
            logMessage(LogSeverity::DEBUG, "Successful loading of Script");
        }
    }
}

std::expected<void, ScriptError> ScriptingSystem::loadScript(const std::string& scriptPath)
{
    FileBuffer buffer = io.openFileBuffer(scriptPath);
    if (buffer.get() == nullptr)
    {
        logMessage(LogSeverity::ERROR, "Pawn: Failed to open script: " + scriptPath);
        lastError = ScriptError::FILE_NOT_FOUND;
        setStatus(VmStatus::ERROR);
        return std::unexpected(lastError);
    }

    if (buffer.length() < sizeof(AMX_HEADER))
    {
        logMessage(LogSeverity::ERROR, "Pawn: Script file too small: " + scriptPath);
        lastError = ScriptError::FILE_TOO_SMALL;
        setStatus(VmStatus::ERROR);
        return std::unexpected(lastError);
    }

    // This should be safe if the buffer is aligned
    // FIXME: Make sure that is true or not
    auto* hdr = reinterpret_cast<AMX_HEADER*>(buffer.get());

    if (hdr->magic != AMX_MAGIC || hdr->stp == 0 || std::cmp_less(hdr->size, sizeof(AMX_HEADER)) ||
        hdr->size >= hdr->stp || static_cast<size_t>(hdr->size) > buffer.length())
    {
        logMessage(LogSeverity::ERROR, "Pawn: Invalid script format in: " + scriptPath);
        lastError = ScriptError::INVALID_HEADER;
        setStatus(VmStatus::ERROR);
        return std::unexpected(lastError);
    }

    if (std::cmp_greater(hdr->stp, MAX_MEMORY_USAGE))
    {
        logMessage(LogSeverity::ERROR,
                   "Pawn: Script requires " + std::to_string(hdr->stp) + " bytes, exceeds MAX_MEMORY_USAGE (" +
                       std::to_string(MAX_MEMORY_USAGE) + "): " + scriptPath);
        lastError = ScriptError::EXCEEDS_MAX_MEMORY;
        setStatus(VmStatus::ERROR);
        return std::unexpected(lastError);
    }

    if (status != VmStatus::UNINITIALIZED)
    {
        reset();
    }

    std::memcpy(vmMemory.data(), buffer.get(), hdr->size);
    int result = amx_Init(&amx, vmMemory.data());

    if (result != AMX_ERR_NONE)
    {
        lastError = toScriptError(result);
        logMessage(LogSeverity::ERROR,
                   std::format("Pawn: amx_Init failed for '{}' with error: {}", scriptPath, toString(lastError)));

        reset();
        setStatus(VmStatus::ERROR);

        return std::unexpected(lastError);
    }

    if (const auto regRes = pawn_bindings::registerNatives(&amx, pawn_bindings::natives::getNativeTable());
        !regRes.has_value())
    {
        lastError = regRes.error();
        logMessage(
            LogSeverity::ERROR,
            std::format("Pawn: registerNatives failed for '{}' with error: {}", scriptPath, toString(lastError)));

        reset();
        setStatus(VmStatus::ERROR);

        return std::unexpected(lastError);
    }

    currentScript = scriptPath;
    setStatus(VmStatus::READY);
    lastError = ScriptError::NONE;

    return {};
}

void ScriptingSystem::reset()
{
    if (status != VmStatus::UNINITIALIZED)
    {
        amx_Cleanup(&amx);
        amx.base = nullptr;
    }

    std::memset(&amx, 0, sizeof(amx));
    vmMemory.fill(0);
    currentScript.clear();

    if (currentHeapMark)
    {
        currentHeapMark->clear();
        currentHeapMark = etl::nullopt;
    }

    setStatus(VmStatus::UNINITIALIZED);
}

// TODO: Take a single argument for running a public function based on name?
// FIXME: We can't get the return value of a Main function if they return anything...?
// How are we gonna do this with our pretty async lifestyle...?
std::expected<void, ScriptError> ScriptingSystem::runScript()
{
    if (!isLoaded())
    {
        lastError = ScriptError::NOT_LOADED;
        return std::unexpected(lastError);
    }

    return ScriptingSystem::execute(AMX_EXEC_MAIN);
}

std::expected<void, ScriptError> ScriptingSystem::execute(int execIndex)
{
    setStatus(VmStatus::RUNNING);

    cell ret = 0;
    const int execErr = amx_Exec(&amx, &ret, execIndex);

    switch (execErr)
    {
    case AMX_ERR_NONE:
        logMessage(LogSeverity::DEBUG, "Pawn: Script execution finished");
        setStatus(VmStatus::FINISHED);
        lastError = ScriptError::NONE;
        currentHeapMark = etl::nullopt;
        return {};
    case AMX_ERR_YIELD:
        setStatus(VmStatus::YIELDED);
        lastError = ScriptError::NONE;
        return {};
    case AMX_ERR_SLEEP:
        setStatus(VmStatus::SLEEPING);
        lastError = ScriptError::NONE;
        return {};
    default:
        lastError = toScriptError(execErr);
        currentHeapMark = etl::nullopt;

        logMessage(LogSeverity::ERROR, std::format("Pawn: amx_Exec failed with error: {0}", toString(lastError)));
        setStatus(VmStatus::ERROR);
        return std::unexpected(lastError);
    }
}

std::expected<void, ScriptError> ScriptingSystem::reloadScript()
{
    if (currentScript.empty())
    {
        logMessage(LogSeverity::WARNING, "Pawn: No script currently loaded to reload");
        lastError = ScriptError::NO_SCRIPT_TO_RELOAD;
        return std::unexpected(lastError);
    }

    std::string scriptCopy = currentScript;
    return loadScript(scriptCopy);
}

void ScriptingSystem::update(ae::q20_12_t /*dt*/)
{
    if (isRunning())
    {
        // resumeScript() logs failures and records lastError / VmStatus::ERROR internally.
        (void)resumeScript();
    }
}

void ScriptingSystem::shutdown()

{
    reset();
}

bool ScriptingSystem::canScriptFit(const std::string& scriptPath) const
{
    AMX_HEADER hdr{};

    // This is safe and won't overflow the stack as readFile only reads the file to the size of AMX_HEADER and no more.
    if (!io.readFile(&hdr, scriptPath))
    {
        return false;
    }

    size_t required = (hdr.magic == AMX_MAGIC) ? static_cast<size_t>(hdr.stp) : 0;

    if (required == 0 || required > MAX_MEMORY_USAGE)
    {
        logMessage(LogSeverity::WARNING,
                   "Script requires " + std::to_string(required) + " bytes, buffer is " +
                       std::to_string(MAX_MEMORY_USAGE));
        return false;
    }

    return true;
}

const cell* ScriptingSystem::getPublicVariableAddress(const std::string& varName) const
{
    if (!isLoaded())
    {
        return nullptr;
    }
    if (varName.empty() || varName.length() > sNAMEMAX)
    {
        return nullptr;
    }

    cell* address = nullptr;
    if (amx_FindPubVar(const_cast<AMX*>(&amx), varName.c_str(), &address) == AMX_ERR_NONE)
    {
        return address;
    }

    return nullptr;
}

cell* ScriptingSystem::getPublicVariableAddress(const std::string& varName)
{
    return const_cast<cell*>(std::as_const(*this).getPublicVariableAddress(varName));
}

bool ScriptingSystem::hasPublicVariable(const std::string& varName) const
{
    return getPublicVariableAddress(varName) != nullptr;
}

std::expected<cell, ScriptError> ScriptingSystem::getPublicVariable(const std::string& varName) const
{
    if (!isLoaded())
    {
        return std::unexpected(ScriptError::NOT_LOADED);
    }

    const cell* address = getPublicVariableAddress(varName);
    if (address == nullptr)
    {
        return std::unexpected(ScriptError::VARIABLE_NOT_FOUND);
    }

    return *address;
}

std::expected<void, ScriptError> ScriptingSystem::setPublicVariable(const std::string& varName, cell value)
{
    if (!isLoaded())
    {
        lastError = ScriptError::NOT_LOADED;
        return std::unexpected(lastError);
    }

    cell* address = getPublicVariableAddress(varName);
    if (address == nullptr)
    {
        lastError = ScriptError::VARIABLE_NOT_FOUND;
        return std::unexpected(lastError);
    }

    *address = value;
    return {};
}

bool ScriptingSystem::hasPublicFunction(const std::string& funcName) const
{
    if (!isLoaded() || funcName.empty() || funcName.length() > sNAMEMAX)
    {
        return false;
    }

    int index = 0;
    return amx_FindPublic(const_cast<AMX*>(&amx), funcName.c_str(), &index) == AMX_ERR_NONE;
}

[[nodiscard]] etl::optional<int> ScriptingSystem::getPublicFunctionIndex(const std::string& funcName)
{
    if (!isLoaded())
    {
        lastError = ScriptError::NOT_LOADED;
        return etl::nullopt;
    }

    if (funcName.empty() || funcName.length() > sNAMEMAX)
    {
        lastError = ScriptError::FUNCTION_NOT_FOUND;
        return etl::nullopt;
    }

    int index = 0;
    auto err = amx_FindPublic(&amx, funcName.c_str(), &index);
    if (err == AMX_ERR_NONE)
    {
        return index;
    }

    lastError = toScriptError(err);
    return etl::nullopt;
}

std::expected<cell, ScriptError> ScriptingSystem::execPublicIndex(int funcIndex)
{
    cell result = 0;
    setStatus(VmStatus::RUNNING);
    switch (const int err = amx_Exec(&amx, &result, funcIndex))
    {
    case AMX_ERR_SLEEP:
        setStatus(VmStatus::SLEEPING);
        break;
    case AMX_ERR_YIELD:
        setStatus(VmStatus::YIELDED);
        break;
    case AMX_ERR_NONE:
        setStatus(VmStatus::FINISHED);
        break;
    default:
        setStatus(VmStatus::ERROR);
        lastError = toScriptError(err);
        return std::unexpected(lastError);
    }

    lastError = ScriptError::NONE;
    return result;
}

std::expected<void, ScriptError> ScriptingSystem::resumeScript()
{
    if (!isResumable())
    {
        logMessage(LogSeverity::WARNING, "Pawn: Cannot resume script from current state");
        lastError = ScriptError::NOT_RESUMABLE;
        return std::unexpected(lastError);
    }

    return ScriptingSystem::execute(AMX_EXEC_CONT);
}
void ScriptingSystem::stopScript()
{
    if (isRunning() || isSleeping())
    {
        setStatus(VmStatus::STOPPED);
    }
}
void ScriptingSystem::pauseScript()
{
    if (isRunning())
    {
        setStatus(VmStatus::SLEEPING);
    }
}

void ScriptingSystem::raiseError(ScriptError err)
{
    const int amxErr = toAmxError(err);
    if (!isLoaded() || status != VmStatus::RUNNING || amx.error != AMX_ERR_NONE || amxErr <= AMX_ERR_NONE)
    {
        return;
    }

    amx_RaiseError(&amx, amxErr);
}

void ScriptingSystem::setStatus(VmStatus newStatus)
{
    status = newStatus;
    switch (status)
    {
        using enum VmStatus;
    case RUNNING:
    case YIELDED:
        setActive(true);
        break;
    case FINISHED:
    case UNINITIALIZED:
    case READY:
    case SLEEPING:
    case STOPPED:
    default:
        setActive(false);
        break;
    }
}
