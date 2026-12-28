/**
 * @file NativeBinding.hpp
 * @brief Compile-time Pawn AMX native thunk generation, argument marshalling, and table registration.
 *
 * Bridges Pawn native calls (`cell(AMX*, const cell*)`) to strongly-typed C++ functions with
 * compile-time signature checks and runtime VM bounds validation.
 *
 * | C++ parameter type                | Pawn signature     | Stack cells | Notes |
 * |-----------------------------------|--------------------|-------------|-------|
 * | `ScriptPrimitive` (`T`)           | `val`              | 1           | Passed by value |
 * | `etl::string_view`                | `const str[]`      | 1           | Decoded to stack buffer; valid during call only |
 * | `CellRef<T>`                      | `&var`             | 1           | Bounds-checked mutable reference |
 * | `CellSpan<T>` / `CellSpan<T, N>`  | `arr[], count` / `arr[N]` | 2 / 1 | Typed bounds-checked span view (`CellRef<T>`/`T` elements) |
 * | `StringHandle`                    | `dest[], maxCells` | 2           | Requires `maxCells >= 1` |
 * | `etl::span<cell / const cell>`    | `arr[], count`     | 2           | Dynamic span; requires `count >= 0` |
 * | `etl::span<cell / const cell, N>` | `arr[N]`           | 1           | Fixed span (`1 <= N <= 65535`) |
 */

#pragma once

#include "core/logger.hpp"
#include "scripting/PawnCommon.hpp"
#include <amx.h>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <etl/array.h>
#include <etl/span.h>
#include <etl/string.h>
#include <etl/string_view.h>
#include <expected>
#include <iterator>
#include <limits>
#include <ranges>
#include <type_traits>
#include <utility>

namespace pawn_bindings
{

/**
 * @brief Stack scratch buffer capacity (bytes, including NUL) per `etl::string_view` argument.
 *
 * Strings exceeding `kDefaultStackStringSize - 1` bytes fail unpacking with `AMX_ERR_MEMORY`.
 */
inline constexpr std::size_t kDefaultStackStringSize = 128;
static_assert(kDefaultStackStringSize > 0, "kDefaultStackStringSize must be greater than zero");

namespace detail
{
template <typename T> struct ArgMarshaler;
struct CellRefAccess;
} // namespace detail

/**
 * @brief Bounds-checked proxy for a Pawn by-reference scalar parameter (`&var`, 1 stack cell).
 *
 * Copies share the underlying VM cell address. Handle-to-handle copy assignment is deleted to
 * prevent ambiguity between rebinding and value writes; use `dst = src.get()` to copy values.
 *
 * @warning Valid only for the duration of the native call.
 */
template <ScriptPrimitive T> class CellRef
{
  public:
    using value_type = T;

    /**
     * @brief Constructs a handle wrapping a validated VM cell pointer (must be non-null).
     * @param ptr Bounds-checked pointer into AMX VM memory.
     */
    constexpr explicit CellRef(cell* ptr) : ptr_(ptr)
    {
        checkPrecondition(ptr_ != nullptr, "CellRef requires a non-null VM cell pointer");
    }

    /// Copies the handle reference (does not copy the underlying VM cell value).
    constexpr CellRef(const CellRef&) = default;

    /// Reads and decodes the referenced VM cell.
    [[nodiscard]] constexpr T get() const
    {
        return fromCell<T>(*ptr_);
    }

    /**
     * @brief Encodes and writes @p value into the referenced VM cell.
     * @param value New scalar value to store.
     */
    constexpr void set(T value) const
    {
        *ptr_ = toCell(value);
    }

    /// Implicit read conversion equivalent to get().
    [[nodiscard]] constexpr operator T() const
    {
        return get();
    }

    /**
     * @brief Writes @p value into the referenced VM cell.
     * @param value New scalar value to store.
     * @return `*this`.
     */
    constexpr const CellRef& operator=(T value) const
    {
        set(value);
        return *this;
    }

    /// Deleted to avoid rebinding vs. value-copy ambiguity; assign via `.get()`.
    const CellRef& operator=(const CellRef&) const = delete;

    template <ScriptPrimitive U> const CellRef& operator=(const CellRef<U>&) const = delete;

  private:
    friend struct detail::CellRefAccess;

    struct ValidatedTag
    {
    };

    constexpr CellRef(ValidatedTag, cell* ptr) : ptr_(ptr)
    {
    }

    cell* ptr_;
};

namespace detail
{
/** @brief Internal factory for constructing @ref CellRef from pre-validated VM pointers. */
struct CellRefAccess
{
    /** @brief Constructs a @ref CellRef from a VM cell pointer already verified non-null and in bounds. */
    template <ScriptPrimitive U> [[nodiscard]] static constexpr CellRef<U> make(cell* ptr)
    {
        return CellRef<U>{typename CellRef<U>::ValidatedTag{}, ptr};
    }
};
} // namespace detail

/**
 * @brief Bounds-checked typed view over a Pawn cell span (`T` values encoded in `cell` numbers of slots).
 *
 * Wraps `etl::span<cell_type, Extent>` without `reinterpret_cast`, decoding and encoding elements on
 * demand via fromCell() / toCell(). Mutable spans yield @ref CellRef proxies; `const` spans yield
 * decoded values directly.
 *
 * @tparam T Element value type (optionally `const`-qualified; unqualified type must satisfy @ref ScriptPrimitive).
 * @tparam Extent Fixed cell count in `[1, 65535]`, or `etl::dynamic_extent`.
 * @warning Valid only for the duration of the native call.
 */
template <typename T, std::size_t Extent = etl::dynamic_extent>
    requires ScriptPrimitive<std::remove_const_t<T>> &&
             (Extent == etl::dynamic_extent || (Extent > 0 && Extent <= std::numeric_limits<std::uint16_t>::max()))
class CellSpan
{
  public:
    using value_type = std::remove_const_t<T>;
    using element_type = T;
    using cell_type = std::conditional_t<std::is_const_v<T>, const cell, cell>;
    using reference = std::conditional_t<std::is_const_v<T>, value_type, CellRef<value_type>>;
    static constexpr std::size_t extent = Extent;

