/**
 * @file PublicCall.hpp
 * @brief C++ -> Pawn argument marshalling and VM heap allocation helpers
 */

#pragma once

#include "scripting/PawnCommon.hpp"
#include <amx.h>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <etl/char_traits.h>
#include <etl/span.h>
#include <etl/string.h>
#include <etl/string_view.h>
#include <type_traits>
#include <utility>

namespace pawn_bindings
{

class HeapMark;

namespace detail
{
/** @brief Shared 1-pointer move-only slot tracking a C++ output handle's VM heap allocation. */
struct HeapSlot
{
    cell* ptr{nullptr};

    constexpr HeapSlot() = default;
    HeapSlot(const HeapSlot&) = delete;
    HeapSlot& operator=(const HeapSlot&) = delete;

    constexpr HeapSlot(HeapSlot&& other) noexcept : ptr(std::exchange(other.ptr, nullptr))
    {
    }

    constexpr HeapSlot& operator=(HeapSlot&& other) noexcept
    {
        if (this != &other)
        {
            ptr = std::exchange(other.ptr, nullptr);
        }
        return *this;
    }
};

// Forward declarations since we have Circular Dependencies we need to break

struct PushAccess;
struct PushValue;

/**
 * @brief Allocates and pushes argument descriptors onto @p amx in reverse order.
 *
 * Terminates via `LogSeverity::FATAL` if @p amx is invalid, any C++ argument descriptor violates its
 * precondition (`OutBuf` with zero count/null slot, null data on non-empty spans/strings, or embedded
 * `'\0'` bytes in strings), or VM heap/stack headroom is exhausted (`amx_Allot`, `amx_Push`, `amx_PushAddress`).
 *
 * @param amx Initialized Pawn AMX instance with valid VM layout.
 * @param args Packed argument descriptors in Pawn parameter order (pushed last-to-first).
 * @return @ref HeapMark covering allotted heap memory to release after script execution.
 */
[[nodiscard]] HeapMark pushPackedArgs(AMX* amx, etl::span<const PushValue> args);
} // namespace detail

/**
 * @brief A move-only handle to a single-cell from the Pawn VM that is writable by Pawn and read-only from C++.
 *
 * @tparam T A @ref ScriptPrimitive type stored in the allocated cell.
 */
template <ScriptPrimitive T> class HeapValue
{
  public:
    using ValueType = T;

    /** @brief Constructs an unbound output handle with no associated VM allocation. */
    constexpr HeapValue() = default;

    /** @brief Returns `true` after `pushArgs()` binds a VM cell (remains valid while the owning @ref HeapMark is live). */
    [[nodiscard]] constexpr bool valid() const
    {
        return slot.ptr != nullptr;
    }

    /**
     * @brief Reads the current value from VM heap memory if valid, otherwise returns `T{}`.
     * @return Decoded @p T value.
     */
    [[nodiscard]] T get() const
    {
        return valid() ? fromCell<T>(*slot.ptr) : T{};
    }

    /** @brief Explicit conversion returning get(). */
    [[nodiscard]] explicit operator T() const
    {
        return get();
    }

  private:
    friend struct detail::PushAccess;

    detail::HeapSlot slot;
};

/**
 * @brief A move-only handle to an array of cells from the Pawn VM heap that is writable by Pawn and C++.
 */
class HeapArray
{
  public:
    /**
     * @brief Constructs a zero-initialized array handle with capacity @p cellCount.
     * @param cellCount Number of cells to allocate in VM heap (pushing with `<= 0` is fatal).
     */
    constexpr explicit HeapArray(cell cellCount) : count(cellCount > 0 ? static_cast<std::size_t>(cellCount) : 0)
    {
    }

    HeapArray(const HeapArray&) = delete;
    HeapArray& operator=(const HeapArray&) = delete;

    constexpr HeapArray(HeapArray&& other) noexcept : count(std::exchange(other.count, 0)), slot(std::move(other.slot))
    {
    }

    constexpr HeapArray& operator=(HeapArray&& other) noexcept
    {
        if (this != &other)
        {
            count = std::exchange(other.count, 0);
            slot = std::move(other.slot);
        }
        return *this;
    }

