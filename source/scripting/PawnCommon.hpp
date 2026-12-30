/**
 * @file PawnCommon.hpp
 * @brief Shared Pawn AMX cell conversions, VM validation, and string helpers
 */

#pragma once

#include <aegis/types.hpp>
#include <amx.h>
#include <bit>
#include <climits>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <etl/char_traits.h>
#include <etl/expected.h>
#include <etl/optional.h>
#include <etl/span.h>
#include <etl/string.h>
#include <etl/string_view.h>
#include <type_traits>

namespace pawn_bindings
{

/**
 * @brief Value types that can cross the Pawn <-> C++ boundary in a single cell.
 *
 * Accepts integral types, enums, and fixed point numbers.
 */
template <typename T>
concept ScriptPrimitive = std::same_as<T, std::remove_cvref_t<T>> && sizeof(T) <= sizeof(cell) &&
                          (std::integral<T> || std::is_enum_v<T> || std::same_as<T, ae::q20_12_t>);

/**
 * @brief Return types accepted at the Pawn <-> C++ boundary (`void` or @ref ScriptPrimitive).
 */
template <typename T>
concept ScriptReturn = std::is_void_v<T> || ScriptPrimitive<T>;

/**
 * @brief Converts a C++ primitive value into a Pawn AMX `cell`.
 *
 * @tparam T A @ref ScriptPrimitive type.
 * @param value Value to encode into a cell.
 * @return Encoded AMX cell value.
 */
template <ScriptPrimitive T> [[nodiscard]] constexpr cell toCell(T value)
{
    if constexpr (std::same_as<T, ae::q20_12_t>)
    {
        return static_cast<cell>(value.raw_value());
    }
    else
    {
        return static_cast<cell>(value);
    }
}

/**
 * @brief Converts a Pawn AMX `cell` back into a C++ primitive value.
 *
 * @tparam T Target @ref ScriptPrimitive type.
 * @param rawCell Raw AMX cell value to decode
 * @return Decoded C++ value.
 */
template <ScriptPrimitive T> [[nodiscard]] constexpr T fromCell(cell rawCell)
{
    if constexpr (std::same_as<T, ae::q20_12_t>)
    {
        return ae::q20_12_t::from_raw_value(static_cast<std::int32_t>(rawCell));
    }
    else
    {
        return static_cast<T>(rawCell);
    }
}

namespace detail
{

/**
* @brief Error codes returned when scanning or reading an AMX string fails.
*/
enum class StringReadError : std::uint8_t
{
    TOO_LONG,     // `out` filled before finding NUL (AMX_ERR_MEMORY)
    UNTERMINATED, // Reached end of `src` without finding NUL (AMX_ERR_MEMACCESS)
};

/**
 * @brief Returns the number of AMX cells required to store a string of @p charLen bytes plus NUL.
 */
[[nodiscard]] constexpr std::size_t stringCellCount(std::size_t charLen, bool packed)
{
    return (packed ? (charLen / sizeof(cell)) : charLen) + 1;
}

/**
 * @brief Check whether a string of @p charLen bytes (plus NUL) fits in @p capacityCells.
 */
[[nodiscard]] constexpr bool stringFitsInCells(std::size_t charLen, std::size_t capacityCells, bool packed)
{
    return (packed ? (charLen / sizeof(cell)) : charLen) < capacityCells;
}

/**
 * @brief Maximum string length (excluding NUL) that fits in @p capacityCells.
 */
[[nodiscard]] constexpr std::size_t maxStringLength(std::size_t capacityCells, bool packed)
{
    return capacityCells > 0 ? (packed ? capacityCells * sizeof(cell) : capacityCells) - 1 : 0;
}

/**
 * @brief Checks that @p amx has a non-null base pointer and consistent memory bounds (`0 <= hea <= stk <= stp`).
 *
 * Retained in the low-level binding layer for `VmUnpacker` pointer bounds validation and standalone `AMX*` callers.
 *
 * @param amx Pointer to the Pawn AMX instance to validate.
 * @return `true` if layout pointers and offsets are valid, `false` otherwise.
 */
[[nodiscard]] constexpr bool hasValidVmLayout(const AMX* amx)
{
    return amx != nullptr && amx->base != nullptr && amx->stp > 0 && amx->hea >= 0 && amx->stk >= amx->hea &&
           amx->stk <= amx->stp;
}

/**
 * @brief Determines whether a non-empty AMX string span uses packed encoding (4 characters per 32-bit cell).
 *
 * @param src Span covering the AMX string cells.
 * @return `true` if @p src is non-empty and its first cell exceeds `UNPACKEDMAX`, `false` otherwise.
 */
[[nodiscard]] constexpr bool isPackedAmxString(etl::span<const cell> src)
{
    return !src.empty() && static_cast<ucell>(src[0]) > static_cast<ucell>(UNPACKEDMAX);
}

/**
 * @brief Computes the character length of a packed or unpacked AMX string excluding its NUL terminator.
 *
 * @param src Bounded span of AMX string cells to inspect.
 * @return Character count up to the NUL terminator, or `etl::nullopt` if @p src is empty or unterminated.
 */
[[nodiscard]] constexpr etl::optional<std::size_t> amxStringLength(etl::span<const cell> src)
{
    if (src.empty())
    {
        return etl::nullopt;
    }

    std::size_t len = 0;

    // Since Packed Strings can have multiple characters per cell, we have to do some weird bit twidling to get the real length fast
    if (isPackedAmxString(src))
    {
        // Scan packed characters from most-significant to least-significant byte until a null terminator is reached.
        constexpr ucell ONES = ~ucell{0} / 255;  // 0x01010101...
        constexpr ucell HIGHS = ONES * 0x80;     // 0x80808080...
        constexpr ucell LOW_BITS = HIGHS - ONES; // 0x7F7F7F7F...

        for (cell cur : src)
        {
            const auto unsignedCur = static_cast<ucell>(cur);
            // Borrow-free byte check: bit 7 of `hasNonZero` is 0 iff the corresponding byte is 0x00.
            const ucell hasNonZero = ((unsignedCur & LOW_BITS) + LOW_BITS) | unsignedCur;
            if (const ucell zeroMask = ~hasNonZero & HIGHS; zeroMask != 0)
            {
                return len + (std::countl_zero(zeroMask) / CHAR_BIT);
            }
            len += sizeof(cell);
        }
    }
    else
    {
        for (cell curCell : src)
        {
            if (curCell == 0)
            {
                return len;
            }
            ++len;
        }
    }

    return etl::nullopt;
}

/**
 * @brief Decoded prefix length and optional error from scanning packed or unpacked AMX string cells.
 */
struct AmxScanResult
{
    std::size_t len = 0;
    etl::optional<StringReadError> error = StringReadError::UNTERMINATED;
};

/**
 * @brief Decodes packed AMX cells (4 characters per 32-bit cell) into @p payload without a trailing NUL.
 */
[[nodiscard]] constexpr AmxScanResult scanPackedAmxString(etl::span<const cell> src, etl::span<char> payload)
{
    constexpr int TOP_BYTE_SHIFT = static_cast<int>(sizeof(cell) - 1) * CHAR_BIT;
    std::size_t len = 0;

    for (cell cur : src)
    {
        for (int shift = TOP_BYTE_SHIFT; shift >= 0; shift -= CHAR_BIT)
        {
            const char chr = static_cast<char>(static_cast<ucell>(cur) >> shift);
            if (chr == '\0')
            {
                return {.len = len, .error = etl::nullopt};
            }
            if (len == payload.size())
            {
                return {.len = len, .error = StringReadError::TOO_LONG};
            }
            payload[len++] = chr;
        }
    }

    return {.len = len, .error = StringReadError::UNTERMINATED};
}

/**
 * @brief Decodes unpacked AMX cells (1 character per cell) into @p payload without a trailing NUL.
 */
[[nodiscard]] constexpr AmxScanResult scanUnpackedAmxString(etl::span<const cell> src, etl::span<char> payload)
{
    std::size_t len = 0;

    for (cell curCell : src)
    {
        if (curCell == 0)
        {
            return {.len = len, .error = etl::nullopt};
        }
        if (len == payload.size())
        {
            return {.len = len, .error = StringReadError::TOO_LONG};
        }
        payload[len++] = static_cast<char>(curCell);
    }

    return {.len = len, .error = StringReadError::UNTERMINATED};
}

/**
 * @brief Decodes a packed or unpacked AMX string from @p src into @p out.
 *
 * Always writes a NUL terminator into @p out when @p out is non-empty, even on failure.
 * When @p outWrittenLen is non-null, writes the decoded character count (or prefix written before
 * failure) so callers do not need to rescan @p out.
 *
 * @param src Bounded span of source AMX cells.
 * @param out Destination character buffer including space for the trailing NUL terminator.
 * @param outWrittenLen Optional receiver for decoded character count (even on error).
 * @return `etl::string_view` covering the decoded text on success, or @ref StringReadError on failure.
 */
[[nodiscard]]
constexpr etl::expected<etl::string_view, StringReadError> scanAmxString(etl::span<const cell> src,
                                                                         etl::span<char> out,
                                                                         std::size_t* outWrittenLen = nullptr)
{
    if (out.empty())
    {
        if (outWrittenLen != nullptr)
        {
            *outWrittenLen = 0;
        }
        return etl::unexpected(StringReadError::TOO_LONG);
    }

    AmxScanResult result{};
    if (!src.empty())
    {
        const etl::span<char> payload{out.data(), out.size() - 1};
        if (isPackedAmxString(src))
        {
            result = scanPackedAmxString(src, payload);
        }
        else
        {
            result = scanUnpackedAmxString(src, payload);
        }
    }

    out[result.len] = '\0';
    if (outWrittenLen != nullptr)
    {
        *outWrittenLen = result.len;
    }
    if (result.error.has_value())
    {
        return etl::unexpected(*result.error);
    }
    return etl::string_view{out.data(), result.len};
}

/**
 * @brief Reads a packed or unpacked AMX string into an `etl::istring`
 *
 * @param src Bounded span of source AMX cells.
 * @param out Destination ETL string resized to the decoded length on success, or cleared on failure.
 * @return Empty expected on success, or @ref StringReadError on overflow or missing NUL terminator.
 */
[[nodiscard]] inline etl::expected<void, StringReadError> readAmxString(etl::span<const cell> src, etl::istring& out)
{
    // We use out as the buffer
    out.uninitialized_resize(out.max_size());

    const auto res = scanAmxString(src, etl::span<char>{out.data(), out.max_size() + 1});

    if (!res)
    {
        // Honestly we might really not need to clear it since there's no really a reason to read out if it errors
        out.clear();
        return etl::unexpected(res.error());
    }

    // Resize it since we know the true size now
    out.resize(res->size());
    return {};
}

/**
 * @brief Reads a bounded AMX string span into a character span.
 *
 * @param src Bounded span of source AMX cells.
 * @param out Destination buffer including NUL terminator room.
 * @param outLen Receives the number of decoded characters written (or partial prefix on failure).
 * @return Empty expected on success, or @ref StringReadError on overflow or missing NUL terminator.
 */
[[nodiscard]] constexpr etl::expected<void, StringReadError> readAmxString(etl::span<const cell> src,
                                                                           etl::span<char> out,
                                                                           std::size_t& outLen)
{
    const auto res = scanAmxString(src, out, &outLen);
    if (!res)
    {
        return etl::unexpected(res.error());
    }

    return {};
}

/**
 * @brief Writes @p str into @p dest in packed or unpacked AMX format only if valid and within capacity.
 *
 * Bails out without modifying @p dest if @p dest is empty, @p str contains embedded `'\0'` bytes,
 * or @p dest lacks capacity for @p str plus NUL.
 *
 * @param dest Destination AMX cell span.
 * @param str Input string view to encode.
 * @param packed `true` to pack 4 characters per cell; `false` for 1 character per cell.
 * @return `true` if @p str was written cleanly, `false` otherwise.
 */
[[nodiscard]] constexpr bool writeAmxString(etl::span<cell> dest, etl::string_view str, bool packed)
{
    if (dest.empty())
    {
        return false;
    }

    // Reject embedded NULs so leading '\0' bytes in packed cells cannot encode dest[0] <= UNPACKEDMAX.
    if (str.find('\0') != etl::string_view::npos)
    {
        return false;
    }

    // If it doesn't fit then bail out immediately
    if (!stringFitsInCells(str.size(), dest.size(), packed))
    {
        return false;
    }

    const std::size_t srcLen = str.size();

    // If it's not a packed string then we can loop through and copy directly otherwise we gotta do some bit-fiddling
    if (packed)
    {
        constexpr std::size_t BYTES_PER_CELL = sizeof(cell);
        const std::size_t writtenCells = stringCellCount(srcLen, true);

        for (std::size_t curCellIdx = 0; curCellIdx < writtenCells; ++curCellIdx)
        {
            // The temp value used that will hold the final value of the current cell
            ucell curCellVal = 0;

            for (std::size_t curByteOffset = 0; curByteOffset < BYTES_PER_CELL; ++curByteOffset)
            {
                const std::size_t charIdx = (curCellIdx * BYTES_PER_CELL) + curByteOffset;

                // Get the current character in the source, if it doesn't exist then we zero it out
                const ucell chr = charIdx < srcLen ? static_cast<unsigned char>(str[charIdx]) : 0U;

                // Bit manipulation to fit the character inside
                curCellVal |= chr << ((BYTES_PER_CELL - 1 - curByteOffset) * CHAR_BIT);
            }
            dest[curCellIdx] = static_cast<cell>(curCellVal);
        }
    }
    else
    {
        // We can't use a memcopy here as there's only a single character per cell which is independent from the normal size of a byte
        // So if it was used we end up trying to write like 4 characters to the same cell or something crazy like that
        for (std::size_t i = 0; i < srcLen; ++i)
        {
            dest[i] = static_cast<unsigned char>(str[i]);
        }
        dest[srcLen] = 0;
    }

    return true;
}

} // namespace detail
} // namespace pawn_bindings