    /// Random-access proxy iterator yielding @ref value_type (`const`) or @ref CellRef<value_type> (mutable).
    class Iterator
    {
      public:
        using iterator_concept = std::random_access_iterator_tag;
        using iterator_category = std::input_iterator_tag;
        using difference_type = std::ptrdiff_t;
        using value_type = CellSpan::value_type;

        constexpr Iterator() = default;

        constexpr explicit Iterator(cell_type* ptr) : ptr_(ptr)
        {
        }

        [[nodiscard]] constexpr reference operator*() const
        {
            if constexpr (std::is_const_v<T>)
            {
                return fromCell<value_type>(*ptr_);
            }
            else
            {
                return detail::CellRefAccess::make<value_type>(ptr_);
            }
        }

        [[nodiscard]] constexpr reference operator[](difference_type n) const
        {
            return *(*this + n);
        }

        constexpr Iterator& operator++()
        {
            ++ptr_;
            return *this;
        }

        constexpr Iterator operator++(int)
        {
            auto tmp = *this;
            ++ptr_;
            return tmp;
        }

        constexpr Iterator& operator--()
        {
            --ptr_;
            return *this;
        }

        constexpr Iterator operator--(int)
        {
            auto tmp = *this;
            --ptr_;
            return tmp;
        }

        constexpr Iterator& operator+=(difference_type n)
        {
            ptr_ += n;
            return *this;
        }

        constexpr Iterator& operator-=(difference_type n)
        {
            ptr_ -= n;
            return *this;
        }

        [[nodiscard]] friend constexpr Iterator operator+(Iterator iter, difference_type n)
        {
            return iter += n;
        }

        [[nodiscard]] friend constexpr Iterator operator+(difference_type n, Iterator iter)
        {
            return iter += n;
        }

        [[nodiscard]] friend constexpr Iterator operator-(Iterator iter, difference_type n)
        {
            return iter -= n;
        }

        [[nodiscard]] friend constexpr difference_type operator-(Iterator lhs, Iterator rhs)
        {
            return lhs.ptr_ - rhs.ptr_;
        }

        friend constexpr bool operator==(const Iterator&, const Iterator&) = default;
        friend constexpr auto operator<=>(const Iterator&, const Iterator&) = default;

        [[nodiscard]] friend constexpr value_type iter_move(const Iterator& it)
        {
            return fromCell<value_type>(*it.ptr_);
        }

        friend constexpr void iter_swap(const Iterator& lhs, const Iterator& rhs)
            requires(!std::is_const_v<T>)
        {
            std::ranges::swap(*lhs.ptr_, *rhs.ptr_);
        }

      private:
        cell_type* ptr_{nullptr};
    };

    /// Constructs an empty dynamic span (`Extent == etl::dynamic_extent` only).
    constexpr CellSpan()
        requires(Extent == etl::dynamic_extent)
    = default;

    /// Wraps an already validated cell span.
    constexpr explicit CellSpan(etl::span<cell_type, Extent> raw) : raw_(raw)
    {
    }

    /// Allows implicit `const`-qualification and fixed-to-dynamic extent conversion.
    template <typename U, std::size_t OtherExtent>
        requires((!std::same_as<U, T> || OtherExtent != Extent) && std::same_as<std::remove_const_t<U>, value_type> &&
                 (!std::is_const_v<U> || std::is_const_v<T>) &&
                 (Extent == etl::dynamic_extent || OtherExtent == Extent))
    constexpr CellSpan(const CellSpan<U, OtherExtent>& other) : raw_(other.raw())
    {
    }

    /// Number of elements in the span.
    [[nodiscard]] constexpr std::size_t size() const
    {
        return raw_.size();
    }

    /// True if the span contains no elements.
    [[nodiscard]] constexpr bool empty() const
    {
        return raw_.empty();
    }

    /// Returns the underlying validated `etl::span` of raw AMX cells.
    [[nodiscard]] constexpr etl::span<cell_type, Extent> raw() const
    {
        return raw_;
    }

    /// Returns a dynamic subspan of the first @p count elements (terminates via `LogSeverity::FATAL` if out of range).
    [[nodiscard]] constexpr CellSpan<T> first(std::size_t count) const
    {
        checkPrecondition(count <= raw_.size(), "CellSpan::first count out of range");
        return CellSpan<T>{raw_.first(count)};
    }

    /// Returns a dynamic subspan of the last @p count elements (terminates via `LogSeverity::FATAL` if out of range).
    [[nodiscard]] constexpr CellSpan<T> last(std::size_t count) const
    {
        checkPrecondition(count <= raw_.size(), "CellSpan::last count out of range");
        return CellSpan<T>{raw_.last(count)};
    }

