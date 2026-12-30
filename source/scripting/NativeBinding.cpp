/**
 * @file NativeBinding.cpp
 * @brief Out-of-line VM bounds validation, native argument unpacking, and native registration.
 */

#include "scripting/NativeBinding.hpp"

#include "core/logger.hpp"
#include <cstdint>
#include <utility>

namespace pawn_bindings
{
namespace
{

/// Strong wrapper preventing VM addresses from silently swapping with cell counts.
struct VmAddress
{
    cell value{0};

    explicit constexpr VmAddress(cell addr) : value(addr)
    {
    }
};

/// Strong wrapper preventing minimum required cell counts from swapping with Pawn count parameters.
struct MinCells
{
    std::uint16_t value{0};

    explicit constexpr MinCells(std::uint16_t count) : value(count)
    {
    }
};

/// Validated VM cell region returned by `VmUnpacker::resolveRegion()`.
struct CellRegion
{
    cell* ptr{nullptr};
    std::size_t size{0}; // In Cells
};

/// Validates AMX memory bounds once per native call and unpacks pointer, span, and string arguments.
class VmUnpacker
{
  public:
    /**
     * @brief Initializes the unpacker from @p amx after validating its memory layout.
     * @return `false` after raising `AMX_ERR_MEMACCESS` if the VM layout is invalid.
     */
    bool init(AMX* amxInstance)
    {
        amx = amxInstance;
        if (!detail::hasValidVmLayout(amx))
        {
            return fail(AMX_ERR_MEMACCESS);
        }

        // Check signed-to-unsigned wraparound
        const auto* hdr = reinterpret_cast<const AMX_HEADER*>(amx->base);
        if (amx->data == nullptr && hdr->dat < 0)
        {
            return fail(AMX_ERR_MEMACCESS);
        }

        // Check Alignment
        data = amx->data != nullptr ? amx->data : (amx->base + static_cast<std::size_t>(hdr->dat));
        if ((reinterpret_cast<std::uintptr_t>(data) % alignof(cell)) != 0)
        {
            return fail(AMX_ERR_MEMACCESS);
        }

        stpBytes = static_cast<std::size_t>(amx->stp);
        heaBytes = static_cast<std::size_t>(amx->hea);
        stkBytes = static_cast<std::size_t>(amx->stk);
        return true;
    }

    /**
     * @brief Resolves @p addr and returns the aligned VM region `[stk, stp]` or `[0, hea]` containing it.
     *
     * Stack bounds are checked before heap bounds so the boundary case `offset == hea == stk`
     * resolves against the stack.
     *
     * @return Validated base pointer and remaining cell count, or `{}` after raising `AMX_ERR_MEMACCESS`.
     */
    [[nodiscard]] CellRegion resolveRegion(VmAddress addr) const
    {
        // Check the address is inside the data segment
        const auto baseAddr = reinterpret_cast<std::uintptr_t>(data);
        const auto resolvedAddr = reinterpret_cast<std::uintptr_t>(amx_Address(amx, addr.value));
        if (resolvedAddr < baseAddr)
        {
            (void)fail(AMX_ERR_MEMACCESS);
            return {};
        }

        // Check Alignment
        const auto byteOffset = static_cast<std::size_t>(resolvedAddr - baseAddr);
        if ((byteOffset % sizeof(cell)) != 0)
        {
            (void)fail(AMX_ERR_MEMACCESS);
            return {};
        }

        // Check to see if it's in the VM's stack or heap
        std::size_t regionLimit = 0;
        if (byteOffset >= stkBytes && byteOffset <= stpBytes)
        {
            regionLimit = stpBytes;
        }
        else if (byteOffset <= heaBytes)
        {
            regionLimit = heaBytes;
        }
        else
        {
            (void)fail(AMX_ERR_MEMACCESS);
            return {};
        }

        return {
            .ptr = reinterpret_cast<cell*>(data + byteOffset),
            .size = (regionLimit - byteOffset) / sizeof(cell),
        };
    }

    /**
     * @brief Resolves @p addr and verifies at least @p cellCount cell-aligned cells lie within its VM region.
     * @return Validated pointer into VM data memory, or `nullptr` after raising `AMX_ERR_MEMACCESS`.
     */
    [[nodiscard]] cell* resolveCells(VmAddress addr, std::size_t cellCount) const
    {
        const CellRegion region = resolveRegion(addr);
        if (region.ptr == nullptr)
        {
            return nullptr;
        }

        // Check to see if we have room
        if (cellCount > region.size)
        {
            return failPtr(AMX_ERR_MEMACCESS);
        }

        return region.ptr;
    }

    /**
     * @brief Decodes a packed or unpacked Pawn string at @p addr into @p out.
     *
     * Writes the decoded length (excluding NUL; `0` on failure) to `out.length`.
     * Raises `AMX_ERR_MEMORY` on overflow or `AMX_ERR_MEMACCESS` on bad address or missing NUL.
     */
    bool unpackString(VmAddress addr, detail::DecodedPawnString& out) const
    {
        out.length = 0;

        const CellRegion region = resolveRegion(addr);
        if (region.ptr == nullptr)
        {
            return false;
        }
        if (region.size == 0)
        {
            return fail(AMX_ERR_MEMACCESS);
        }

        const auto res =
            detail::scanAmxString(etl::span<const cell>{region.ptr, region.size}, etl::span<char>{out.buffer});
        if (!res)
        {
            return fail(res.error() == detail::StringReadError::TOO_LONG ? AMX_ERR_MEMORY : AMX_ERR_MEMACCESS);
        }

        out.length = res->size();
        return true;
    }