    /** @brief Returns `true` after `pushArgs()` binds VM cells (remains valid while the owning @ref HeapMark is live). */
    [[nodiscard]] constexpr bool valid() const
    {
        return slot.ptr != nullptr;
    }

    /** @brief Returns the number of cells in the array. */
    [[nodiscard]] constexpr std::size_t cellCount() const
    {
        return count;
    }

    /** @brief Returns a mutable view over the allocated VM cells, or an empty span if not valid. */
    [[nodiscard]] etl::span<cell> cells() // NOLINT(readability-make-member-function-const)
    {
        return valid() ? etl::span<cell>{slot.ptr, count} : etl::span<cell>{};
    }

    /** @brief Returns a read-only view over the allocated VM cells, or an empty span if not valid. */
    [[nodiscard]] etl::span<const cell> cells() const
    {
        return valid() ? etl::span<const cell>{slot.ptr, count} : etl::span<const cell>{};
    }

  private:
    friend struct detail::PushAccess;

    std::size_t count{0};
    detail::HeapSlot slot;
};

/**
 * @brief A move-only handle to a string buffer from the Pawn VM heap that is writable by Pawn and read-only from C++.
 */
class HeapString
{
  public:
    /**
     * @brief Constructs an empty output string handle with @p capacityCells storage.
     * @param capacityCells Number of AMX cells to allocate on the VM heap (pushing with `<= 0` is fatal).
     */
    constexpr explicit HeapString(cell capacityCells)
        : capacity(capacityCells > 0 ? static_cast<std::size_t>(capacityCells) : 0)
    {
    }

    HeapString(const HeapString&) = delete;
    HeapString& operator=(const HeapString&) = delete;

    constexpr HeapString(HeapString&& other) noexcept
        : capacity(std::exchange(other.capacity, 0)), slot(std::move(other.slot))
    {
    }

    constexpr HeapString& operator=(HeapString&& other) noexcept
    {
        if (this != &other)
        {
            capacity = std::exchange(other.capacity, 0);
            slot = std::move(other.slot);
        }
        return *this;
    }

    /** @brief Returns `true` after `pushArgs()` binds VM cells (remains valid while the owning @ref HeapMark is live). */
    [[nodiscard]] constexpr bool valid() const
    {
        return slot.ptr != nullptr;
    }

    /** @brief Returns the allocated VM capacity in AMX cells. */
    [[nodiscard]] constexpr std::size_t capacityCells() const
    {
        return capacity;
    }

    /** @brief Returns the maximum unpacked string length (excluding NUL) that fits in this buffer. */
    [[nodiscard]] constexpr std::size_t maxUnpackedLength() const
    {
        return detail::maxStringLength(capacity, false);
    }

    /** @brief Returns the maximum packed string length (excluding NUL) that fits in this buffer. */
    [[nodiscard]] constexpr std::size_t maxPackedLength() const
    {
        return detail::maxStringLength(capacity, true);
    }

    /**
     * @brief Reads the VM string buffer into @p out, always NUL-terminating non-empty @p out.
     *
     * @param out Destination character span.
     * @param outLen Receives decoded character length (or partial prefix length on failure).
     * @return `true` if NUL-terminated string fit cleanly in @p out, `false` otherwise.
     */
    [[nodiscard]] bool read(etl::span<char> out, std::size_t& outLen) const;

    /**
     * @brief Reads the VM string buffer into @p out, clearing @p out on error.
     *
     * @param out Destination ETL string.
     * @return `true` on success, `false` on overflow, unbound handle, or missing NUL terminator.
     */
    [[nodiscard]] bool read(etl::istring& out) const;

  private:
    friend struct detail::PushAccess;

    std::size_t capacity{0};
    detail::HeapSlot slot;
};

/**
 * @brief Wrapper for a read-only packed string.
 */
struct PackedString
{
    etl::string_view value;
};

/**
 * @brief Move-only RAII guard tracking VM heap allocations made by `pushArgs()`.
 *
 * Automatically calls @ref release upon destruction (or call @ref clear before resetting the VM).
 */
class HeapMark
{
  public:
    /** @brief Constructs an empty mark representing no VM heap allocations. */
    constexpr HeapMark() = default;
    HeapMark(const HeapMark&) = delete;
    HeapMark& operator=(const HeapMark&) = delete;

    HeapMark(HeapMark&& other) noexcept;