    /// Returns a dynamic subspan `[offset, offset + count)` (terminates via `LogSeverity::FATAL` if out of range).
    [[nodiscard]] constexpr CellSpan<T> subspan(std::size_t offset, std::size_t count = etl::dynamic_extent) const
    {
        checkPrecondition(offset <= raw_.size(), "CellSpan::subspan offset out of range");
        checkPrecondition(count == etl::dynamic_extent || count <= raw_.size() - offset,
                          "CellSpan::subspan count out of range");
        return CellSpan<T>{raw_.subspan(offset, count)};
    }

    /// Decodes element at @p idx via fromCell() (terminates via `LogSeverity::FATAL` if out of range).
    [[nodiscard]] constexpr value_type get(std::size_t idx) const
    {
        checkPrecondition(idx < raw_.size(), "CellSpan::get index out of range");
        return fromCell<value_type>(raw_[idx]);
    }

    /// Encodes and stores @p value at @p idx via toCell() (terminates via `LogSeverity::FATAL` if out of range).
    constexpr void set(std::size_t idx, value_type value) const
        requires(!std::is_const_v<T>)
    {
        checkPrecondition(idx < raw_.size(), "CellSpan::set index out of range");
        raw_[idx] = toCell(value);
    }

    /// Bounds-checked element access returning @ref value_type (`const`) or @ref CellRef<value_type> (mutable).
    [[nodiscard]] constexpr reference operator[](std::size_t idx) const
    {
        checkPrecondition(idx < raw_.size(), "CellSpan index out of range");
        if constexpr (std::is_const_v<T>)
        {
            return fromCell<value_type>(raw_[idx]);
        }
        else
        {
            return detail::CellRefAccess::make<value_type>(&raw_[idx]);
        }
    }

    [[nodiscard]] constexpr Iterator begin() const
    {
        return Iterator{raw_.data()};
    }

    [[nodiscard]] constexpr Iterator end() const
    {
        return Iterator{raw_.data() + raw_.size()};
    }

  private:
    etl::span<cell_type, Extent> raw_{};
};

/**
 * @brief Bounds-checked handle to a mutable Pawn string buffer (`dest[], maxCells`, 2 stack cells).
 *
 * Unpacking guarantees `maxCells >= 1` and that `[data, data + capacity)` lies within valid VM memory.
 *
 * @warning Valid only for the duration of the native call.
 */
class StringHandle
{
  public:
    /// Constructs a null/empty string handle.
    constexpr StringHandle() = default;

    /**
     * @brief Constructs a handle over a VM string buffer, normalizing null/zero inputs to an empty handle.
     * @param data Pointer to the first AMX cell of the buffer.
     * @param capacityCells Total buffer capacity in AMX cells.
     */
    constexpr StringHandle(cell* data, std::size_t capacityCells)
        : data_(capacityCells > 0 ? data : nullptr), capacity_(data != nullptr ? capacityCells : 0)
    {
    }

    /// True if the handle references a non-empty VM cell buffer.
    [[nodiscard]] constexpr explicit operator bool() const
    {
        return data_ != nullptr;
    }

    /// Total buffer capacity in AMX cells (including the NUL terminator).
    [[nodiscard]] constexpr std::size_t capacityCells() const
    {
        return capacity_;
    }

    /// Maximum character count (excluding NUL) that fits when encoded unpacked.
    [[nodiscard]] constexpr std::size_t maxUnpackedLength() const
    {
        return detail::maxStringLength(capacity_, false);
    }

    /// Maximum character count (excluding NUL) that fits when encoded packed.
    [[nodiscard]] constexpr std::size_t maxPackedLength() const
    {
        return detail::maxStringLength(capacity_, true);
    }

    /**
     * @brief Writes @p str_view into the VM buffer atomically (no partial writes on overflow).
     * @param str_view Text to encode.
     * @param packed `true` for packed Pawn encoding, `false` for unpacked cells.
     * @return `false` without modifying the buffer if @p str_view does not fit.
     */
    [[nodiscard]] bool write(etl::string_view str_view, bool packed = false) const;

    /// Sets the VM string to empty by writing a NUL cell at index 0 (no-op if empty/null).
    constexpr void clear() const
    {
        if (data_ != nullptr)
        {
            data_[0] = 0;
        }
    }

    /**
     * @brief Decodes the VM string (packed or unpacked) into @p out.
     *
     * Always NUL-terminates @p out when non-empty.
     *
     * @param out Destination character buffer.
     * @param outLen Receives decoded length (or partial prefix length on failure).
     * @return `true` if a complete NUL-terminated string fit in @p out.
     */
    [[nodiscard]] bool read(etl::span<char> out, std::size_t& outLen) const;

    /**
     * @brief Decodes the VM string (packed or unpacked) into @p out.
     * @param out Destination ETL string; cleared on failure.
     * @return `true` on success, `false` on overflow or missing NUL.
     */
    [[nodiscard]] bool read(etl::istring& out) const;