    /**
     * @brief Validates an (@p addr, @p countParam) pair and populates @p outSlot on success.
     *
     * Enforces `countParam >= minCells.value` (`AMX_ERR_PARAMS`) and VM bounds for `countParam` cells
     * (`AMX_ERR_MEMACCESS`).
     */
    bool unpackCountedCells(VmAddress addr, cell countParam, MinCells minCells, detail::ArgSlot& outSlot) const
    {
        if (std::cmp_less(countParam, minCells.value) || !std::in_range<std::size_t>(countParam))
        {
            return fail(AMX_ERR_PARAMS);
        }

        const auto count = static_cast<std::size_t>(countParam);
        cell* ptr = resolveCells(addr, count);
        if (ptr == nullptr)
        {
            return false;
        }

        outSlot.ptr = ptr;
        outSlot.count = count;
        return true;
    }

  private:
    /// Raises @p err on the VM and returns `false`.
    [[nodiscard]] bool fail(int err) const
    {
        amx_RaiseError(amx, err);
        return false;
    }

    /// Raises @p err on the VM and returns `nullptr`.
    [[nodiscard]] cell* failPtr(int err) const
    {
        amx_RaiseError(amx, err);
        return nullptr;
    }

    AMX* amx{nullptr};
    std::uint8_t* data{nullptr}; ///< Base of AMX data segment (`amx->data`, or `base + hdr->dat`).
    std::size_t stpBytes{0};     ///< Stack top / end of data segment in bytes (`amx->stp`).
    std::size_t heaBytes{0};     ///< Heap high-water mark in bytes (`amx->hea`).
    std::size_t stkBytes{0};     ///< Current stack pointer in bytes (`amx->stk`).
};

} // namespace

bool StringHandle::write(etl::string_view strView, bool packed) const
{
    return detail::writeAmxString(etl::span<cell>{cellData, cellCapacity}, strView, packed);
}

bool StringHandle::read(etl::span<char> out, std::size_t& outLen) const
{
    return detail::readAmxString(etl::span<const cell>{cellData, cellCapacity}, out, outLen).has_value();
}

bool StringHandle::read(etl::istring& out) const
{
    return detail::readAmxString(etl::span<const cell>{cellData, cellCapacity}, out).has_value();
}

std::expected<void, ScriptError> registerNatives(AMX* amx, etl::span<const AMX_NATIVE_INFO> natives)
{
    checkPrecondition(amx != nullptr && amx->base != nullptr, "registerNatives requires an initialized AMX instance");

    // Treat an empty or sentinel-only table as a no-op instead of calling amx_Register(amx, nullptr, 0),
    // which in Pawn checks whether all script natives are already resolved.
    if (natives.empty() || natives.front().name == nullptr)
    {
        return {};
    }

    const bool hasSentinel = natives.back().name == nullptr;
    if (!hasSentinel && !std::in_range<int>(natives.size()))
    {
        return std::unexpected(ScriptError::VM_PARAMS);
    }

    const int count = hasSentinel ? -1 : static_cast<int>(natives.size());
    if (const int err = amx_Register(amx, natives.data(), count); err != AMX_ERR_NONE)
    {
        return std::unexpected(toScriptError(err));
    }
    return {};
}

namespace detail
{

bool checkNativeParams(AMX* amx, const cell params[], std::size_t expectedBytes)
{
    checkPrecondition(amx != nullptr, "Native thunk requires a non-null AMX instance");
    checkPrecondition(params != nullptr, "Native thunk requires a non-null params array");
    if (amx->error != AMX_ERR_NONE)
    {
        return false;
    }
    if (std::cmp_not_equal(params[0], expectedBytes))
    {
        amx_RaiseError(amx, AMX_ERR_PARAMS);
        return false;
    }
    return true;
}

bool unpackNativeArgs(AMX* amx, const cell params[], const UnpackSpec& spec, ArgSlot* slots, DecodedPawnString* strings)
{
    if (!checkNativeParams(amx, params, spec.expectedBytes))
    {
        return false;
    }

    VmUnpacker vmUnpacker;
    if (!vmUnpacker.init(amx))
    {
        return false;
    }

    checkPrecondition(spec.stepCount == 0 || spec.steps != nullptr, "unpackNativeArgs requires non-null unpack steps");

    std::size_t strIdx = 0;
    std::size_t slotIdx = 0;

    for (std::size_t i = 0; i < spec.stepCount; ++i)
    {
        const UnpackStep& step = spec.steps[i];
        switch (step.kind)
        {
        case UnpackArgKind::STRING_VIEW:
            checkPrecondition(strings != nullptr, "unpackNativeArgs requires a non-null strings buffer");
            if (!vmUnpacker.unpackString(VmAddress{params[step.paramOffset]}, strings[strIdx++]))
            {
                return false;
            }
            break;

        case UnpackArgKind::FIXED_CELLS:
        {
            checkPrecondition(slots != nullptr, "unpackNativeArgs requires a non-null slots buffer");
            cell* ptr = vmUnpacker.resolveCells(VmAddress{params[step.paramOffset]}, step.requiredCells);
            if (ptr == nullptr)
            {
                return false;
            }
            slots[slotIdx++].ptr = ptr;
            break;
        }

        case UnpackArgKind::COUNTED_CELLS:
            checkPrecondition(slots != nullptr, "unpackNativeArgs requires a non-null slots buffer");
            if (!vmUnpacker.unpackCountedCells(VmAddress{params[step.paramOffset]},
                                               params[step.paramOffset + 1],
                                               MinCells{step.requiredCells},
                                               slots[slotIdx++]))
            {
                return false;
            }
            break;
        }
    }

    return true;
}

} // namespace detail
} // namespace pawn_bindings
