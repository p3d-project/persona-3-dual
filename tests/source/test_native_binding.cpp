/**
 * @file test_native_binding.cpp
 * @brief Unit tests for C++23 Pawn -> C++ NativeBinding infrastructure and shared cell conversions.
 */

#include "AmxTestHarness.hpp"
#include "scripting/NativeBinding.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <etl/array.h>
#include <etl/span.h>
#include <etl/string.h>
#include <etl/string_view.h>
#include <gtest/gtest.h>
#include <ranges>
#include <string_view>

namespace
{

using pawn_test::AmxTestHarness;
using pawn_test::ColorBlue;
using pawn_test::ColorRed;
using pawn_test::TestMode;
using pawn_test::UnscopedColor;

struct MockTracker
{
    static inline bool wasCalled = false;
    static inline etl::string<160> firstString;
    static inline etl::string<160> secondString;
    static inline int lastInt = 0;

    static void reset()
    {
        wasCalled = false;
        firstString.clear();
        secondString.clear();
        lastInt = 0;
    }

    static void staticRecord(AMX*, int val)
    {
        wasCalled = true;
        lastInt = val;
    }

    static int staticGetLast(AMX*)
    {
        return lastInt;
    }
};

void voidNoArgsFn(AMX*)
{
    MockTracker::wasCalled = true;
}

int addMultiArgsFn(AMX*, int a, bool flag, TestMode mode, ae::q20_12_t fixedVal) noexcept
{
    const int bonus = flag ? 10 : 0;
    const int fixedInt = static_cast<int>(fixedVal);
    return a + bonus + static_cast<int>(mode) + fixedInt;
}

int addNonNoexceptFn(AMX*, int a, bool flag, TestMode mode, ae::q20_12_t fixedVal)
{
    return addMultiArgsFn(nullptr, a, flag, mode, fixedVal) + 1;
}

cell yieldAfterLimitFn(AMX* amx, int limit)
{
    MockTracker::lastInt = limit;
    if (limit > 0)
    {
        amx_RaiseError(amx, AMX_ERR_YIELD);
        return 0;
    }
    return 99;
}

int mixedStringsAndIntFn(AMX*, etl::string_view first, int mid, etl::string_view second)
{
    MockTracker::wasCalled = true;
    MockTracker::firstString.assign(first.begin(), first.end());
    MockTracker::secondString.assign(second.begin(), second.end());
    MockTracker::lastInt = mid;
    return static_cast<int>(first.size() + second.size()) + mid;
}

void swapIntsFn(AMX*, pawn_bindings::CellRef<int> a, pawn_bindings::CellRef<int> b)
{
    MockTracker::wasCalled = true;
    const int tmp = a.get();
    a = b.get();
    b = tmp;
}

void updateMixedRefsFn(AMX*,
                       pawn_bindings::CellRef<bool> flag,
                       pawn_bindings::CellRef<TestMode> mode,
                       pawn_bindings::CellRef<ae::q20_12_t> fixedVal)
{
    MockTracker::wasCalled = true;
    flag = !flag.get();
    mode = TestMode::Battle;
    fixedVal = fixedVal.get() + ae::q20_12_t{1.5};
}

int formatMutStringFn(AMX*, etl::string_view text, bool packed, pawn_bindings::StringHandle out)
{
    MockTracker::wasCalled = true;
    return out.write(text, packed) ? 1 : 0;
}

int mixedSpansAndBuffersFn(AMX*,
                           etl::string_view tag,
                           etl::span<const cell, 3> fixedIn,
                           etl::span<cell> dynMut,
                           pawn_bindings::StringHandle outMsg,
                           pawn_bindings::CellRef<int> outSum)
{
    MockTracker::wasCalled = true;
    cell sum = 0;
    for (cell v : fixedIn)
    {
        sum += v;
    }
    for (std::size_t i = 0; i < dynMut.size(); ++i)
    {
        dynMut[i] += fixedIn[i % fixedIn.size()];
        sum += dynMut[i];
    }
    outSum = static_cast<int>(sum);
    return outMsg.write(tag, false) ? static_cast<int>(dynMut.size()) : -1;
}

void incrementFixed3Fn(AMX*, etl::span<cell, 3> vec)
{
    MockTracker::wasCalled = true;
    for (cell& v : vec)
    {
        ++v;
    }
}

int addEtlSpansFn(AMX*, etl::span<const cell, 3> fixedIn, etl::span<cell> dynOut)
{
    MockTracker::wasCalled = true;
    cell total = 0;
    for (std::size_t i = 0; i < dynOut.size(); ++i)
    {
        dynOut[i] += fixedIn[i % 3];
        total += dynOut[i];
    }
    return static_cast<int>(total);
}

int sharedLayoutAFn(AMX*, int scale, etl::string_view text, pawn_bindings::CellRef<bool> outPositive)
{
    MockTracker::wasCalled = true;
    outPositive = scale > 0;
    return static_cast<int>(text.size()) * scale;
}

ae::q20_12_t sharedLayoutBFn(AMX*, ae::q20_12_t factor, etl::string_view label, pawn_bindings::CellRef<int> outLen)
{
    MockTracker::wasCalled = true;
    outLen = static_cast<int>(label.size());
    return factor * static_cast<int>(label.size());
}

int stringOnlyFn(AMX*, etl::string_view text)
{
    MockTracker::wasCalled = true;
    return static_cast<int>(text.size());
}

int stringPlusTrailingScalarFn(AMX*, etl::string_view text, int bonus)
{
    MockTracker::wasCalled = true;
    return static_cast<int>(text.size()) + bonus;
}

void noAmxVoidFn()
{
    MockTracker::wasCalled = true;
}

int noAmxAddFn(int a, ae::q20_12_t b) noexcept
{
    MockTracker::wasCalled = true;
    return a + static_cast<int>(b);
}

int noAmxStringAndFixedSpanFn(etl::string_view label, pawn_bindings::CellSpan<const TestMode, 3> modes)
{
    MockTracker::wasCalled = true;
    MockTracker::firstString.assign(label.begin(), label.end());
    int sum = 0;
    for (TestMode mode : modes)
    {
        sum += static_cast<int>(mode);
    }
    return sum + static_cast<int>(label.size());
}

int mutateTypedCellsFn(pawn_bindings::CellSpan<TestMode, 3> modes,
                       pawn_bindings::CellSpan<ae::q20_12_t> weights,
                       pawn_bindings::CellSpan<const bool> flags)
{
    MockTracker::wasCalled = true;
    modes[0] = TestMode::Battle;
    modes.set(1, TestMode::Explore);
    if (modes.size() == 3)
    {
        modes[2] = modes[0].get();
    }

    int bonus = 0;
    for (std::size_t i = 0; i < weights.size(); ++i)
    {
        if (i < flags.size() && flags[i])
        {
            weights[i] = weights[i].get() + ae::q20_12_t{2.5};
            ++bonus;
        }
    }
    return bonus;
}

// Compile-time checks for Concepts & ABI properties
static_assert(pawn_bindings::ScriptPrimitive<int>);
static_assert(pawn_bindings::ScriptPrimitive<bool>);
static_assert(pawn_bindings::ScriptPrimitive<std::uint16_t>);
static_assert(pawn_bindings::ScriptPrimitive<TestMode>);
static_assert(pawn_bindings::ScriptPrimitive<UnscopedColor>);
static_assert(pawn_bindings::ScriptPrimitive<ae::q20_12_t>);
static_assert(!pawn_bindings::ScriptPrimitive<std::int64_t>);

static_assert(pawn_bindings::ScriptArg<int>);
static_assert(pawn_bindings::ScriptArg<etl::string_view>);
static_assert(pawn_bindings::ScriptArg<pawn_bindings::CellRef<int>>);
static_assert(pawn_bindings::ScriptArg<pawn_bindings::CellRef<TestMode>>);
static_assert(pawn_bindings::ScriptArg<pawn_bindings::CellRef<ae::q20_12_t>>);
static_assert(pawn_bindings::ScriptArg<pawn_bindings::StringHandle>);
static_assert(pawn_bindings::ScriptArg<pawn_bindings::CellSpan<int>>);
static_assert(pawn_bindings::ScriptArg<pawn_bindings::CellSpan<const ae::q20_12_t>>);
static_assert(pawn_bindings::ScriptArg<pawn_bindings::CellSpan<TestMode, 3>>);
static_assert(pawn_bindings::ScriptArg<pawn_bindings::CellSpan<const bool, 3>>);
static_assert(pawn_bindings::ScriptArg<etl::span<cell>>);
static_assert(pawn_bindings::ScriptArg<etl::span<const cell>>);
static_assert(pawn_bindings::ScriptArg<etl::span<cell, 3>>);
static_assert(pawn_bindings::ScriptArg<etl::span<const cell, 3>>);
static_assert(!pawn_bindings::ScriptArg<std::string_view>);
static_assert(!pawn_bindings::ScriptArg<const char*>);
template <typename T>
concept CanFormCellRef = requires { typename pawn_bindings::CellRef<T>; };
template <typename T, std::size_t Extent = etl::dynamic_extent>
concept CanFormCellSpan = requires { typename pawn_bindings::CellSpan<T, Extent>; };

static_assert(!pawn_bindings::ScriptArg<int&>);
static_assert(CanFormCellRef<int>);
static_assert(CanFormCellSpan<int>);
static_assert(!CanFormCellSpan<int, 0>);
static_assert(!CanFormCellSpan<int, 70000>);
static_assert(!pawn_bindings::ScriptArg<etl::span<cell, 0>>);
static_assert(!pawn_bindings::ScriptArg<etl::span<std::uint16_t>>);

static_assert(pawn_bindings::ScriptReturn<void>);
static_assert(pawn_bindings::ScriptReturn<ae::q20_12_t>);
static_assert(!pawn_bindings::ScriptReturn<etl::string_view>);
static_assert(toAmxError(ScriptError::NONE) == AMX_ERR_NONE);
static_assert(toAmxError(ScriptError::VM_SYMBOL_NOT_FOUND) == AMX_ERR_NOTFOUND);
static_assert(toAmxError(ScriptError::VM_YIELD) == AMX_ERR_YIELD);
static_assert(toAmxError(toScriptError(AMX_ERR_MEMACCESS)) == AMX_ERR_MEMACCESS);
static_assert(toAmxError(ScriptError::NOT_LOADED) == AMX_ERR_NATIVE);

static_assert(std::is_copy_constructible_v<pawn_bindings::CellRef<int>>);
static_assert(!std::is_copy_assignable_v<pawn_bindings::CellRef<int>>);
static_assert(!std::is_assignable_v<const pawn_bindings::CellRef<int>&, const pawn_bindings::CellRef<int>&>);
static_assert(sizeof(pawn_bindings::CellRef<int>) == sizeof(cell*));
static_assert(sizeof(pawn_bindings::CellSpan<TestMode, 3>) == sizeof(cell*));
static_assert(sizeof(pawn_bindings::CellSpan<TestMode>) == sizeof(etl::span<cell>));
static_assert(std::ranges::random_access_range<pawn_bindings::CellSpan<TestMode>>);
static_assert(std::ranges::random_access_range<pawn_bindings::CellSpan<const TestMode>>);
static_assert(std::ranges::random_access_range<pawn_bindings::CellSpan<ae::q20_12_t, 3>>);
static_assert(std::ranges::borrowed_range<pawn_bindings::CellSpan<TestMode>>);
static_assert(std::ranges::borrowed_range<pawn_bindings::CellSpan<const TestMode, 3>>);
static_assert(std::ranges::view<pawn_bindings::CellSpan<TestMode>>);
static_assert(std::ranges::view<pawn_bindings::CellSpan<const ae::q20_12_t, 3>>);
static_assert(std::indirectly_swappable<pawn_bindings::CellSpan<int>::Iterator>);
static_assert(std::indirectly_swappable<pawn_bindings::CellSpan<TestMode, 3>::Iterator>);
static_assert(std::permutable<pawn_bindings::CellSpan<int>::Iterator>);
static_assert(std::sortable<pawn_bindings::CellSpan<int>::Iterator>);
static_assert(std::sortable<pawn_bindings::CellSpan<TestMode>::Iterator>);

consteval bool verifyConstexprCellRefAndStringHelpers()
{
    std::array<cell, 4> cells{3, 1, 4, 2};
    pawn_bindings::CellSpan<int> span{etl::span<cell>{cells.data(), cells.size()}};
    span[0] = 5;
    auto ref = span[1];
    ref = 9;
    const int val = ref;
    if (val != 9 || span[0].get() != 5)
    {
        return false;
    }

    // Borrow-free SWAR amxStringLength edge cases ("\x01", "A\x01", "\x80\x01", unterminated)
    const std::array<cell, 1> packedOneByte{static_cast<cell>(0x01000000u)};
    const std::array<cell, 1> packedBorrowTrap{static_cast<cell>(0x41010000u)};
    const std::array<cell, 1> packedHighBit{static_cast<cell>(0x80010000u)};
    const std::array<cell, 1> packedFull{static_cast<cell>(0xFFFFFFFFu)};
    if (pawn_bindings::detail::amxStringLength(packedOneByte) != 1u ||
        pawn_bindings::detail::amxStringLength(packedBorrowTrap) != 2u ||
        pawn_bindings::detail::amxStringLength(packedHighBit) != 2u ||
        pawn_bindings::detail::amxStringLength(packedFull).has_value())
    {
        return false;
    }

    // Embedded NUL rejection leaves destination untouched (packed & unpacked)
    std::array<cell, 2> writeDest{111, 222};
    if (pawn_bindings::detail::writeAmxString(writeDest, etl::string_view("\0abc", 4), true) ||
        pawn_bindings::detail::writeAmxString(writeDest, etl::string_view("a\0bc", 4), false) || writeDest[0] != 111 ||
        writeDest[1] != 222)
    {
        return false;
    }

    // Error-path outLen preserves exact decoded count without rescanning 0x00 low bytes
    const std::array<cell, 3> unpackedWith0x100{0x100, 'B', 0};
    std::array<char, 2> smallOut{};
    std::size_t outLen = 99;
    const auto tooLongRes = pawn_bindings::detail::readAmxString(unpackedWith0x100, smallOut, outLen);
    if (tooLongRes.has_value() || tooLongRes.error() != pawn_bindings::detail::StringReadError::TOO_LONG ||
        outLen != 1u || smallOut[0] != '\0' || smallOut[1] != '\0')
    {
        return false;
    }

    const std::array<cell, 2> unterminatedWith0x100{0x100, 'B'};
    std::array<char, 4> largerOut{};
    const auto untermRes = pawn_bindings::detail::readAmxString(unterminatedWith0x100, largerOut, outLen);
    if (untermRes.has_value() || untermRes.error() != pawn_bindings::detail::StringReadError::UNTERMINATED ||
        outLen != 2u || largerOut[0] != '\0' || largerOut[1] != 'B' || largerOut[2] != '\0')
    {
        return false;
    }

    // Empty output buffer fails loudly with TOO_LONG and resets outLen
    const std::array<cell, 1> emptyCell{0};
    outLen = 77;
    const auto emptyOutRes = pawn_bindings::detail::scanAmxString(emptyCell, etl::span<char>{}, &outLen);
    if (emptyOutRes.has_value() || emptyOutRes.error() != pawn_bindings::detail::StringReadError::TOO_LONG ||
        outLen != 0u)
    {
        return false;
    }

    // Empty source span fails with UNTERMINATED, NUL-terminates out, and resets outLen
    std::array<char, 2> emptySrcOut{'x', 'y'};
    outLen = 77;
    const auto emptySrcRes = pawn_bindings::detail::scanAmxString(etl::span<const cell>{}, emptySrcOut, &outLen);
    if (emptySrcRes.has_value() || emptySrcRes.error() != pawn_bindings::detail::StringReadError::UNTERMINATED ||
        outLen != 0u || emptySrcOut[0] != '\0')
    {
        return false;
    }

    // 1-byte output buffer holds empty string "" cleanly and rejects non-empty strings
    std::array<char, 1> oneByteOut{'z'};
    const auto oneByteOk = pawn_bindings::detail::scanAmxString(emptyCell, oneByteOut, &outLen);
    if (!oneByteOk.has_value() || oneByteOk.begin() == nullptr || !oneByteOk.begin()->empty() || outLen != 0u ||
        oneByteOut[0] != '\0')
    {
        return false;
    }
    const std::array<cell, 2> singleCharCell{'A', 0};
    oneByteOut[0] = 'z';
    const auto oneByteFail = pawn_bindings::detail::scanAmxString(singleCharCell, oneByteOut, &outLen);
    if (oneByteFail.has_value() || oneByteFail.error() != pawn_bindings::detail::StringReadError::TOO_LONG ||
        outLen != 0u || oneByteOut[0] != '\0')
    {
        return false;
    }

    // Packed overflow mid-cell writes prefix, NUL-terminates, and records decoded length
    const std::array<cell, 2> packedAbcd{static_cast<cell>(0x41424344u), 0};
    std::array<char, 3> packedShortOut{'x', 'x', 'x'};
    const auto packedOverflow = pawn_bindings::detail::scanAmxString(packedAbcd, packedShortOut, &outLen);
    if (packedOverflow.has_value() || packedOverflow.error() != pawn_bindings::detail::StringReadError::TOO_LONG ||
        outLen != 2u || packedShortOut[0] != 'A' || packedShortOut[1] != 'B' || packedShortOut[2] != '\0')
    {
        return false;
    }

    return true;
}
static_assert(verifyConstexprCellRefAndStringHelpers());
static_assert(std::convertible_to<pawn_bindings::CellSpan<TestMode, 3>, pawn_bindings::CellSpan<const TestMode, 3>>);
static_assert(std::convertible_to<pawn_bindings::CellSpan<TestMode, 3>, pawn_bindings::CellSpan<TestMode>>);
static_assert(std::convertible_to<pawn_bindings::CellSpan<TestMode, 3>, pawn_bindings::CellSpan<const TestMode>>);
static_assert(!std::convertible_to<pawn_bindings::CellSpan<const TestMode>, pawn_bindings::CellSpan<TestMode>>);
static_assert(!std::is_default_constructible_v<pawn_bindings::CellSpan<int, 3>>);
static_assert(std::is_default_constructible_v<pawn_bindings::CellSpan<int>>);
static_assert(std::is_trivially_copyable_v<pawn_bindings::StringHandle>);
static_assert(!static_cast<bool>(pawn_bindings::StringHandle{}));
static_assert(!static_cast<bool>(pawn_bindings::StringHandle{nullptr, 16}));
static_assert(pawn_bindings::StringHandle{nullptr, 16}.capacityCells() == 0);
static_assert(pawn_bindings::StringHandle{nullptr, 16}.maxUnpackedLength() == 0);
static_assert(pawn_bindings::StringHandle{nullptr, 16}.maxPackedLength() == 0);
static_assert(pawn_bindings::detail::ArgMarshaler<int>::PAWN_CELLS == 1);
static_assert(pawn_bindings::detail::ArgMarshaler<etl::string_view>::PAWN_CELLS == 1);
static_assert(pawn_bindings::detail::ArgMarshaler<pawn_bindings::CellRef<int>>::PAWN_CELLS == 1);
static_assert(pawn_bindings::detail::ArgMarshaler<pawn_bindings::CellSpan<TestMode, 3>>::PAWN_CELLS == 1);
static_assert(pawn_bindings::detail::ArgMarshaler<pawn_bindings::CellSpan<ae::q20_12_t>>::PAWN_CELLS == 2);
static_assert(pawn_bindings::detail::ArgMarshaler<pawn_bindings::StringHandle>::PAWN_CELLS == 2);
static_assert(pawn_bindings::detail::ArgMarshaler<etl::span<cell>>::PAWN_CELLS == 2);
static_assert(pawn_bindings::detail::ArgMarshaler<etl::span<const cell, 3>>::PAWN_CELLS == 1);
static_assert(!pawn_bindings::detail::NativeThunk<void, int, AMX*>::VALID_PAWN_ARGS);
template <typename... Args> consteval const void* sharedStepAddress()
{
    return &pawn_bindings::detail::SHARED_STEPS<pawn_bindings::detail::SignatureLayout<Args...>::PLAN.steps>;
}

static_assert(sharedStepAddress<int, etl::string_view, pawn_bindings::CellRef<bool>>() ==
              sharedStepAddress<ae::q20_12_t, etl::string_view, pawn_bindings::CellRef<int>>());
static_assert(sharedStepAddress<etl::span<cell, 3>>() == sharedStepAddress<etl::span<const cell, 3>>());
static_assert(sharedStepAddress<pawn_bindings::CellSpan<const TestMode, 3>>() ==
              sharedStepAddress<etl::span<cell, 3>>());

template <typename... Args> consteval const pawn_bindings::detail::UnpackSpec* sharedSpecAddress()
{
    using Layout = pawn_bindings::detail::SignatureLayout<Args...>;
    constexpr auto EXPECTED_BYTES = static_cast<std::uint16_t>(Layout::TOTAL_PAWN_CELLS * sizeof(cell));
    return &pawn_bindings::detail::UNPACK_SPEC<Layout::PLAN.steps, EXPECTED_BYTES>;
}

static_assert(sizeof(pawn_bindings::detail::UnpackSpec) == 2 * sizeof(const pawn_bindings::detail::UnpackStep*));
static_assert(sharedSpecAddress<int, etl::string_view, pawn_bindings::CellRef<bool>>() ==
              sharedSpecAddress<ae::q20_12_t, etl::string_view, pawn_bindings::CellRef<int>>());
static_assert(sharedSpecAddress<etl::span<cell, 3>>() == sharedSpecAddress<etl::span<const cell, 3>>());
static_assert(sharedSpecAddress<etl::string_view>() != sharedSpecAddress<etl::string_view, int>());
static_assert(sharedSpecAddress<etl::string_view>()->steps == sharedSpecAddress<etl::string_view, int>()->steps);

} // namespace