  private:
    cell* data_{nullptr};
    std::size_t capacity_{0};
};

/// @cond INTERNAL
namespace detail
{

/**
 * @brief Stack scratch storage for one decoded `etl::string_view` parameter.
 *
 * Intentionally left uninitialized to avoid zeroing @ref kDefaultStackStringSize
 * bytes before unpackNativeArgs() populates them.
 */
struct DecodedPawnString
{
    etl::array<char, kDefaultStackStringSize> buffer; ///< Decoded bytes (NUL-terminated on success).
    std::size_t length;                               ///< Decoded length excluding the NUL terminator.

    DecodedPawnString() = default;
};

/**
 * @brief Scratch output slot holding a validated VM memory reference or buffer.
 *
 * Populated by unpackNativeArgs() for @ref CellRef, @ref StringHandle, `etl::span`, and
 * @ref CellSpan parameters (`etl::string_view` uses @ref DecodedPawnString instead).
 * Intentionally uninitialized (`= default`) to avoid zero-filling stack frames before use.
 */
struct ArgSlot
{
    cell* ptr;         ///< Bounds-checked pointer into AMX data memory.
    std::size_t count; ///< Validated cell count (populated only for @ref UnpackArgKind::CountedCells).

    ArgSlot() = default;
};

/// Runtime validation mode for an @ref UnpackStep, defining how `requiredCells` is interpreted.
enum class UnpackArgKind : std::uint8_t
{
    StringView, ///< Decode VM string into `DecodedPawnString`; `requiredCells` is unused (`0`).
    FixedCells, ///< Resolve exact cell count (`1` for `CellRef`, `Extent` for fixed span).
    CountedCells, ///< Resolve `(addr, count)` pair with `count >= requiredCells` (`1` for `StringHandle`, `0` for dynamic span).
};

/**
 * @brief Compact descriptor for one unpacking a single parameter at runtime.
 *
 * Stored in @ref kSharedSteps so distinct signatures with identical unpacking layouts share `.rodata`.
 */
struct UnpackStep
{
    UnpackArgKind kind{UnpackArgKind::FixedCells}; ///< Validation and decoding mode.
    std::uint8_t paramOffset{0};                   ///< 1-based index into `params[]` (`params[0]` is byte count).
    std::uint16_t requiredCells{0};                ///< Exact or minimum cell count per @ref kind.
};

/// Static unpacking specification passed from generated thunks to unpackNativeArgs().
struct UnpackSpec
{
    const UnpackStep* steps{nullptr}; ///< Pointer to @ref stepCount steps in parameter order.
    std::uint16_t expectedBytes{0};   ///< Expected `params[0]` value (`total_pawn_cells * sizeof(cell)`).
    std::uint8_t stepCount{0};        ///< Number of entries in @ref steps.
};

/// Compile-time locator mapping a C++ parameter to its raw `params` offset or unpacked scratch index.
struct ArgSource
{
    std::uint8_t paramOffset{0}; ///< 1-based index into `params[]`.
    std::uint8_t index{0};       ///< Index into `UnpackContext::strings` or `UnpackContext::slots`.
};

/// Non-owning bundle of parameters that is passed to `ArgMarshaler::load()`.
struct UnpackContext
{
    const cell* params{nullptr};               ///< Raw AMX parameter array (`params[0]` = total argument bytes).
    const ArgSlot* slots{nullptr};             ///< Validated pointer/span slots (null when `slot_count == 0`).
    const DecodedPawnString* strings{nullptr}; ///< Decoded string buffers (null when `string_count == 0`).
};

/**
 * @brief Verifies @p amx has no prior error and `params[0] == expectedBytes`; raises `AMX_ERR_PARAMS` on mismatch.
 *
 * Terminates via `LogSeverity::FATAL` if @p amx or @p params is null.
 */
[[nodiscard]] bool checkNativeParams(AMX* amx, const cell params[], std::size_t expectedBytes);

/**
 * @brief Runs checkNativeParams(), validates VM layout, and executes @p spec steps into @p slots and @p strings.
 *
 * Terminates via `LogSeverity::FATAL` if required C++ descriptors or scratch arrays are null; raises
 * `AMX_ERR_PARAMS`, `AMX_ERR_MEMACCESS`, or `AMX_ERR_MEMORY` on Pawn runtime/bytecode faults.
 */
[[nodiscard]] bool unpackNativeArgs(
    AMX* amx, const cell params[], const UnpackSpec& spec, ArgSlot* slots, DecodedPawnString* strings);

/**
 * @brief Compile-time marshalling trait mapping a C++ parameter type @p T to AMX stack cells.
 *
 * Supported specializations define:
 * - `is_supported`: enables @ref ScriptArg.
 * - `kPawnCells`: AMX stack cells consumed (`1` or `2`).
 * - `kNeedsUnpack` / `kIsString`: whether runtime validation and/or string scratch storage is needed.
 * - `unpackStep(paramOffset)`: builds the @ref UnpackStep (required when `kNeedsUnpack` is `true`).
 * - `load(ctx, source)`: materializes @p T from raw `params` or unpacked scratch storage.
 */
template <typename T> struct ArgMarshaler
{
    static constexpr bool is_supported = false;
    static constexpr std::size_t kPawnCells = 0;
    static constexpr bool kNeedsUnpack = false;
    static constexpr bool kIsString = false;
};

/// Marshals by-value scalar primitives directly from `params[paramOffset]` (1 cell, no runtime unpacking).
template <ScriptPrimitive T> struct ArgMarshaler<T>
{
    static constexpr bool is_supported = true;
    static constexpr std::size_t kPawnCells = 1;
    static constexpr bool kNeedsUnpack = false;
    static constexpr bool kIsString = false;

    static constexpr T load(const UnpackContext& ctx, ArgSource source)
    {
        return fromCell<T>(ctx.params[source.paramOffset]);
    }
};

/// Marshals read-only Pawn strings by decoding into a stack `DecodedPawnString` (1 cell).
template <> struct ArgMarshaler<etl::string_view>
{
    static constexpr bool is_supported = true;
    static constexpr std::size_t kPawnCells = 1;
    static constexpr bool kNeedsUnpack = true;
    static constexpr bool kIsString = true;

    static constexpr UnpackStep unpackStep(std::uint8_t paramOffset)
    {
        return {.kind = UnpackArgKind::StringView, .paramOffset = paramOffset, .requiredCells = 0};
    }

    static etl::string_view load(const UnpackContext& ctx, ArgSource source)
    {
        const DecodedPawnString& str = ctx.strings[source.index];
        return {str.buffer.data(), str.length};
    }
};

/// Marshals by-reference scalar parameters via a 1-cell bounds-checked `ArgSlot` (1 cell).
template <ScriptPrimitive T> struct ArgMarshaler<CellRef<T>>
{
    static constexpr bool is_supported = true;
    static constexpr std::size_t kPawnCells = 1;
    static constexpr bool kNeedsUnpack = true;
    static constexpr bool kIsString = false;

    static constexpr UnpackStep unpackStep(std::uint8_t paramOffset)
    {
        return {.kind = UnpackArgKind::FixedCells, .paramOffset = paramOffset, .requiredCells = 1};
    }

    static CellRef<T> load(const UnpackContext& ctx, ArgSource source)
    {
        return CellRefAccess::make<T>(ctx.slots[source.index].ptr);
    }
};

/// Marshals `(dest[], maxCells)` mutable string buffers requiring `maxCells >= 1` (2 cells).
template <> struct ArgMarshaler<StringHandle>
{
    static constexpr bool is_supported = true;
    static constexpr std::size_t kPawnCells = 2;
    static constexpr bool kNeedsUnpack = true;
    static constexpr bool kIsString = false;

    static constexpr UnpackStep unpackStep(std::uint8_t paramOffset)
    {
        return {.kind = UnpackArgKind::CountedCells, .paramOffset = paramOffset, .requiredCells = 1};
    }

    static StringHandle load(const UnpackContext& ctx, ArgSource source)
    {
        const ArgSlot& slot = ctx.slots[source.index];
        return {slot.ptr, slot.count};
    }
};

/// Constrains bound spans to `cell`/`const cell` with dynamic extent or fixed extent in `[1, 65535]` (fits `UnpackStep::requiredCells`).
template <typename Elem, std::size_t Extent>
concept ScriptSpanParams =
    std::same_as<std::remove_const_t<Elem>, cell> &&
    (Extent == etl::dynamic_extent || (Extent > 0 && Extent <= std::numeric_limits<std::uint16_t>::max()));

/// Marshals dynamic `(arr[], count)` spans (`count >= 0`, 2 cells) and fixed `arr[N]` spans (1 cell).
template <typename Elem, std::size_t Extent>
    requires ScriptSpanParams<Elem, Extent>
struct ArgMarshaler<etl::span<Elem, Extent>>
{
    using SpanT = etl::span<Elem, Extent>;