    /**
     * @brief Transfers ownership from @p other into an empty or already-released @ref HeapMark.
     *
     * Terminates via `LogSeverity::FATAL` if `*this` already holds an active allocation (call @ref release
     * or @ref clear first so LIFO `amx_Release()` cannot unwind newer allocations owned by @p other).
     */
    HeapMark& operator=(HeapMark&& other) noexcept;
    ~HeapMark();

    /** @brief Returns `true` if no heap memory is currently tracked by this mark. */
    [[nodiscard]] constexpr bool empty() const
    {
        return mark == nullptr;
    }

    /**
     * @brief Releases tracked VM heap allocations on the originating `AMX*` and clears this mark.
     *
     * No-op if empty(). Terminates via `LogSeverity::FATAL` if the originating `AMX*` is no longer initialized.
     */
    void release() noexcept;

    /** @brief Detaches tracked VM metadata without releasing VM heap memory. */
    void clear() noexcept
    {
        amx = nullptr;
        mark = nullptr;
    }

  private:
    friend HeapMark detail::pushPackedArgs(AMX* amx, etl::span<const detail::PushValue> args);

    AMX* amx{nullptr};
    cell* mark{nullptr};
};

namespace detail
{
template <typename T> struct IsOutputHandle : std::false_type
{
};
template <ScriptPrimitive T> struct IsOutputHandle<HeapValue<T>> : std::true_type
{
};
template <> struct IsOutputHandle<HeapArray> : std::true_type
{
};
template <> struct IsOutputHandle<HeapString> : std::true_type
{
};
} // namespace detail

/**
 * @brief Matches VM heap output handles (@ref HeapValue, @ref HeapArray, @ref HeapString) whose reads require a live @ref HeapMark.
 */
template <typename T>
concept ScriptOutputHandle = detail::IsOutputHandle<std::remove_cvref_t<T>>::value;

namespace detail
{

/**
* @brief Enum specifying how a @ref PushValue argument is allocated.
*/
enum class PushKind : std::uint8_t
{
    SCALAR,          ///< Read-only Single-cell primitive value
    ARRAY_IN,        ///< Read-only VM heap cell slice (`std::span` / `etl::span`)
    UNPACKED_STRING, ///< Read-only Heap-allocated NUL-terminated unpacked Pawn string
    PACKED_STRING,   ///< Read-only Heap-allocated NUL-terminated packed Pawn string
    OUT_BUF,         ///< Mutable handle to HeapValue/HeapArray/HeapString
};

/**
* @brief Type-erased argument descriptor produced by @ref PushAccess::pack for @ref pushPackedArgs.
*/
struct PushValue
{
    struct ArrayInPayload
    {
        // FIXME: Look into replacing this with a span?
        const cell* data{nullptr};
        std::size_t count{0};
    };

    struct StringInPayload
    {
        // FIXME: Look into replacing this with a string_view
        const char* data{nullptr};
        std::size_t len{0};
    };

    struct OutBufPayload
    {
        std::size_t count{0};
        HeapSlot* slot{nullptr};
    };

    PushKind kind{PushKind::SCALAR}; ///< Current Value Type
    union
    {
        cell scalar{0};           ///< Single-cell primitive value
        ArrayInPayload arrayIn;   ///< Read-only cell span
        StringInPayload stringIn; ///< Input string slice for `UnpackedString` / `PackedString`.
        OutBufPayload outBuf;     ///< Handle to mutable data
    };
};

/**
* @brief Encoding for C++ -> Pawn arguments into @ref PushValue.
*/
struct PushAccess
{
    /** @brief Packs a scalar @ref ScriptPrimitive argument. */
    template <ScriptPrimitive T> [[nodiscard]] static constexpr PushValue pack(T value)
    {
        return {.kind = PushKind::SCALAR, .scalar = toCell(value)};
    }

    /** @brief Packs a non-`const` `HeapValue<T>&` output handle and binds its VM cell slot. */
    template <ScriptPrimitive T> [[nodiscard]] static constexpr PushValue pack(HeapValue<T>& handle)
    {
        return {.kind = PushKind::OUT_BUF, .outBuf = {.count = 1, .slot = &handle.slot}};
    }