TEST(NativeBindingTest, PrimitiveAndEnumCellRoundTrips)
{
    EXPECT_EQ(pawn_bindings::toCell<bool>(true), 1);
    EXPECT_EQ(pawn_bindings::toCell<bool>(false), 0);
    EXPECT_TRUE(pawn_bindings::fromCell<bool>(42));
    EXPECT_FALSE(pawn_bindings::fromCell<bool>(0));

    EXPECT_EQ(pawn_bindings::toCell<int>(-12345), -12345);
    EXPECT_EQ(pawn_bindings::fromCell<int>(-12345), -12345);

    EXPECT_EQ(pawn_bindings::toCell<std::uint16_t>(65535), 65535);
    EXPECT_EQ(pawn_bindings::fromCell<std::uint16_t>(65535), 65535);

    EXPECT_EQ(pawn_bindings::toCell<TestMode>(TestMode::Battle), 2);
    EXPECT_EQ(pawn_bindings::fromCell<TestMode>(2), TestMode::Battle);

    EXPECT_EQ(pawn_bindings::toCell<UnscopedColor>(ColorBlue), 20);
    EXPECT_EQ(pawn_bindings::fromCell<UnscopedColor>(20), ColorBlue);

    const ae::q20_12_t fixedOriginal{2.5};
    const cell fixedCell = pawn_bindings::toCell<ae::q20_12_t>(fixedOriginal);
    EXPECT_EQ(fixedCell, fixedOriginal.raw_value());
    EXPECT_EQ(pawn_bindings::fromCell<ae::q20_12_t>(fixedCell), fixedOriginal);
}