    static constexpr bool is_supported = true;
    static constexpr bool is_dynamic = (Extent == etl::dynamic_extent);
    static constexpr std::size_t kPawnCells = is_dynamic ? 2U : 1U;
    static constexpr bool kNeedsUnpack = true;
    static constexpr bool kIsString = false;

    static constexpr UnpackStep unpackStep(std::uint8_t paramOffset)
    {
        if constexpr (is_dynamic)
        {
            return {.kind = UnpackArgKind::CountedCells, .paramOffset = paramOffset, .requiredCells = 0};
        }
        else
        {
            return {
                .kind = UnpackArgKind::FixedCells,
                .paramOffset = paramOffset,
                .requiredCells = static_cast<std::uint16_t>(Extent),
            };
        }
    }

    static SpanT load(const UnpackContext& ctx, ArgSource source)
    {
        if constexpr (is_dynamic)
        {
            const ArgSlot& slot = ctx.slots[source.index];
            return SpanT{slot.ptr, slot.count};
        }
        else
        {
            return SpanT{ctx.slots[source.index].ptr, Extent};
        }
    }
};

/// Marshals typed @ref CellSpan views by delegating directly to the underlying `etl::span` marshaler.
template <typename T, std::size_t Extent>
    requires ScriptPrimitive<std::remove_const_t<T>> &&
             (Extent == etl::dynamic_extent || (Extent > 0 && Extent <= std::numeric_limits<std::uint16_t>::max()))

struct ArgMarshaler<CellSpan<T, Extent>>
{
    using SpanT = CellSpan<T, Extent>;
    using RawMarshaler = ArgMarshaler<etl::span<typename SpanT::cell_type, Extent>>;

    static constexpr bool is_supported = true;
    static constexpr std::size_t kPawnCells = RawMarshaler::kPawnCells;
    static constexpr bool kNeedsUnpack = true;
    static constexpr bool kIsString = false;

