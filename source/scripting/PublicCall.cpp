/**
 * @file PublicCall.cpp
 * @brief Out-of-line C++ -> Pawn heap allocation and argument pushing helpers.
 */

#include "scripting/PublicCall.hpp"

#include "core/logger.hpp"
#include <algorithm>
#include <cstring>
#include <ranges>
#include <utility>

namespace pawn_bindings
{
namespace
{

/**
 * @brief Verifies stack/heap headroom and reserves @p cellCount cells via `amx_Allot`.
 *
 * Terminates via `LogSeverity::FATAL` if @p cellCount is non-positive or VM heap headroom is exhausted.
 *
 * @param amx Target Pawn AMX instance (with pre-validated VM layout).
 * @param cellCount Number of cells to allot (must be `> 0`).
 * @return Host pointer to the allocated VM heap cells.
 */
cell* allotCells(AMX* amx, std::size_t cellCount)
{
    checkPrecondition(cellCount > 0, "allotCells requires a positive cell count");
    checkPrecondition(amx->stk > amx->hea, "Pawn VM heap exhausted before allotCells");
    const auto stkHeaGap = static_cast<std::size_t>(amx->stk - amx->hea);
    checkPrecondition(cellCount <= stkHeaGap / sizeof(cell),
                      "Pawn VM heap exhausted: requested cells exceed stack/heap headroom");

    cell* allotted = nullptr;
    const int err = amx_Allot(amx, static_cast<int>(cellCount), &allotted);
    checkPrecondition(err == AMX_ERR_NONE, "Pawn VM heap exhausted in amx_Allot");
    return allotted;
}

/**
 * @brief Encodes and pushes a single validated @ref PushValue onto @p amx.
 *
 * Terminates via `LogSeverity::FATAL` on VM heap or stack exhaustion.
 *
 * @param amx Target Pawn AMX instance.
 * @param arg Packed argument descriptor to emit onto stack/heap.
 * @return Host pointer to allotted VM heap cells, or `nullptr` for scalar arguments.
 */
[[nodiscard]] cell* pushSingleArg(AMX* amx, const detail::PushValue& arg)
{
    using detail::PushKind;
    if (arg.kind == PushKind::Scalar)
    {
        const int err = amx_Push(amx, arg.scalar);
        checkPrecondition(err == AMX_ERR_NONE, "Pawn VM stack exhausted in amx_Push");
        return nullptr;
    }

    const auto cellCountForArg = [](const detail::PushValue& item) -> std::size_t
    {
        switch (item.kind)
        {
        case PushKind::ArrayIn:
            return item.arrayIn.count > 0 ? item.arrayIn.count : 1u;
        case PushKind::OutBuf:
            return item.outBuf.count;
        case PushKind::UnpackedString:
        case PushKind::PackedString:
            return detail::stringCellCount(item.stringIn.len, item.kind == PushKind::PackedString);
        case PushKind::Scalar:
            std::unreachable();
        }
        std::unreachable();
    };

    const std::size_t allocCells = cellCountForArg(arg);
    cell* const allotted = allotCells(amx, allocCells);

    switch (arg.kind)
    {
    case PushKind::ArrayIn:
        if (arg.arrayIn.count > 0)
        {
            std::memcpy(allotted, arg.arrayIn.data, arg.arrayIn.count * sizeof(cell));
        }
        else
        {
            *allotted = 0;
        }
        break;

    case PushKind::OutBuf:
        std::fill_n(allotted, arg.outBuf.count, cell{0});
        arg.outBuf.slot->ptr = allotted;
        break;

    case PushKind::UnpackedString:
    case PushKind::PackedString:
    {
        const bool packed = (arg.kind == PushKind::PackedString);
        const etl::string_view str_view(arg.stringIn.len > 0 ? arg.stringIn.data : "", arg.stringIn.len);
        const bool written = detail::writeAmxString(etl::span<cell>{allotted, allocCells}, str_view, packed);
        checkPrecondition(written, "writeAmxString failed into freshly allotted VM cells");
        break;
    }

    case PushKind::Scalar:
        std::unreachable();
    }

    const int err = amx_PushAddress(amx, allotted);
    checkPrecondition(err == AMX_ERR_NONE, "amx_PushAddress failed (VM stack exhausted or invalid address)");
    return allotted;
}

} // namespace

bool HeapString::read(etl::span<char> out, std::size_t& outLen) const
{
    const auto src = valid() ? etl::span<const cell>{slot_.ptr, capacity_} : etl::span<const cell>{};
    return detail::readAmxString(src, out, outLen).has_value();
}

bool HeapString::read(etl::istring& out) const
{
    const auto src = valid() ? etl::span<const cell>{slot_.ptr, capacity_} : etl::span<const cell>{};
    return detail::readAmxString(src, out).has_value();
}

HeapMark::HeapMark(HeapMark&& other) noexcept
    : amx_(std::exchange(other.amx_, nullptr)), mark_(std::exchange(other.mark_, nullptr))
{
}

HeapMark& HeapMark::operator=(HeapMark&& other) noexcept
{
    if (this != &other)
    {
        checkPrecondition(mark_ == nullptr,
                          "Cannot move-assign over an active HeapMark; call release() or clear() first");
        amx_ = std::exchange(other.amx_, nullptr);
        mark_ = std::exchange(other.mark_, nullptr);
    }
    return *this;
}

HeapMark::~HeapMark()
{
    release();
}

void HeapMark::release() noexcept
{
    if (mark_ != nullptr)
    {
        AMX* const amx = std::exchange(amx_, nullptr);
        cell* const mark = std::exchange(mark_, nullptr);
        checkPrecondition(amx != nullptr && amx->base != nullptr, "HeapMark::release requires the active AMX instance");
        amx_Release(amx, mark);
    }
    else
    {
        amx_ = nullptr;
    }
}

namespace detail
{

HeapMark pushPackedArgs(AMX* amx, etl::span<const PushValue> args)
{
    checkPrecondition(detail::hasValidVmLayout(amx), "pushArgs requires an initialized AMX with valid VM layout");

    for (const PushValue& arg : args)
    {
        switch (arg.kind)
        {
        case PushKind::Scalar:
            break;
        case PushKind::OutBuf:
            checkPrecondition(arg.outBuf.count > 0 && arg.outBuf.slot != nullptr,
                              "Heap output handle must have positive capacity before pushing");
            break;
        case PushKind::ArrayIn:
            checkPrecondition(arg.arrayIn.count == 0 || arg.arrayIn.data != nullptr,
                              "Non-empty cell span must have non-null data");
            break;
        case PushKind::UnpackedString:
        case PushKind::PackedString:
        {
            checkPrecondition(arg.stringIn.len == 0 || arg.stringIn.data != nullptr,
                              "Non-empty string argument must have non-null data");
            const etl::string_view strView(arg.stringIn.len > 0 ? arg.stringIn.data : "", arg.stringIn.len);
            checkPrecondition(strView.find('\0') == etl::string_view::npos,
                              "String argument must not contain embedded NUL bytes");
            break;
        }
        }
    }

    HeapMark mark{};

    for (const PushValue& arg : std::views::reverse(args))
    {
        if (cell* const allotted = pushSingleArg(amx, arg); allotted != nullptr && mark.mark_ == nullptr)
        {
            mark.amx_ = amx;
            mark.mark_ = allotted;
        }
    }

    return mark;
}

} // namespace detail
} // namespace pawn_bindings