TEST(NativeBindingTest, BindFreeStaticAndLambdaThunksWithStrictArity)
{
    MockTracker::reset();
    AmxTestHarness harness;
    ASSERT_TRUE(harness.init());

    // 0-arg void free function
    constexpr AMX_NATIVE voidThunk = pawn_bindings::bind<&voidNoArgsFn>();
    const cell zeroParams[] = {0};
    EXPECT_EQ(voidThunk(&harness.amx, zeroParams), 0);
    EXPECT_TRUE(MockTracker::wasCalled);
    EXPECT_EQ(harness.amx.error, AMX_ERR_NONE);

    // Multi-arg noexcept free function
    constexpr AMX_NATIVE multiThunk = pawn_bindings::bind<&addMultiArgsFn>();
    const cell validParams[] = {
        4 * sizeof(cell),
        5,                                   // a = 5
        1,                                   // flag = true -> +10
        static_cast<cell>(TestMode::Battle), // mode = +2
        ae::q20_12_t{4.0}.raw_value()        // fixedInt = +4
    };
    EXPECT_EQ(multiThunk(&harness.amx, validParams), 21);
    EXPECT_EQ(harness.amx.error, AMX_ERR_NONE);

    // Same signature without noexcept matches cleanly
    constexpr AMX_NATIVE nonNoexceptThunk = pawn_bindings::bind<&addNonNoexceptFn>();
    EXPECT_EQ(nonNoexceptThunk(&harness.amx, validParams), 22);

    // Static member functions
    MockTracker::reset();
    constexpr AMX_NATIVE staticSetThunk = pawn_bindings::bind<&MockTracker::staticRecord>();
    constexpr AMX_NATIVE staticGetThunk = pawn_bindings::bind<&MockTracker::staticGetLast>();
    const cell oneParam[] = {1 * sizeof(cell), -77};
    EXPECT_EQ(staticSetThunk(&harness.amx, oneParam), 0);
    EXPECT_TRUE(MockTracker::wasCalled);
    EXPECT_EQ(staticGetThunk(&harness.amx, zeroParams), -77);

    // Stateless lambda decayed with unary '+'
    constexpr auto addLambda = +[](AMX*, int x, int y) { return x + y; };
    constexpr AMX_NATIVE lambdaThunk = pawn_bindings::bind<addLambda>();
    const cell addParams[] = {2 * sizeof(cell), 17, 25};
    EXPECT_EQ(lambdaThunk(&harness.amx, addParams), 42);

    // Strict arity check: too few parameters raises AMX_ERR_PARAMS
    const cell shortParams[] = {3 * sizeof(cell), 5, 1, 2};
    EXPECT_EQ(multiThunk(&harness.amx, shortParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_PARAMS);

    // Strict arity check: too many parameters also raises AMX_ERR_PARAMS
    harness.amx.error = AMX_ERR_NONE;
    const cell extraParams[] = {5 * sizeof(cell), 5, 1, 2, 0, 999};
    EXPECT_EQ(multiThunk(&harness.amx, extraParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_PARAMS);
}

TEST(NativeBindingTest, AmxContextAwareYielding)
{
    MockTracker::reset();
    AmxTestHarness harness;
    ASSERT_TRUE(harness.init());

    constexpr AMX_NATIVE yieldThunk = pawn_bindings::bind<&yieldAfterLimitFn>();
    const cell yieldParams[] = {1 * sizeof(cell), 3};
    EXPECT_EQ(yieldThunk(&harness.amx, yieldParams), 0);
    EXPECT_EQ(MockTracker::lastInt, 3);
    EXPECT_EQ(harness.amx.error, AMX_ERR_YIELD);

    harness.amx.error = AMX_ERR_NONE;
    const cell completeParams[] = {1 * sizeof(cell), 0};
    EXPECT_EQ(yieldThunk(&harness.amx, completeParams), 99);
    EXPECT_EQ(harness.amx.error, AMX_ERR_NONE);
}

TEST(NativeBindingTest, StackStringPackedUnpackedOverflowAndBounds)
{
    MockTracker::reset();
    AmxTestHarness harness;
    ASSERT_TRUE(harness.init());

    constexpr AMX_NATIVE mixedThunk = pawn_bindings::bind<&mixedStringsAndIntFn>();

    // Unpacked 1st string + int + packed 2nd string
    const cell firstAddr = harness.writeTestString(0, "Persona 3", 0);
    const cell secondAddr = harness.writeTestString(704, "Dual!", 1);
    const cell validParams[] = {3 * sizeof(cell), firstAddr, 10, secondAddr};

    EXPECT_EQ(mixedThunk(&harness.amx, validParams), 24);
    EXPECT_EQ(harness.amx.error, AMX_ERR_NONE);
    EXPECT_TRUE(MockTracker::wasCalled);
    EXPECT_EQ(MockTracker::firstString, "Persona 3");
    EXPECT_EQ(MockTracker::secondString, "Dual!");
    EXPECT_EQ(MockTracker::lastInt, 10);

    // Out-of-bounds past stp short-circuits target and raises AMX_ERR_MEMACCESS
    MockTracker::reset();
    const cell badPastEndAddr =
        static_cast<cell>(reinterpret_cast<std::uintptr_t>(harness.dataPtr() + AmxTestHarness::kStpSize + 64));
    const cell badPastEndParams[] = {3 * sizeof(cell), badPastEndAddr, 5, secondAddr};
    EXPECT_EQ(mixedThunk(&harness.amx, badPastEndParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_MEMACCESS);
    EXPECT_FALSE(MockTracker::wasCalled);

    // Out-of-bounds before data section (in header) short-circuits on 2nd string too
    MockTracker::reset();
    harness.amx.error = AMX_ERR_NONE;
    const cell badHeaderAddr = static_cast<cell>(reinterpret_cast<std::uintptr_t>(harness.buffer.data() + 16));
    const cell badSecondParams[] = {3 * sizeof(cell), firstAddr, 5, badHeaderAddr};
    EXPECT_EQ(mixedThunk(&harness.amx, badSecondParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_MEMACCESS);
    EXPECT_FALSE(MockTracker::wasCalled);

    // Exact max length (DEFAULT_STACK_STRING_SIZE - 1 = 127) succeeds for both unpacked and packed strings
    const etl::string<132> maxLenInput(pawn_bindings::DEFAULT_STACK_STRING_SIZE - 1, 'M');

    MockTracker::reset();
    harness.amx.error = AMX_ERR_NONE;
    const cell maxUnpackedAddr = harness.writeTestString(0, maxLenInput.c_str(), 0);
    const cell maxUnpackedParams[] = {3 * sizeof(cell), maxUnpackedAddr, 1, secondAddr};
    EXPECT_EQ(mixedThunk(&harness.amx, maxUnpackedParams), static_cast<cell>(127 + 5 + 1));
    EXPECT_EQ(harness.amx.error, AMX_ERR_NONE);
    EXPECT_TRUE(MockTracker::wasCalled);
    EXPECT_EQ(MockTracker::firstString, maxLenInput);

    MockTracker::reset();
    const cell maxPackedAddr = harness.writeTestString(512, maxLenInput.c_str(), 1);
    const cell maxPackedParams[] = {3 * sizeof(cell), maxPackedAddr, 2, secondAddr};
    EXPECT_EQ(mixedThunk(&harness.amx, maxPackedParams), static_cast<cell>(127 + 5 + 2));
    EXPECT_EQ(harness.amx.error, AMX_ERR_NONE);
    EXPECT_TRUE(MockTracker::wasCalled);
    EXPECT_EQ(MockTracker::firstString, maxLenInput);

    // Overflow length (>= DEFAULT_STACK_STRING_SIZE = 128) fails loudly with AMX_ERR_MEMORY (both packed and unpacked)
    const etl::string<132> overflowInput(pawn_bindings::DEFAULT_STACK_STRING_SIZE, 'A');

    MockTracker::reset();
    harness.amx.error = AMX_ERR_NONE;
    const cell overflowUnpackedAddr = harness.writeTestString(0, overflowInput.c_str(), 0);
    const cell overflowUnpackedParams[] = {3 * sizeof(cell), overflowUnpackedAddr, 0, secondAddr};
    EXPECT_EQ(mixedThunk(&harness.amx, overflowUnpackedParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_MEMORY);
    EXPECT_FALSE(MockTracker::wasCalled);

    MockTracker::reset();
    harness.amx.error = AMX_ERR_NONE;
    const cell overflowPackedAddr = harness.writeTestString(512, overflowInput.c_str(), 1);
    const cell overflowPackedParams[] = {3 * sizeof(cell), overflowPackedAddr, 0, secondAddr};
    EXPECT_EQ(mixedThunk(&harness.amx, overflowPackedParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_MEMORY);
    EXPECT_FALSE(MockTracker::wasCalled);

    // String spanning into unallocated [hea, stk) gap fails loudly with AMX_ERR_MEMACCESS
    MockTracker::reset();
    harness.amx.error = AMX_ERR_NONE;
    auto* nearHea = reinterpret_cast<cell*>(harness.dataPtr() + harness.amx.hea - sizeof(cell));
    nearHea[0] = 'A';
    nearHea[1] = 'B';
    nearHea[2] = 0;
    const cell gapAddr = static_cast<cell>(reinterpret_cast<std::uintptr_t>(nearHea));
    const cell gapParams[] = {3 * sizeof(cell), gapAddr, 0, secondAddr};
    EXPECT_EQ(mixedThunk(&harness.amx, gapParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_MEMACCESS);
    EXPECT_FALSE(MockTracker::wasCalled);

    // Packed string with no NUL byte before [hea, stk) boundary also fails loudly with AMX_ERR_MEMACCESS
    MockTracker::reset();
    harness.amx.error = AMX_ERR_NONE;
    nearHea[0] = static_cast<cell>(0x41424344u); // Packed "ABCD" (no NUL inside region)
    nearHea[1] = 0;
    EXPECT_EQ(mixedThunk(&harness.amx, gapParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_MEMACCESS);
    EXPECT_FALSE(MockTracker::wasCalled);

    // 1-cell packed string ending with NUL cleanly inside [0, hea) succeeds
    MockTracker::reset();
    harness.amx.error = AMX_ERR_NONE;
    nearHea[0] = static_cast<cell>(0x41424300u); // Packed "ABC\0" inside final valid cell before hea
    EXPECT_EQ(mixedThunk(&harness.amx, gapParams), static_cast<cell>(3 + 5 + 0));
    EXPECT_EQ(harness.amx.error, AMX_ERR_NONE);
    EXPECT_TRUE(MockTracker::wasCalled);
    EXPECT_EQ(MockTracker::firstString, etl::string_view("ABC"));
}

TEST(NativeBindingTest, MakeNativeTableAndRegisterNatives)
{
    constexpr auto emptyTable = pawn_bindings::makeNativeTable();
    static_assert(emptyTable.size() == 1);
    EXPECT_EQ(emptyTable[0].name, nullptr);
    EXPECT_EQ(emptyTable[0].func, nullptr);

    constexpr auto table =
        pawn_bindings::makeNativeTable(pawn_bindings::native<&voidNoArgsFn>("MockNative"),
                                       pawn_bindings::native<&MockTracker::staticRecord>("RecordInt"),
                                       pawn_bindings::native<+[](AMX*, int x) { return x * 2; }>("DoubleIt"));
    static_assert(table.size() == 4);
    EXPECT_STREQ(table[0].name, "MockNative");
    EXPECT_EQ(table[0].func, pawn_bindings::bind<&voidNoArgsFn>());
    EXPECT_STREQ(table[1].name, "RecordInt");
    EXPECT_STREQ(table[2].name, "DoubleIt");
    EXPECT_EQ(table[3].name, nullptr);

    // Empty or sentinel-only tables act as a no-op (leaving unresolved imports intact)
    AmxTestHarness harnessWithImport;
    ASSERT_TRUE(harnessWithImport.init("MockNative"));

    auto emptySpanRes = pawn_bindings::registerNatives(&harnessWithImport.amx, etl::span<const AMX_NATIVE_INFO>{});
    EXPECT_TRUE(emptySpanRes.has_value());
    EXPECT_EQ(harnessWithImport.amx.flags & AMX_FLAG_NTVREG, 0);

    auto sentinelRes = pawn_bindings::registerNatives(&harnessWithImport.amx, emptyTable);
    EXPECT_TRUE(sentinelRes.has_value());
    EXPECT_EQ(harnessWithImport.amx.flags & AMX_FLAG_NTVREG, 0);

    // Non-matching non-empty table still rejects missing import with ScriptError::VM_SYMBOL_NOT_FOUND
    constexpr auto otherTable = pawn_bindings::makeNativeTable(pawn_bindings::native<&voidNoArgsFn>("OtherNative"));
    auto missingRes = pawn_bindings::registerNatives(&harnessWithImport.amx, otherTable);
    ASSERT_FALSE(missingRes.has_value());
    EXPECT_EQ(missingRes.error(), ScriptError::VM_SYMBOL_NOT_FOUND);
    EXPECT_EQ(harnessWithImport.amx.flags & AMX_FLAG_NTVREG, 0);

    // Registering matching table resolves the stub and sets AMX_FLAG_NTVREG
    auto okRes = pawn_bindings::registerNatives(&harnessWithImport.amx, table);
    ASSERT_TRUE(okRes.has_value());
    EXPECT_NE(harnessWithImport.amx.flags & AMX_FLAG_NTVREG, 0);
}

TEST(NativeBindingTest, MutableScalarRefsAndBoundsChecks)
{
    AmxTestHarness harness;
    ASSERT_TRUE(harness.init());

    auto* cells = reinterpret_cast<cell*>(harness.dataPtr());
    auto addrOf = [](cell* ptr) -> cell { return static_cast<cell>(reinterpret_cast<std::uintptr_t>(ptr)); };

    // Swap two distinct integers & alias self-swap
    constexpr AMX_NATIVE swapThunk = pawn_bindings::bind<&swapIntsFn>();
    cells[0] = 15;
    cells[1] = -99;
    const cell swapParams[] = {2 * sizeof(cell), addrOf(&cells[0]), addrOf(&cells[1])};
    EXPECT_EQ(swapThunk(&harness.amx, swapParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_NONE);
    EXPECT_EQ(cells[0], -99);
    EXPECT_EQ(cells[1], 15);

    const cell selfSwapParams[] = {2 * sizeof(cell), addrOf(&cells[0]), addrOf(&cells[0])};
    EXPECT_EQ(swapThunk(&harness.amx, selfSwapParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_NONE);
    EXPECT_EQ(cells[0], -99);

    // Bool, enum class (uint8_t), and ae::q20_12_t refs preserve typed conversions without aliasing UB
    constexpr AMX_NATIVE mixedRefThunk = pawn_bindings::bind<&updateMixedRefsFn>();
    cells[2] = 0;                                    // false
    cells[3] = static_cast<cell>(TestMode::Explore); // 1
    cells[4] = ae::q20_12_t{2.25}.raw_value();
    const cell refParams[] = {3 * sizeof(cell), addrOf(&cells[2]), addrOf(&cells[3]), addrOf(&cells[4])};
    EXPECT_EQ(mixedRefThunk(&harness.amx, refParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_NONE);
    EXPECT_EQ(cells[2], 1);
    EXPECT_EQ(cells[3], static_cast<cell>(TestMode::Battle));
    EXPECT_EQ(pawn_bindings::fromCell<ae::q20_12_t>(cells[4]), ae::q20_12_t{3.75});

    // Reject unaligned, unallocated [hea, stk) gap, and stack sentinel addresses before calling target
    MockTracker::reset();
    harness.amx.error = AMX_ERR_NONE;
    const cell unalignedAddr = static_cast<cell>(reinterpret_cast<std::uintptr_t>(harness.dataPtr() + 1));
    const cell unalignedParams[] = {2 * sizeof(cell), addrOf(&cells[0]), unalignedAddr};
    EXPECT_EQ(swapThunk(&harness.amx, unalignedParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_MEMACCESS);
    EXPECT_FALSE(MockTracker::wasCalled);

    harness.amx.error = AMX_ERR_NONE;
    const cell gapAddr = static_cast<cell>(reinterpret_cast<std::uintptr_t>(harness.dataPtr() + harness.amx.hea));
    const cell gapParams[] = {2 * sizeof(cell), gapAddr, addrOf(&cells[1])};
    EXPECT_EQ(swapThunk(&harness.amx, gapParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_MEMACCESS);
    EXPECT_FALSE(MockTracker::wasCalled);

    harness.amx.error = AMX_ERR_NONE;
    const cell sentinelAddr = static_cast<cell>(reinterpret_cast<std::uintptr_t>(harness.dataPtr() + harness.amx.stp));
    const cell sentinelParams[] = {2 * sizeof(cell), sentinelAddr, addrOf(&cells[1])};
    EXPECT_EQ(swapThunk(&harness.amx, sentinelParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_MEMACCESS);
    EXPECT_FALSE(MockTracker::wasCalled);

    // Corrupted negative amx.hea rejected safely (no negative-to-size_t wraparound)
    const cell savedHea = harness.amx.hea;
    harness.amx.error = AMX_ERR_NONE;
    harness.amx.hea = -4;
    EXPECT_EQ(swapThunk(&harness.amx, swapParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_MEMACCESS);
    EXPECT_FALSE(MockTracker::wasCalled);
    harness.amx.hea = savedHea;
}

TEST(NativeBindingTest, MutableStringBufferUnpackedPackedTruncationAndRead)
{
    AmxTestHarness harness;
    ASSERT_TRUE(harness.init());

    constexpr AMX_NATIVE fmtThunk = pawn_bindings::bind<&formatMutStringFn>();
    auto* dataCells = reinterpret_cast<cell*>(harness.dataPtr());
    const cell srcAddr = harness.writeTestString(0, "Ignored", 0);

    cell* destCells = &dataCells[64]; // data offset 256, well inside kDataReserve (768)
    const cell destAddr = static_cast<cell>(reinterpret_cast<std::uintptr_t>(destCells));

    // Non-null-terminated etl::string_view slice unpacked exact fit (5 cells => max 4 chars + NUL)
    const etl::string_view exactSlice = etl::string_view("ABCD_Extra").substr(0, 4);
    (void)harness.writeTestString(0, "ABCD", 0);
    std::memset(destCells, 0x55, 8 * sizeof(cell));
    const cell unpackExactParams[] = {4 * sizeof(cell), srcAddr, 0, destAddr, 5};
    EXPECT_EQ(fmtThunk(&harness.amx, unpackExactParams), 1);
    EXPECT_EQ(harness.amx.error, AMX_ERR_NONE);
    EXPECT_EQ(destCells[4], 0);

    pawn_bindings::StringHandle mutView{destCells, 5};
    EXPECT_TRUE(static_cast<bool>(mutView));
    EXPECT_EQ(mutView.capacityCells(), 5u);
    etl::string<16> decoded;
    EXPECT_TRUE(mutView.read(decoded));
    EXPECT_EQ(decoded, etl::string_view(exactSlice));

    // Unpacked overflow bails out without partial writes and returns fit = 0
    (void)harness.writeTestString(0, "MakotoYuki", 0);
    const cell unpackTruncParams[] = {4 * sizeof(cell), srcAddr, 0, destAddr, 5};
    EXPECT_EQ(fmtThunk(&harness.amx, unpackTruncParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_NONE);
    EXPECT_TRUE(mutView.read(decoded));
    EXPECT_EQ(decoded, etl::string_view("ABCD"));

    // UTF-8 high bytes + packed exact fit (2 cells => max 7 bytes) and overflow bail-out
    (void)harness.writeTestString(0, "Caf\xC3\xA9!", 0); // 6 bytes
    const cell packedFitParams[] = {4 * sizeof(cell), srcAddr, 1, destAddr, 2};
    EXPECT_EQ(fmtThunk(&harness.amx, packedFitParams), 1);
    pawn_bindings::StringHandle packedMut{destCells, 2};
    EXPECT_TRUE(packedMut.read(decoded));
    EXPECT_EQ(decoded, etl::string_view("Caf\xC3\xA9!"));

    (void)harness.writeTestString(0, "12345678", 0); // 8 bytes > 7 packed limit
    const cell packedTruncParams[] = {4 * sizeof(cell), srcAddr, 1, destAddr, 2};
    EXPECT_EQ(fmtThunk(&harness.amx, packedTruncParams), 0);
    EXPECT_TRUE(packedMut.read(decoded));
    EXPECT_EQ(decoded, etl::string_view("Caf\xC3\xA9!"));

    (void)harness.writeTestString(0, "1234567", 0); // 7 bytes fits exactly in 2 packed cells
    EXPECT_EQ(fmtThunk(&harness.amx, packedFitParams), 1);
    EXPECT_TRUE(packedMut.read(decoded));
    EXPECT_EQ(decoded, etl::string_view("1234567"));

    // Bounded etl::istring read clears destination on error; span read writes bounded NUL prefix
    etl::string<4> tinyOut;
    EXPECT_FALSE(packedMut.read(tinyOut));
    EXPECT_TRUE(tinyOut.empty());

    char rawSmall[4]{};
    std::size_t rawLen = 99;
    EXPECT_FALSE(packedMut.read(rawSmall, rawLen));
    EXPECT_EQ(rawLen, 3u);
    EXPECT_STREQ(rawSmall, "123");

    destCells[0] = 'X';
    destCells[1] = 'Y'; // Unterminated inside capacityCells = 2
    EXPECT_FALSE(packedMut.read(decoded));
    EXPECT_TRUE(decoded.empty());

    packedMut.clear();
    EXPECT_TRUE(packedMut.read(decoded));
    EXPECT_TRUE(decoded.empty());

    // Direct non-null-terminated etl::string_view slice write & zero/null MutString safety
    const etl::string_view subSlice = etl::string_view("Tartarus!").substr(3, 4); // "taru"
    EXPECT_TRUE(mutView.write(subSlice, false));
    EXPECT_TRUE(mutView.read(decoded));
    EXPECT_EQ(decoded, etl::string_view("taru"));

    // Embedded NULs are rejected atomically without mutating VM cells (packed & unpacked)
    EXPECT_FALSE(mutView.write(etl::string_view("\0abc", 4), true));
    EXPECT_FALSE(mutView.write(etl::string_view("a\0bc", 4), false));
    EXPECT_TRUE(mutView.read(decoded));
    EXPECT_EQ(decoded, etl::string_view("taru"));

    const pawn_bindings::StringHandle nullMut{nullptr, 0};
    EXPECT_FALSE(static_cast<bool>(nullMut));
    EXPECT_EQ(nullMut.capacityCells(), 0u);
    nullMut.clear();
    EXPECT_EQ(nullMut.maxUnpackedLength(), 0u);
    EXPECT_EQ(nullMut.maxPackedLength(), 0u);
    EXPECT_FALSE(nullMut.write(subSlice, false));

    const pawn_bindings::StringHandle normalizedNull{nullptr, 16};
    EXPECT_FALSE(static_cast<bool>(normalizedNull));
    EXPECT_EQ(normalizedNull.capacityCells(), 0u);
    EXPECT_EQ(normalizedNull.maxUnpackedLength(), 0u);
    EXPECT_EQ(normalizedNull.maxPackedLength(), 0u);
    normalizedNull.clear();
    EXPECT_FALSE(normalizedNull.write(subSlice, false));

    const pawn_bindings::StringHandle normalizedZero{destCells, 0};
    EXPECT_FALSE(static_cast<bool>(normalizedZero));
    EXPECT_EQ(normalizedZero.capacityCells(), 0u);
    EXPECT_EQ(normalizedZero.maxUnpackedLength(), 0u);
    EXPECT_EQ(normalizedZero.maxPackedLength(), 0u);
    normalizedZero.clear();
    EXPECT_FALSE(normalizedZero.write(subSlice, false));

    // Reject maxCells <= 0 (AMX_ERR_PARAMS) and range spilling past hea into [hea, stk) (AMX_ERR_MEMACCESS)
    MockTracker::reset();
    harness.amx.error = AMX_ERR_NONE;
    const cell zeroCapParams[] = {4 * sizeof(cell), srcAddr, 0, destAddr, 0};
    EXPECT_EQ(fmtThunk(&harness.amx, zeroCapParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_PARAMS);
    EXPECT_FALSE(MockTracker::wasCalled);

    harness.amx.error = AMX_ERR_NONE;
    const cell overGapParams[] = {4 * sizeof(cell), srcAddr, 0, destAddr, 200};
    EXPECT_EQ(fmtThunk(&harness.amx, overGapParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_MEMACCESS);
    EXPECT_FALSE(MockTracker::wasCalled);
}

TEST(NativeBindingTest, CellArraySpansDynamicFixedAndMixedOffsets)
{
    AmxTestHarness harness;
    ASSERT_TRUE(harness.init());

    auto* cells = reinterpret_cast<cell*>(harness.dataPtr());
    auto addrOf = [](cell* ptr) -> cell { return static_cast<cell>(reinterpret_cast<std::uintptr_t>(ptr)); };

    // Layout inside kDataReserve (768 bytes = 192 cells):
    // [0..15] tag string, [32..34] fixedIn[3], [40..43] dynMut[4], [64..79] outMsg[16], [80] outSum
    const cell tagAddr = harness.writeTestString(0, "SyncOK", 0);
    cells[32] = 10;
    cells[33] = 20;
    cells[34] = 30;
    cells[40] = 1;
    cells[41] = 2;
    cells[42] = 3;
    cells[43] = 4;
    cells[80] = 0;

    constexpr AMX_NATIVE mixedThunk = pawn_bindings::bind<&mixedSpansAndBuffersFn>();
    const cell mixedParams[] = {
        7 * sizeof(cell),
        tagAddr,
        addrOf(&cells[32]),
        addrOf(&cells[40]),
        4,
        addrOf(&cells[64]),
        16,
        addrOf(&cells[80]),
    };
    EXPECT_EQ(mixedThunk(&harness.amx, mixedParams), 4);
    EXPECT_EQ(harness.amx.error, AMX_ERR_NONE);
    EXPECT_EQ(cells[40], 11);
    EXPECT_EQ(cells[41], 22);
    EXPECT_EQ(cells[42], 33);
    EXPECT_EQ(cells[43], 14);
    EXPECT_EQ(cells[80], (10 + 20 + 30) + (11 + 22 + 33 + 14));

    etl::string<16> outMsgText;
    EXPECT_TRUE((pawn_bindings::StringHandle{&cells[64], 16}.read(outMsgText)));
    EXPECT_EQ(outMsgText, etl::string_view("SyncOK"));

    // Empty dynamic span (count == 0) with valid VM address succeeds cleanly
    const cell emptySpanParams[] = {
        7 * sizeof(cell),
        tagAddr,
        addrOf(&cells[32]),
        addrOf(&cells[40]),
        0,
        addrOf(&cells[64]),
        16,
        addrOf(&cells[80]),
    };
    EXPECT_EQ(mixedThunk(&harness.amx, emptySpanParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_NONE);
    EXPECT_EQ(cells[80], 10 + 20 + 30);

    // Negative count raises AMX_ERR_PARAMS; integer-overflow count raises AMX_ERR_MEMACCESS
    MockTracker::reset();
    harness.amx.error = AMX_ERR_NONE;
    const cell negCountParams[] = {
        7 * sizeof(cell),
        tagAddr,
        addrOf(&cells[32]),
        addrOf(&cells[40]),
        -1,
        addrOf(&cells[64]),
        16,
        addrOf(&cells[80]),
    };
    EXPECT_EQ(mixedThunk(&harness.amx, negCountParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_PARAMS);
    EXPECT_FALSE(MockTracker::wasCalled);

    harness.amx.error = AMX_ERR_NONE;
    const cell hugeCountParams[] = {
        7 * sizeof(cell),
        tagAddr,
        addrOf(&cells[32]),
        addrOf(&cells[40]),
        0x40000001,
        addrOf(&cells[64]),
        16,
        addrOf(&cells[80]),
    };
    EXPECT_EQ(mixedThunk(&harness.amx, hugeCountParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_MEMACCESS);
    EXPECT_FALSE(MockTracker::wasCalled);

    // Empty span with bad address inside gap fails loudly
    harness.amx.error = AMX_ERR_NONE;
    const cell badZeroSpanParams[] = {
        7 * sizeof(cell),
        tagAddr,
        addrOf(&cells[32]),
        static_cast<cell>(reinterpret_cast<std::uintptr_t>(harness.dataPtr() + harness.amx.hea + 16)),
        0,
        addrOf(&cells[64]),
        16,
        addrOf(&cells[80]),
    };
    EXPECT_EQ(mixedThunk(&harness.amx, badZeroSpanParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_MEMACCESS);
    EXPECT_FALSE(MockTracker::wasCalled);

    // Fixed-size span (etl::span<cell, 3>) mutates in place & checks all 3 cells against amx->hea
    harness.amx.error = AMX_ERR_NONE;
    constexpr AMX_NATIVE fixedThunk = pawn_bindings::bind<&incrementFixed3Fn>();
    const cell fixedParams[] = {1 * sizeof(cell), addrOf(&cells[32])};
    EXPECT_EQ(fixedThunk(&harness.amx, fixedParams), 0);
    EXPECT_EQ(cells[32], 11);
    EXPECT_EQ(cells[33], 21);
    EXPECT_EQ(cells[34], 31);

    // Separate fixed & dynamic etl::span native check
    constexpr AMX_NATIVE etlSpanThunk = pawn_bindings::bind<&addEtlSpansFn>();
    cells[44] = 100;
    cells[45] = 200;
    const cell etlSpanParams[] = {3 * sizeof(cell), addrOf(&cells[32]), addrOf(&cells[44]), 2};
    EXPECT_EQ(etlSpanThunk(&harness.amx, etlSpanParams), (100 + 11) + (200 + 21));
    EXPECT_EQ(harness.amx.error, AMX_ERR_NONE);
    EXPECT_EQ(cells[44], 111);
    EXPECT_EQ(cells[45], 221);

    // Pre-existing AMX error is preserved rather than clobbered with AMX_ERR_PARAMS
    MockTracker::reset();
    harness.amx.error = AMX_ERR_NATIVE;
    EXPECT_EQ(fixedThunk(&harness.amx, etlSpanParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_NATIVE);
    EXPECT_FALSE(MockTracker::wasCalled);

    MockTracker::reset();
    harness.amx.error = AMX_ERR_NONE;
    auto* nearHea = reinterpret_cast<cell*>(harness.dataPtr() + harness.amx.hea - 2 * sizeof(cell));
    const cell overrunParams[] = {1 * sizeof(cell), addrOf(nearHea)};
    EXPECT_EQ(fixedThunk(&harness.amx, overrunParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_MEMACCESS);
    EXPECT_FALSE(MockTracker::wasCalled);

    // Per-call VM layout validation rejects uninit AMX & corrupted stk < hea even when count < minCount
    MockTracker::reset();
    AMX uninit{};
    EXPECT_EQ(mixedThunk(&uninit, negCountParams), 0);
    EXPECT_EQ(uninit.error, AMX_ERR_MEMACCESS);
    EXPECT_FALSE(MockTracker::wasCalled);

    harness.amx.error = AMX_ERR_NONE;
    const cell savedStk = harness.amx.stk;
    harness.amx.stk = harness.amx.hea - 16;
    EXPECT_EQ(mixedThunk(&harness.amx, negCountParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_MEMACCESS);
    EXPECT_FALSE(MockTracker::wasCalled);
    harness.amx.stk = savedStk;

    // Distinct signatures sharing kSharedDescs execute independently
    constexpr AMX_NATIVE sharedAThunk = pawn_bindings::bind<&sharedLayoutAFn>();
    constexpr AMX_NATIVE sharedBThunk = pawn_bindings::bind<&sharedLayoutBFn>();
    harness.amx.error = AMX_ERR_NONE;
    cells[46] = 0;
    cells[47] = 0;
    const cell sharedAParams[] = {3 * sizeof(cell), 3, tagAddr, addrOf(&cells[46])};
    EXPECT_EQ(sharedAThunk(&harness.amx, sharedAParams), 18); // "SyncOK" (6) * 3
    EXPECT_EQ(harness.amx.error, AMX_ERR_NONE);
    EXPECT_EQ(cells[46], 1);

    const cell sharedBParams[] = {3 * sizeof(cell), ae::q20_12_t{1.5}.raw_value(), tagAddr, addrOf(&cells[47])};
    EXPECT_EQ(sharedBThunk(&harness.amx, sharedBParams), ae::q20_12_t{9.0}.raw_value());
    EXPECT_EQ(harness.amx.error, AMX_ERR_NONE);
    EXPECT_EQ(cells[47], 6);

    // String-only & trailing-scalar variants share SHARED_STEPS with distinct UnpackSpec byte sizes
    constexpr AMX_NATIVE strOnlyThunk = pawn_bindings::bind<&stringOnlyFn>();
    constexpr AMX_NATIVE strPlusThunk = pawn_bindings::bind<&stringPlusTrailingScalarFn>();
    const cell strOnlyParams[] = {1 * sizeof(cell), tagAddr};
    const cell strPlusParams[] = {2 * sizeof(cell), tagAddr, 10};
    EXPECT_EQ(strOnlyThunk(&harness.amx, strOnlyParams), 6);
    EXPECT_EQ(harness.amx.error, AMX_ERR_NONE);
    EXPECT_EQ(strPlusThunk(&harness.amx, strPlusParams), 16);
    EXPECT_EQ(harness.amx.error, AMX_ERR_NONE);
    EXPECT_EQ(strPlusThunk(&harness.amx, strOnlyParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_PARAMS);
}

TEST(NativeBindingTest, OptionalAmxFirstParamSupportsPureAndUnpackedNatives)
{
    AmxTestHarness harness;
    ASSERT_TRUE(harness.init());

    MockTracker::reset();
    constexpr AMX_NATIVE voidNoAmxThunk = pawn_bindings::bind<&noAmxVoidFn>();
    const cell zeroParams[] = {0};
    EXPECT_EQ(voidNoAmxThunk(&harness.amx, zeroParams), 0);
    EXPECT_TRUE(MockTracker::wasCalled);
    EXPECT_EQ(harness.amx.error, AMX_ERR_NONE);

    MockTracker::reset();
    constexpr AMX_NATIVE addNoAmxThunk = pawn_bindings::bind<&noAmxAddFn>();
    const cell addParams[] = {2 * sizeof(cell), 12, ae::q20_12_t{7.0}.raw_value()};
    EXPECT_EQ(addNoAmxThunk(&harness.amx, addParams), 19);
    EXPECT_TRUE(MockTracker::wasCalled);
    EXPECT_EQ(harness.amx.error, AMX_ERR_NONE);

    // Strict arity check still raises AMX_ERR_PARAMS when AMX* is omitted
    MockTracker::reset();
    EXPECT_EQ(addNoAmxThunk(&harness.amx, zeroParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_PARAMS);
    EXPECT_FALSE(MockTracker::wasCalled);

    harness.amx.error = AMX_ERR_NONE;
    constexpr auto noAmxLambda = +[](int x, bool flag) { return flag ? x * 3 : x; };
    constexpr AMX_NATIVE lambdaThunk = pawn_bindings::bind<noAmxLambda>();
    const cell lambdaParams[] = {2 * sizeof(cell), 9, 1};
    EXPECT_EQ(lambdaThunk(&harness.amx, lambdaParams), 27);

    // Unpacked arguments + VM bounds checking work identically when target omits AMX*
    auto* cells = reinterpret_cast<cell*>(harness.dataPtr());
    auto addrOf = [](cell* ptr) -> cell { return static_cast<cell>(reinterpret_cast<std::uintptr_t>(ptr)); };
    const cell labelAddr = harness.writeTestString(0, "Party", 0);
    cells[16] = static_cast<cell>(TestMode::Idle);
    cells[17] = static_cast<cell>(TestMode::Explore);
    cells[18] = static_cast<cell>(TestMode::Battle);

    MockTracker::reset();
    constexpr AMX_NATIVE labelSpanThunk = pawn_bindings::bind<&noAmxStringAndFixedSpanFn>();
    const cell validParams[] = {2 * sizeof(cell), labelAddr, addrOf(&cells[16])};
    EXPECT_EQ(labelSpanThunk(&harness.amx, validParams), 8); // (0 + 1 + 2) + 5
    EXPECT_TRUE(MockTracker::wasCalled);
    EXPECT_EQ(MockTracker::firstString, "Party");

    MockTracker::reset();
    const cell badAddr = static_cast<cell>(reinterpret_cast<std::uintptr_t>(harness.dataPtr() + harness.amx.hea));
    const cell badParams[] = {2 * sizeof(cell), labelAddr, badAddr};
    EXPECT_EQ(labelSpanThunk(&harness.amx, badParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_MEMACCESS);
    EXPECT_FALSE(MockTracker::wasCalled);
}

TEST(NativeBindingTest, TypedCellSpanMarshallingIteratorsAndSubspans)
{
    AmxTestHarness harness;
    ASSERT_TRUE(harness.init());

    auto* cells = reinterpret_cast<cell*>(harness.dataPtr());
    auto addrOf = [](cell* ptr) -> cell { return static_cast<cell>(reinterpret_cast<std::uintptr_t>(ptr)); };

    // Layout: [0..2] TestMode[3], [8..11] q20_12_t[4], [16..18] bool[3]
    cells[0] = static_cast<cell>(TestMode::Idle);
    cells[1] = static_cast<cell>(TestMode::Idle);
    cells[2] = static_cast<cell>(TestMode::Explore);
    cells[8] = ae::q20_12_t{1.0}.raw_value();
    cells[9] = ae::q20_12_t{2.0}.raw_value();
    cells[10] = ae::q20_12_t{3.0}.raw_value();
    cells[11] = ae::q20_12_t{4.0}.raw_value();
    cells[16] = 1;
    cells[17] = 0;
    cells[18] = 1;

    constexpr AMX_NATIVE typedThunk = pawn_bindings::bind<&mutateTypedCellsFn>();
    const cell typedParams[] = {
        5 * sizeof(cell),
        addrOf(&cells[0]),
        addrOf(&cells[8]),
        4,
        addrOf(&cells[16]),
        3,
    };
    EXPECT_EQ(typedThunk(&harness.amx, typedParams), 2);
    EXPECT_EQ(harness.amx.error, AMX_ERR_NONE);
    EXPECT_EQ(pawn_bindings::fromCell<TestMode>(cells[0]), TestMode::Battle);
    EXPECT_EQ(pawn_bindings::fromCell<TestMode>(cells[1]), TestMode::Explore);
    EXPECT_EQ(pawn_bindings::fromCell<TestMode>(cells[2]), TestMode::Battle);
    EXPECT_EQ(pawn_bindings::fromCell<ae::q20_12_t>(cells[8]), ae::q20_12_t{3.5});
    EXPECT_EQ(pawn_bindings::fromCell<ae::q20_12_t>(cells[9]), ae::q20_12_t{2.0});
    EXPECT_EQ(pawn_bindings::fromCell<ae::q20_12_t>(cells[10]), ae::q20_12_t{5.5});
    EXPECT_EQ(pawn_bindings::fromCell<ae::q20_12_t>(cells[11]), ae::q20_12_t{4.0});

    // Random-access iteration, implicit const/dynamic conversion, first/last/subspan, and ranges support
    pawn_bindings::CellSpan<ae::q20_12_t> weightSpan{etl::span<cell>{&cells[8], 4}};
    pawn_bindings::CellSpan<const ae::q20_12_t> constWeights = weightSpan;
    EXPECT_EQ(weightSpan.end() - weightSpan.begin(), 4);
    EXPECT_EQ((weightSpan.begin() + 2)[1].get(), ae::q20_12_t{4.0});
    EXPECT_EQ(constWeights.first(2).size(), 2u);
    EXPECT_EQ(constWeights.last(2).get(0), ae::q20_12_t{5.5});
    EXPECT_EQ(constWeights.subspan(1, 2).get(1), ae::q20_12_t{5.5});

    std::ranges::fill(weightSpan.subspan(0, 2), ae::q20_12_t{9.0});
    std::ranges::copy(constWeights.subspan(0, 2), weightSpan.subspan(2, 2).begin());
    EXPECT_EQ(weightSpan.get(2), ae::q20_12_t{9.0});
    EXPECT_EQ(weightSpan.get(3), ae::q20_12_t{9.0});

    // Mutating std::ranges algorithms (`iter_swap`, `reverse`, `swap_ranges`), borrowed `find`, and views on CellSpan
    // Note: libstdc++ 13 `ranges::sort` / uneven `ranges::rotate` call `std::move(*it)` directly instead of
    // `ranges::iter_move`, which is incompatible with deleted `CellRef::operator=(const CellRef&) const`.
    std::array<cell, 5> sortableRaw{40, 10, 50, 20, 30};
    pawn_bindings::CellSpan<int> sortableSpan{etl::span<cell>{sortableRaw.data(), sortableRaw.size()}};
    std::ranges::iter_swap(sortableSpan.begin(), sortableSpan.begin() + 4);
    EXPECT_EQ(sortableRaw[0], 30);
    EXPECT_EQ(sortableRaw[4], 40);

    std::ranges::reverse(sortableSpan);
    EXPECT_EQ(sortableRaw[0], 40);
    EXPECT_EQ(sortableRaw[1], 20);
    EXPECT_EQ(sortableRaw[2], 50);
    EXPECT_EQ(sortableRaw[3], 10);
    EXPECT_EQ(sortableRaw[4], 30);

    std::ranges::swap_ranges(sortableSpan.first(2), sortableSpan.last(2));
    EXPECT_EQ(sortableRaw[0], 10);
    EXPECT_EQ(sortableRaw[1], 30);
    EXPECT_EQ(sortableRaw[3], 40);
    EXPECT_EQ(sortableRaw[4], 20);

    auto foundIt = std::ranges::find(sortableSpan.subspan(1, 3), 50);
    ASSERT_NE(foundIt, sortableSpan.subspan(1, 3).end());
    EXPECT_EQ((*foundIt).get(), 50);

    int viewSum = 0;
    for (int val : sortableSpan.subspan(1, 3) | std::views::take(2))
    {
        viewSum += val;
    }
    EXPECT_EQ(viewSum, 80); // 30 + 50

    // VM validation enforces AMX_ERR_PARAMS on negative count & AMX_ERR_MEMACCESS on region overflow
    harness.amx.error = AMX_ERR_NONE;
    const cell badCountParams[] = {5 * sizeof(cell), addrOf(&cells[0]), addrOf(&cells[8]), -1, addrOf(&cells[16]), 3};
    EXPECT_EQ(typedThunk(&harness.amx, badCountParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_PARAMS);

    harness.amx.error = AMX_ERR_NONE;
    const cell overHeaParams[] = {
        5 * sizeof(cell),
        static_cast<cell>(reinterpret_cast<std::uintptr_t>(harness.dataPtr() + harness.amx.hea - 2 * sizeof(cell))),
        addrOf(&cells[8]),
        4,
        addrOf(&cells[16]),
        3,
    };
    EXPECT_EQ(typedThunk(&harness.amx, overHeaParams), 0);
    EXPECT_EQ(harness.amx.error, AMX_ERR_MEMACCESS);

    // VmUnpacker::init rejects unaligned data pointers and negative hdr->dat before dereferencing cells
    constexpr AMX_NATIVE intRefThunk = pawn_bindings::bind<&swapIntsFn>();
    AMX unalignedAmx = harness.amx;
    unalignedAmx.data = harness.dataPtr() + 1;
    const cell swapOkParams[] = {2 * sizeof(cell), addrOf(&cells[0]), addrOf(&cells[8])};
    EXPECT_EQ(intRefThunk(&unalignedAmx, swapOkParams), 0);
    EXPECT_EQ(unalignedAmx.error, AMX_ERR_MEMACCESS);

    std::array<std::uint8_t, AmxTestHarness::kBufferSize> badHdrBuf = harness.buffer;
    auto* badHdr = reinterpret_cast<AMX_HEADER*>(badHdrBuf.data());
    badHdr->dat = -4;
    AMX negDatAmx = harness.amx;
    negDatAmx.base = badHdrBuf.data();
    negDatAmx.data = nullptr;
    EXPECT_EQ(intRefThunk(&negDatAmx, swapOkParams), 0);
    EXPECT_EQ(negDatAmx.error, AMX_ERR_MEMACCESS);
}

TEST(NativeBindingDeathTest, FatalOnInvalidCppPreconditions)
{
    AmxTestHarness harness;
    ASSERT_TRUE(harness.init());

    constexpr auto table = pawn_bindings::makeNativeTable(pawn_bindings::native<&voidNoArgsFn>("MockNative"));
    AMX uninitAmx{};
    EXPECT_DEATH((void)pawn_bindings::registerNatives(nullptr, table), "\\[FATAL\\]");
    EXPECT_DEATH((void)pawn_bindings::registerNatives(&uninitAmx, table), "\\[FATAL\\]");

    EXPECT_DEATH((void)pawn_bindings::CellRef<int>{nullptr}, "\\[FATAL\\]");

    constexpr AMX_NATIVE multiThunk = pawn_bindings::bind<&addMultiArgsFn>();
    constexpr AMX_NATIVE strOnlyThunk = pawn_bindings::bind<&stringOnlyFn>();
    const cell validMultiParams[] = {
        4 * sizeof(cell), 5, 1, static_cast<cell>(TestMode::Battle), ae::q20_12_t{4.0}.raw_value()};
    const cell validStrParams[] = {1 * sizeof(cell), harness.writeTestString(0, "OK", 0)};

    EXPECT_DEATH((void)multiThunk(nullptr, validMultiParams), "\\[FATAL\\]");
    EXPECT_DEATH((void)multiThunk(&harness.amx, nullptr), "\\[FATAL\\]");
    EXPECT_DEATH((void)strOnlyThunk(nullptr, validStrParams), "\\[FATAL\\]");
    EXPECT_DEATH((void)strOnlyThunk(&harness.amx, nullptr), "\\[FATAL\\]");

    // Pre-existing AMX error must not bypass null params check
    harness.amx.error = AMX_ERR_NATIVE;
    EXPECT_DEATH((void)multiThunk(&harness.amx, nullptr), "\\[FATAL\\]");
    harness.amx.error = AMX_ERR_NONE;

    // Direct unpackNativeArgs C++ contract checks (null steps, null strings, null slots)
    const pawn_bindings::detail::UnpackSpec nullStepsSpec{
        .steps = nullptr,
        .expectedBytes = sizeof(cell),
        .stepCount = 1,
    };
    pawn_bindings::detail::ArgSlot slot{};
    pawn_bindings::detail::DecodedPawnString decodedStr{};
    EXPECT_DEATH(
        (void)pawn_bindings::detail::unpackNativeArgs(&harness.amx, validStrParams, nullStepsSpec, &slot, &decodedStr),
        "\\[FATAL\\]");

    const pawn_bindings::detail::UnpackStep strStep{
        .kind = pawn_bindings::detail::UnpackArgKind::STRING_VIEW,
        .paramOffset = 1,
        .requiredCells = 0,
    };
    const pawn_bindings::detail::UnpackSpec strSpec{.steps = &strStep, .expectedBytes = sizeof(cell), .stepCount = 1};
    EXPECT_DEATH((void)pawn_bindings::detail::unpackNativeArgs(&harness.amx, validStrParams, strSpec, &slot, nullptr),
                 "\\[FATAL\\]");

    auto* cells = reinterpret_cast<cell*>(harness.dataPtr());
    const cell ptrParams[] = {1 * sizeof(cell), static_cast<cell>(reinterpret_cast<std::uintptr_t>(&cells[8]))};
    const pawn_bindings::detail::UnpackStep fixedStep{
        .kind = pawn_bindings::detail::UnpackArgKind::FIXED_CELLS,
        .paramOffset = 1,
        .requiredCells = 1,
    };
    const pawn_bindings::detail::UnpackSpec fixedSpec{
        .steps = &fixedStep, .expectedBytes = sizeof(cell), .stepCount = 1};
    EXPECT_DEATH((void)pawn_bindings::detail::unpackNativeArgs(&harness.amx, ptrParams, fixedSpec, nullptr, nullptr),
                 "\\[FATAL\\]");

    const cell countedParams[] = {2 * sizeof(cell), static_cast<cell>(reinterpret_cast<std::uintptr_t>(&cells[8])), 2};
    const pawn_bindings::detail::UnpackStep countedStep{
        .kind = pawn_bindings::detail::UnpackArgKind::COUNTED_CELLS,
        .paramOffset = 1,
        .requiredCells = 0,
    };
    const pawn_bindings::detail::UnpackSpec countedSpec{
        .steps = &countedStep, .expectedBytes = 2 * sizeof(cell), .stepCount = 1};
    EXPECT_DEATH(
        (void)pawn_bindings::detail::unpackNativeArgs(&harness.amx, countedParams, countedSpec, nullptr, nullptr),
        "\\[FATAL\\]");

    // CellSpan bounds precondition checks
    pawn_bindings::CellSpan<int> emptyCellSpan;
    EXPECT_DEATH((void)emptyCellSpan.get(0), "\\[FATAL\\]");
    EXPECT_DEATH(emptyCellSpan.set(0, 1), "\\[FATAL\\]");
    EXPECT_DEATH((void)emptyCellSpan[0], "\\[FATAL\\]");

    std::array<cell, 3> localCells{1, 2, 3};
    pawn_bindings::CellSpan<int, 3> fixedCellSpan{etl::span<cell, 3>{localCells.data(), 3}};
    EXPECT_DEATH((void)fixedCellSpan.get(3), "\\[FATAL\\]");
    EXPECT_DEATH(fixedCellSpan.set(3, 9), "\\[FATAL\\]");
    EXPECT_DEATH((void)fixedCellSpan[3], "\\[FATAL\\]");
    EXPECT_DEATH((void)fixedCellSpan.first(4), "\\[FATAL\\]");
    EXPECT_DEATH((void)fixedCellSpan.last(4), "\\[FATAL\\]");
    EXPECT_DEATH((void)fixedCellSpan.subspan(4), "\\[FATAL\\]");
    EXPECT_DEATH((void)fixedCellSpan.subspan(2, 2), "\\[FATAL\\]");
}