    static constexpr UnpackStep unpackStep(std::uint8_t paramOffset)
    {
        return RawMarshaler::unpackStep(paramOffset);
    }

    static SpanT load(const UnpackContext& ctx, ArgSource source)
    {
        return SpanT{RawMarshaler::load(ctx, source)};
    }
};

} // namespace detail
/// @endcond

/// Parameter types accepted in bound native signatures (after optional leading `AMX*`).
template <typename T>
concept ScriptArg = detail::ArgMarshaler<T>::is_supported;

/// Return types accepted in bound native signatures (`void` returns `0` to Pawn).
template <typename T>
concept ScriptReturn = std::is_void_v<T> || ScriptPrimitive<T>;

/// @cond INTERNAL
namespace detail
{

/// Compile-time marshalling plan pairing per-parameter load locators with runtime unpack steps.
template <std::size_t Arity, std::size_t UnpackCount> struct NativeCallPlan
{
    std::array<ArgSource, Arity> sources{};      ///< One locator per C++ parameter after `AMX*`.
    std::array<UnpackStep, UnpackCount> steps{}; ///< Ordered runtime validation steps for unpacked parameters.
};

/**
 * @brief Deduplicated `.rodata` step array keyed by step values.
 *
 * Parameterizing on the `std::array` NTTP lets the compiler/linker merge identical step tables
 * across distinct native signatures into a single COMDAT symbol.
 */
template <auto Steps> inline constexpr auto kSharedSteps = Steps;

/// Static @ref UnpackSpec referencing @ref kSharedSteps with the signature's expected parameter byte count.
template <auto Steps, std::uint16_t ExpectedBytes>
    requires(Steps.size() > 0 && Steps.size() <= std::numeric_limits<std::uint8_t>::max())
inline constexpr UnpackSpec kUnpackSpec{
    .steps = kSharedSteps<Steps>.data(),
    .expectedBytes = ExpectedBytes,
    .stepCount = static_cast<std::uint8_t>(Steps.size()),
};

/**
 * @brief Computes AMX stack layout, scratch buffer counts, and @ref kPlan for a native's parameters.
 *
 * Parameter offsets start at `params[1]` (`params[0]` holds total argument bytes) and are capped
 * at `255` cells so offsets fit in `uint8_t`.
 */
template <typename... PawnArgTypes> struct SignatureLayout
{
    // Signature Layout Metadata
    static constexpr std::size_t cpp_arity = sizeof...(PawnArgTypes); // Number of Parameters
    static constexpr std::size_t total_pawn_cells =
        (std::size_t{0} + ... + ArgMarshaler<PawnArgTypes>::kPawnCells); // Number of Pawn Cells to pass when called
    static constexpr std::size_t unpack_count =
        (std::size_t{0} + ... +
         std::size_t{
             ArgMarshaler<PawnArgTypes>::kNeedsUnpack}); // Number of Parameters that need to be unpacked before calling
    static constexpr std::size_t string_count =
        (std::size_t{0} + ... +
         std::size_t{ArgMarshaler<PawnArgTypes>::kIsString});              // Number of Strings to pass when called
    static constexpr std::size_t slot_count = unpack_count - string_count; // Number of VM HeapSlots

    // Compile Time Checks
    static constexpr bool valid_pawn_args = (ScriptArg<PawnArgTypes> && ...);
    static constexpr bool valid_param_count = total_pawn_cells <= std::numeric_limits<std::uint8_t>::max();

    /// Builds the compile-time @ref NativeCallPlan assigning 1-based cell offsets and sequential slot/string indices.
    static consteval NativeCallPlan<cpp_arity, unpack_count> makePlan()
    {
        NativeCallPlan<cpp_arity, unpack_count> plan{};
        if constexpr (cpp_arity > 0 && valid_pawn_args && valid_param_count)
        {
            std::size_t cellIdx = 1; // Starts at one, since Arg[0] is the total byte size of the argument list
            std::size_t argIdx = 0;  // Tracks current parameter we are working on
            [[maybe_unused]] std::size_t stepIdx = 0;
            [[maybe_unused]] std::size_t strIdx = 0;
            [[maybe_unused]] std::size_t slotIdx = 0;

            // Actually builds the plan for the current argument
            auto addArg = [&]<typename Arg>()
            {
                using Marshaler = ArgMarshaler<Arg>;
                std::size_t index = 0;

                if constexpr (Marshaler::kNeedsUnpack)
                {
                    plan.steps[stepIdx++] = Marshaler::unpackStep(static_cast<std::uint8_t>(cellIdx));
                    index = Marshaler::kIsString ? strIdx++ : slotIdx++;
                }

                plan.sources[argIdx++] = {
                    .paramOffset = static_cast<std::uint8_t>(cellIdx),
                    .index = static_cast<std::uint8_t>(index),
                };

                cellIdx += Marshaler::kPawnCells;
            };

            // Runs addArg for each Parameter
            (addArg.template operator()<PawnArgTypes>(), ...);
        }
        return plan;
    }

    /// Precomputed call plan evaluated at compile time for @p PawnArgTypes.
    static constexpr NativeCallPlan<cpp_arity, unpack_count> kPlan = makePlan();
};

/**
 * @brief Generates the `AMX_NATIVE_CALL` thunk for `Ret([AMX*,] PawnArgTypes...)`.
 *
 * Primitives-only signatures (`unpack_count == 0`) take a fast path calling checkNativeParams() only;
 * signatures requiring pointers, spans, or strings allocate exact-sized stack scratch arrays and
 * delegate validation to unpackNativeArgs().
 */
template <bool PassAmx, typename Ret, typename... PawnArgTypes>
struct NativeThunkBase : SignatureLayout<PawnArgTypes...>
{
    using Layout = SignatureLayout<PawnArgTypes...>;