    /** @brief Packs a non-const `HeapArray&` VM array. */
    [[nodiscard]] static constexpr PushValue pack(HeapArray& handle)
    {
        return {.kind = PushKind::OUT_BUF, .outBuf = {.count = handle.count, .slot = &handle.slot}};
    }

    /** @brief Packs a non-const `HeapString&` VM string. */
    [[nodiscard]] static constexpr PushValue pack(HeapString& handle)
    {
        return {.kind = PushKind::OUT_BUF, .outBuf = {.count = handle.capacity, .slot = &handle.slot}};
    }

    /** @brief Packs a read-only @ref PackedString input. */
    [[nodiscard]] static constexpr PushValue pack(const PackedString& str)
    {
        return {.kind = PushKind::PACKED_STRING, .stringIn = {.data = str.value.data(), .len = str.value.size()}};
    }

    /** @brief Packs a read-only `etl::span<const cell, Extent>` array (min 1 VM cell allocated). */
    template <std::size_t Extent> [[nodiscard]] static constexpr PushValue pack(etl::span<const cell, Extent> values)
    {
        return {.kind = PushKind::ARRAY_IN, .arrayIn = {.data = values.data(), .count = values.size()}};
    }

    /** @brief Packs a `const char` string literal as an unpacked VM string. */
    template <std::size_t N>
        requires(N > 0)
    [[nodiscard]] static constexpr PushValue pack(const char (&literal)[N])
    {
        const std::size_t len = etl::char_traits<char>::length(literal, N);
        return {.kind = PushKind::UNPACKED_STRING, .stringIn = {.data = literal, .len = len}};
    }

    /** @brief Rejects mutable `char` array lvalues (could silently contain uninitialized buffers). */
    template <std::size_t N> static PushValue pack(char (&)[N]) = delete;
    /** @brief Rejects mutable `char` array rvalues. */
    template <std::size_t N> static PushValue pack(char (&&)[N]) = delete;

    /** @brief Packs non-pointer, non-array values convertible to `etl::string_view` as unpacked strings. */
    template <typename T>
        requires(!std::is_pointer_v<std::remove_cvref_t<T>> && !std::is_array_v<std::remove_cvref_t<T>> &&
                 std::convertible_to<T &&, etl::string_view>)
    [[nodiscard]] static constexpr PushValue pack(T&& str)
    {
        const etl::string_view strView = str;
        return {.kind = PushKind::UNPACKED_STRING, .stringIn = {.data = strView.data(), .len = strView.size()}};
    }
};

} // namespace detail

/** @brief Types that can be accepeted by @ref pushArgs and susequently be sent to Pawn */
template <typename T>
concept ScriptPushArg = requires(T&& arg) { detail::PushAccess::pack(std::forward<T>(arg)); };

/**
 * @brief Validates, heap-allocates, and pushes arguments onto @p amx in reverse Pawn call order.
 *
 * Accepts @ref ScriptPrimitive scalars, string literals, `etl::string_view` / `etl::string`,
 * @ref PackedString, `etl::span<const cell>`, and lvalue @ref HeapValue, @ref HeapArray, or
 * @ref HeapString output handles. Invalid @p amx, C++ contract violations (including embedded `'\0'`
 * bytes in string arguments), and VM heap/stack exhaustion terminate via `LogSeverity::FATAL`.
 *
 * @tparam Args Argument types satisfying @ref ScriptPushArg.
 * @param amx Initialized Pawn AMX instance with valid VM layout.
 * @param args Arguments in Pawn parameter order (first parameter pushed last).
 * @return @ref HeapMark tracking VM heap allocations to release after execution.
 */
template <typename... Args> [[nodiscard]] HeapMark pushArgs(AMX* amx, Args&&... args)
{
    static_assert((ScriptPushArg<Args> && ...),
                  "pawn_bindings::pushArgs accepts ScriptPrimitive, string literals, etl::string_view / etl::string, "
                  "PackedString, etl::span<const cell>, and lvalue HeapValue / HeapArray / HeapString handles");

    if constexpr ((ScriptPushArg<Args> && ...))
    {
        const std::array<detail::PushValue, sizeof...(Args)> packed{
            detail::PushAccess::pack(std::forward<Args>(args))...};
        return detail::pushPackedArgs(amx, packed);
    }
    else
    {
        return {};
    }
}

} // namespace pawn_bindings