    static constexpr bool is_supported = true;
    using ReturnType = Ret;

    /// AMX native entry point that validates arguments, invokes @p Func, and encodes the return value (`0` on error or `void`).
    template <auto Func> static cell AMX_NATIVE_CALL invoke(AMX* amx, const cell params[])
    {
        return invokeImpl<Func>(amx, params, std::index_sequence_for<PawnArgTypes...>{});
    }

  private:
    template <auto Func, std::size_t... Is>
    static cell invokeImpl(AMX* amx, const cell params[], std::index_sequence<Is...>)
    {
        constexpr std::size_t kExpectedBytes = Layout::total_pawn_cells * sizeof(cell);

        auto callTarget = [&](const ArgSlot* slotsPtr, const DecodedPawnString* stringsPtr) -> cell
        {
            [[maybe_unused]] const UnpackContext ctx{.params = params, .slots = slotsPtr, .strings = stringsPtr};
            auto dispatch = [&]() -> Ret
            {
                // We call the function by first loading each parameter into the proper type and then calling it like normal
                if constexpr (PassAmx)
                {
                    return Func(amx, ArgMarshaler<PawnArgTypes>::load(ctx, Layout::kPlan.sources[Is])...);
                }
                else
                {
                    return Func(ArgMarshaler<PawnArgTypes>::load(ctx, Layout::kPlan.sources[Is])...);
                }
            };

            if constexpr (std::is_void_v<Ret>)
            {
                dispatch();
                return 0;
            }
            else
            {
                return toCell(dispatch());
            }
        };

        // If we only have scalar than we can skip all the complicated bits and just call the target directly.
        if constexpr (Layout::unpack_count == 0)
        {
            if (!checkNativeParams(amx, params, kExpectedBytes))
            {
                // We already raised an error in checkNativeParams so we just return anything
                return 0;
            }
            return callTarget(nullptr, nullptr);
        }
        else
        {
            // Else we have to unpack data from Pawn into normal C++ types along with validating everything
            [[maybe_unused]] std::array<DecodedPawnString, Layout::string_count> strings;
            [[maybe_unused]] std::array<ArgSlot, Layout::slot_count> slots;
            ArgSlot* const slotsPtr = Layout::slot_count > 0 ? slots.data() : nullptr;
            DecodedPawnString* const stringsPtr = Layout::string_count > 0 ? strings.data() : nullptr;

            static_assert(kExpectedBytes <= std::numeric_limits<std::uint16_t>::max(),
                          "Expected pawn parameter byte count must fit in UnpackSpec::expectedBytes");
            constexpr auto kExpectedBytesU16 = static_cast<std::uint16_t>(kExpectedBytes);

            if (!unpackNativeArgs(
                    amx, params, kUnpackSpec<Layout::kPlan.steps, kExpectedBytesU16>, slotsPtr, stringsPtr))
            {
                return 0;
            }
            return callTarget(slotsPtr, stringsPtr);
        }
    }
};

template <typename Ret, typename... PawnArgTypes> struct NativeThunk : NativeThunkBase<false, Ret, PawnArgTypes...>
{
};

template <typename Ret, typename... PawnArgTypes>
struct NativeThunk<Ret, AMX*, PawnArgTypes...> : NativeThunkBase<true, Ret, PawnArgTypes...>
{
};

/// Decomposes function pointers into @ref NativeThunk; primary template rejects non-function-pointers in bind().
template <typename T> struct NativeBinder
{
    static constexpr bool is_supported = false;
};

template <typename Ret, typename... Args, bool Noexcept>
struct NativeBinder<Ret (*)(Args...) noexcept(Noexcept)> : NativeThunk<Ret, Args...>
{
};

/**
 * @name Consteval Diagnostic Sentinels
 * Undefined non-`constexpr` functions invoked inside `consteval` validators to abort compilation
 * with the function name as the diagnostic reason.
 * @{
 */
void emptyOrNullNativeName();
void nativeNameTooLong();
void nullNativeFunction();
void duplicateNativeName();
/// @}

/// Compile-time check that @p name is non-null, non-empty, and within `sNAMEMAX` characters.
consteval void validateNativeName(const char* name)
{
    if (name == nullptr || name[0] == '\0')
    {
        emptyOrNullNativeName();
    }
    else if (etl::string_view(name).size() > sNAMEMAX)
    {
        nativeNameTooLong();
    }
}

/// Compile-time check that every entry in @p entries has a valid unique name and non-null callback.
consteval void validateNativeTable(const etl::span<const AMX_NATIVE_INFO>& entries)
{
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        validateNativeName(entries[i].name);
        if (entries[i].func == nullptr)
        {
            nullNativeFunction();
        }

        const etl::string_view name(entries[i].name);
        for (std::size_t j = 0; j < i; ++j)
        {
            if (name == etl::string_view(entries[j].name))
            {
                duplicateNativeName();
            }
        }
    }
}

} // namespace detail
/// @endcond

/**
 * @brief Generates a validated `AMX_NATIVE` thunk for @p Func at compile time.
 *
 * Requirements on @p Func (enforced via `static_assert`):
 * - Non-null free function, static member function, or stateless `+[]` lambda.
 * - Optional leading `AMX*`; remaining parameters satisfy @ref ScriptArg (`<= 255` total cells).
 * - Return type satisfies @ref ScriptReturn.
 *
 * At runtime, the thunk validates argument count and VM bounds before calling @p Func. On failure,
 * it raises `AMX_ERR_PARAMS`, `AMX_ERR_MEMACCESS`, or `AMX_ERR_MEMORY` (without overwriting a
 * pre-existing VM error) and returns `0` without invoking @p Func.
 *
 * @tparam Func Target C++ function pointer.
 * @return Generated `AMX_NATIVE` entry point.
 */
template <auto Func> [[nodiscard]] consteval AMX_NATIVE bind()
{
    using Binder = detail::NativeBinder<decltype(Func)>;

    if constexpr (!Binder::is_supported)
    {
        static_assert(
            Binder::is_supported,
            "pawn_bindings::bind target must be a free function, static member function, or +[] stateless lambda");
        return nullptr;
    }
    else if constexpr (constexpr bool kNonNull = (Func != nullptr),
                       kValidReturn = ScriptReturn<typename Binder::ReturnType>;
                       !(kNonNull && kValidReturn))
    {
        static_assert(kNonNull, "pawn_bindings::bind target must not be null");
        static_assert(kValidReturn,
                      "Bound native return type must be void or a by-value ScriptPrimitive (integral, bool, enum, or "
                      "ae::q20_12_t)");
        return nullptr;
    }
    else if constexpr (constexpr bool kValidArgs = Binder::valid_pawn_args,
                       kValidParamCount = Binder::valid_param_count;
                       !(kValidArgs && kValidParamCount))
    {
        static_assert(kValidArgs,
                      "Bound native parameters (after optional leading AMX*) must be ScriptPrimitive, "
                      "etl::string_view, CellRef<T>, CellSpan<T[, N]>, StringHandle, or etl::span<cell / const cell>");
        static_assert(kValidParamCount, "Bound native exceeds maximum supported Pawn parameter count (255 cells)");
        return nullptr;
    }
    else
    {
        return &Binder::template invoke<Func>;
    }
}

/**
 * @brief Binds @p Func to a Pawn native @p name as an `AMX_NATIVE_INFO` entry.
 *
 * Fails compilation if @p name is null, empty, or longer than `sNAMEMAX`.
 *
 * @tparam Func Function meeting bind() requirements.
 * @param name Exported Pawn native name.
 * @return Initialized `AMX_NATIVE_INFO` descriptor.
 */
template <auto Func> [[nodiscard]] consteval AMX_NATIVE_INFO native(const char* name)
{
    detail::validateNativeName(name);
    return {name, bind<Func>()};
}

/**
 * @brief Builds a sentinel-terminated `AMX_NATIVE_INFO` table at compile time.
 *
 * Fails compilation on duplicate names, invalid names, or null callbacks.
 *
 * @code{.cpp}
 * constexpr auto kNatives = pawn_bindings::makeNativeTable(
 *     pawn_bindings::native<&myNative>("MyNative")
 * );
 * @endcode
 *
 * @tparam Entries Parameter pack of `AMX_NATIVE_INFO` entries.
 * @param entries Entries created via native().
 * @return `std::array<AMX_NATIVE_INFO, sizeof...(Entries) + 1>` ending with `{nullptr, nullptr}`.
 */
template <std::same_as<AMX_NATIVE_INFO>... Entries> [[nodiscard]] consteval auto makeNativeTable(Entries... entries)
{
    constexpr std::size_t numEntries = sizeof...(Entries);
    std::array<AMX_NATIVE_INFO, numEntries + 1> table{
        entries...,
        AMX_NATIVE_INFO{.name = nullptr, .func = nullptr},
    };

    if constexpr (numEntries > 0)
    {
        detail::validateNativeTable(etl::span<const AMX_NATIVE_INFO>{table.data(), numEntries});
    }

    return table;
}

/**
 * @brief Registers @p natives with an initialized @p amx instance via `amx_Register`.
 *
 * Terminates via `LogSeverity::FATAL` if @p amx or `amx->base` is null. Accepts spans with or
 * without a trailing `{nullptr, nullptr}` sentinel; empty or sentinel-only tables succeed as a
 * no-op (avoiding `amx_Register(amx, nullptr, 0)` resolution-check semantics).
 *
 * @param amx Initialized Pawn AMX instance (requires non-null `amx` and `amx->base`).
 * @param natives Native table entries to register.
 * @return Empty on success, `AMX_ERR_PARAMS` if count overflows `int`, or the `amx_Register` error code.
 */
[[nodiscard]] std::expected<void, int> registerNatives(AMX* amx, etl::span<const AMX_NATIVE_INFO> natives);

} // namespace pawn_bindings

/// @cond INTERNAL
namespace std::ranges
{

template <typename T, std::size_t Extent>
inline constexpr bool enable_borrowed_range<pawn_bindings::CellSpan<T, Extent>> = true;

template <typename T, std::size_t Extent> inline constexpr bool enable_view<pawn_bindings::CellSpan<T, Extent>> = true;

} // namespace std::ranges
/// @endcond
