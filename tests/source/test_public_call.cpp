/**
 * @file test_public_call.cpp
 * @brief Unit tests for C++23 C++ -> Pawn PublicCall heap handles, spans, PackedString, and fatal checks.
 */

#include "AmxTestHarness.hpp"
#include "scripting/PublicCall.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <etl/array.h>
#include <etl/span.h>
#include <etl/string.h>
#include <etl/string_view.h>
#include <gtest/gtest.h>
#include <string_view>

namespace
{

using pawn_test::AmxTestHarness;
using pawn_test::TestMode;

// Compile-time checks for C++ -> Pawn ScriptPushArg & handle properties
static_assert(pawn_bindings::ScriptPushArg<int>);
static_assert(pawn_bindings::ScriptPushArg<const char (&)[6]>);
static_assert(pawn_bindings::ScriptPushArg<etl::string_view>);
static_assert(pawn_bindings::ScriptPushArg<etl::string<32>&>);
static_assert(pawn_bindings::ScriptPushArg<etl::string<32>>);
static_assert(pawn_bindings::ScriptPushArg<pawn_bindings::PackedString>);
static_assert(pawn_bindings::ScriptPushArg<etl::span<const cell>>);
static_assert(pawn_bindings::ScriptPushArg<etl::span<const cell, 4>>);
static_assert(pawn_bindings::ScriptPushArg<pawn_bindings::HeapValue<int>&>);
static_assert(pawn_bindings::ScriptPushArg<pawn_bindings::HeapArray&>);
static_assert(pawn_bindings::ScriptPushArg<pawn_bindings::HeapString&>);
static_assert(!pawn_bindings::ScriptPushArg<const char*>);
static_assert(!pawn_bindings::ScriptPushArg<char*>);
static_assert(!pawn_bindings::ScriptPushArg<char (&)[6]>);
static_assert(!pawn_bindings::ScriptPushArg<char (&&)[6]>);
static_assert(!pawn_bindings::ScriptPushArg<std::string_view>);
static_assert(!pawn_bindings::ScriptPushArg<etl::span<cell>>);
static_assert(!pawn_bindings::ScriptPushArg<etl::span<cell, 4>>);
static_assert(!pawn_bindings::ScriptPushArg<const pawn_bindings::HeapArray&>);
static_assert(!pawn_bindings::ScriptPushArg<pawn_bindings::HeapValue<int>>);
static_assert(!pawn_bindings::ScriptPushArg<pawn_bindings::HeapArray>);
static_assert(!pawn_bindings::ScriptPushArg<pawn_bindings::HeapString>);

static_assert(!std::is_copy_constructible_v<pawn_bindings::HeapMark>);
static_assert(!std::is_copy_assignable_v<pawn_bindings::HeapMark>);
static_assert(std::is_move_constructible_v<pawn_bindings::HeapMark>);
static_assert(std::is_move_assignable_v<pawn_bindings::HeapMark>);
static_assert(sizeof(pawn_bindings::HeapMark) == 2 * sizeof(void*));
static_assert(!std::is_copy_constructible_v<pawn_bindings::detail::HeapSlot>);
static_assert(!std::is_copy_assignable_v<pawn_bindings::detail::HeapSlot>);
static_assert(std::is_move_constructible_v<pawn_bindings::detail::HeapSlot>);
static_assert(std::is_move_assignable_v<pawn_bindings::detail::HeapSlot>);
static_assert(std::is_trivially_destructible_v<pawn_bindings::detail::HeapSlot>);
static_assert(!std::is_copy_constructible_v<pawn_bindings::HeapValue<int>>);
static_assert(!std::is_copy_assignable_v<pawn_bindings::HeapValue<int>>);
static_assert(std::is_move_constructible_v<pawn_bindings::HeapValue<int>>);
static_assert(std::is_move_assignable_v<pawn_bindings::HeapValue<int>>);
static_assert(!std::is_copy_constructible_v<pawn_bindings::HeapArray>);
static_assert(!std::is_copy_assignable_v<pawn_bindings::HeapArray>);
static_assert(std::is_move_constructible_v<pawn_bindings::HeapArray>);
static_assert(std::is_move_assignable_v<pawn_bindings::HeapArray>);
static_assert(!std::is_copy_constructible_v<pawn_bindings::HeapString>);
static_assert(!std::is_copy_assignable_v<pawn_bindings::HeapString>);
static_assert(std::is_move_constructible_v<pawn_bindings::HeapString>);
static_assert(std::is_move_assignable_v<pawn_bindings::HeapString>);
static_assert(std::is_trivially_destructible_v<pawn_bindings::PackedString>);
static_assert(sizeof(pawn_bindings::PackedString) == sizeof(etl::string_view));
static_assert(sizeof(pawn_bindings::HeapValue<int>) == sizeof(cell*));
static_assert(sizeof(pawn_bindings::HeapArray) == sizeof(std::size_t) + sizeof(cell*));
static_assert(sizeof(pawn_bindings::HeapString) == sizeof(std::size_t) + sizeof(cell*));
static_assert(pawn_bindings::ScriptOutputHandle<pawn_bindings::HeapValue<int>>);
static_assert(pawn_bindings::ScriptOutputHandle<pawn_bindings::HeapValue<int>&>);
static_assert(pawn_bindings::ScriptOutputHandle<pawn_bindings::HeapArray&>);
static_assert(pawn_bindings::ScriptOutputHandle<pawn_bindings::HeapString&>);
static_assert(!pawn_bindings::ScriptOutputHandle<int>);
static_assert(!pawn_bindings::ScriptOutputHandle<etl::string_view>);
static_assert(!pawn_bindings::ScriptOutputHandle<pawn_bindings::PackedString>);
static_assert(!pawn_bindings::ScriptOutputHandle<etl::span<const cell>>);
static_assert(pawn_bindings::ScriptReturn<void>);
static_assert(pawn_bindings::ScriptReturn<int>);
static_assert(sizeof(pawn_bindings::detail::PushValue) == 3 * sizeof(void*));

} // namespace

TEST(PublicCallTest, PushArgsReverseOrderAndHeapMarkRelease)
{
    AmxTestHarness harness;
    ASSERT_TRUE(harness.init());

    // Zero args returns empty HeapMark
    auto emptyMark = pawn_bindings::pushArgs(&harness.amx);
    EXPECT_TRUE(emptyMark.empty());

    const cell initialHea = harness.amx.hea;
    const cell initialStk = harness.amx.stk;
    const int initialParamCount = harness.amx.paramcount;

    // Push mixed primitives and ETL strings (UTF-8 high bytes + empty string + etl::string_view + etl::string<160>)
    const etl::string<160> longMsg(150, 'X');
    const etl::string_view etlStr("EtlView");
    const etl::string_view slicedSv = etl::string_view("HelloWorld").substr(0, 5);
    const etl::string_view emptySv{};
    auto mark = pawn_bindings::pushArgs(
        &harness.amx, 42, TestMode::Explore, ae::q20_12_t{2.5}, "Caf\xC3\xA9", slicedSv, etlStr, emptySv, longMsg);
    EXPECT_FALSE(mark.empty());
    EXPECT_GT(harness.amx.hea, initialHea);
    EXPECT_EQ(harness.amx.stk, initialStk - static_cast<cell>(8 * sizeof(cell)));
    EXPECT_EQ(harness.amx.paramcount, initialParamCount + 8);

    const std::uint8_t* data = harness.dataPtr();
    auto readStackAt = [&](std::size_t slotIndex) -> cell
    {
        cell val = 0;
        std::memcpy(&val, data + harness.amx.stk + slotIndex * sizeof(cell), sizeof(cell));
        return val;
    };

    EXPECT_EQ(readStackAt(0), 42);
    EXPECT_EQ(readStackAt(1), 1);
    EXPECT_EQ(readStackAt(2), ae::q20_12_t{2.5}.raw_value());

    // UTF-8 high bytes must be zero-extended in unpacked cells, not sign-extended
    const auto* utf8Cells = reinterpret_cast<const cell*>(data + readStackAt(3));
    EXPECT_EQ(utf8Cells[0], 'C');
    EXPECT_EQ(utf8Cells[3], 0xC3);
    EXPECT_EQ(utf8Cells[4], 0xA9);
    EXPECT_EQ(utf8Cells[5], 0);

    char readBuf[200]{};
    amx_GetString(readBuf, reinterpret_cast<const cell*>(data + readStackAt(4)), 0, sizeof(readBuf));
    EXPECT_STREQ(readBuf, "Hello");

    amx_GetString(readBuf, reinterpret_cast<const cell*>(data + readStackAt(5)), 0, sizeof(readBuf));
    EXPECT_STREQ(readBuf, "EtlView");

    amx_GetString(readBuf, reinterpret_cast<const cell*>(data + readStackAt(6)), 0, sizeof(readBuf));
    EXPECT_STREQ(readBuf, "");

    amx_GetString(readBuf, reinterpret_cast<const cell*>(data + readStackAt(7)), 0, sizeof(readBuf));
    EXPECT_EQ(etl::string_view(readBuf), etl::string_view(longMsg));

    mark.release();
    EXPECT_TRUE(mark.empty());
    EXPECT_EQ(harness.amx.hea, initialHea);
}

TEST(PublicCallTest, PushArgsSpansAndMutableHeapHandlesRoundTrip)
{
    AmxTestHarness harness;
    ASSERT_TRUE(harness.init());

    const cell initialHea = harness.amx.hea;
    const cell initialStk = harness.amx.stk;
    const int initialParamCount = harness.amx.paramcount;

    const std::array<cell, 3> stdInput{10, 20, 30};
    const etl::array<cell, 2> etlInput{40, 50};
    const etl::span<const cell> emptyInput{};
    const etl::string<32> etlOwned{"Orpheus"};

    pawn_bindings::HeapValue<TestMode> outMode;
    pawn_bindings::HeapValue<ae::q20_12_t> outFixed;
    EXPECT_FALSE(outMode.valid());
    EXPECT_EQ(outMode.get(), TestMode{});
    EXPECT_EQ(static_cast<TestMode>(outMode), TestMode{});
    EXPECT_FALSE(outFixed.valid());
    EXPECT_EQ(outFixed.get(), ae::q20_12_t{});

    pawn_bindings::HeapArray outArr(3);
    pawn_bindings::HeapString outUnpackedStr(12);
    pawn_bindings::HeapString outPackedStr(3);
    EXPECT_EQ(outUnpackedStr.capacityCells(), 12u);
    EXPECT_EQ(outUnpackedStr.maxUnpackedLength(), 11u);
    EXPECT_EQ(outUnpackedStr.maxPackedLength(), 47u);
    EXPECT_EQ(outPackedStr.capacityCells(), 3u);
    EXPECT_EQ(outPackedStr.maxUnpackedLength(), 2u);
    EXPECT_EQ(outPackedStr.maxPackedLength(), 11u);

    const pawn_bindings::HeapString zeroCapStr(0);
    EXPECT_EQ(zeroCapStr.capacityCells(), 0u);
    EXPECT_EQ(zeroCapStr.maxUnpackedLength(), 0u);
    EXPECT_EQ(zeroCapStr.maxPackedLength(), 0u);

    auto mark = pawn_bindings::pushArgs(&harness.amx,
                                        etlOwned,
                                        etl::span<const cell>(stdInput),
                                        etl::span<const cell>(etlInput),
                                        emptyInput,
                                        outMode,
                                        outFixed,
                                        outArr,
                                        outUnpackedStr,
                                        static_cast<cell>(outUnpackedStr.capacityCells()),
                                        outPackedStr,
                                        static_cast<cell>(outPackedStr.capacityCells()));
    EXPECT_FALSE(mark.empty());
    EXPECT_TRUE(outMode.valid());
    EXPECT_TRUE(outFixed.valid());
    EXPECT_TRUE(outArr.valid());
    EXPECT_TRUE(outUnpackedStr.valid());
    EXPECT_TRUE(outPackedStr.valid());

    // All output handles are zero-initialized on the VM heap
    EXPECT_EQ(outMode.get(), TestMode::Idle);
    EXPECT_EQ(outFixed.get(), ae::q20_12_t{0});
    EXPECT_EQ(outArr.cellCount(), 3u);
    EXPECT_EQ(outArr.cells()[0], 0);
    EXPECT_EQ(outArr.cells()[1], 0);
    EXPECT_EQ(outArr.cells()[2], 0);

    etl::string<32> readText;
    EXPECT_TRUE(outUnpackedStr.read(readText));
    EXPECT_TRUE(readText.empty());
    EXPECT_TRUE(outPackedStr.read(readText));
    EXPECT_TRUE(readText.empty());

    // Verify pushed stack slots point to copied read-only arrays & string
    const std::uint8_t* data = harness.dataPtr();
    auto readStackAt = [&](std::size_t slotIndex) -> cell
    {
        cell val = 0;
        std::memcpy(&val, data + harness.amx.stk + slotIndex * sizeof(cell), sizeof(cell));
        return val;
    };

    const auto* pushedStdArr = reinterpret_cast<const cell*>(data + readStackAt(1));
    EXPECT_EQ(pushedStdArr[0], 10);
    EXPECT_EQ(pushedStdArr[2], 30);

    const auto* pushedEtlArr = reinterpret_cast<const cell*>(data + readStackAt(2));
    EXPECT_EQ(pushedEtlArr[0], 40);
    EXPECT_EQ(pushedEtlArr[1], 50);

    const auto* pushedEmptyArr = reinterpret_cast<const cell*>(data + readStackAt(3));
    EXPECT_LT(reinterpret_cast<const std::uint8_t*>(pushedEmptyArr) - data, harness.amx.hea);
    EXPECT_EQ(*pushedEmptyArr, 0);

    EXPECT_EQ(readStackAt(8), 12);
    EXPECT_EQ(readStackAt(10), 3);

    // Simulate Pawn public mutating VM heap buffers directly via their relative VM data offsets
    auto* mutData = harness.dataPtr();
    auto vmPtrAt = [&](std::size_t slotIndex) -> cell*
    { return reinterpret_cast<cell*>(mutData + readStackAt(slotIndex)); };
    *vmPtrAt(4) = static_cast<cell>(TestMode::Battle);
    *vmPtrAt(5) = ae::q20_12_t{9.5}.raw_value();
    cell* vmOutArr = vmPtrAt(6);
    vmOutArr[0] = 100;
    vmOutArr[2] = 300;
    amx_SetString(vmPtrAt(7), "Tartarus", 0, 0, 12);
    amx_SetString(vmPtrAt(9), "Velvet", 1, 0, 3);

    // Read mutated outputs BEFORE releasing HeapMark
    EXPECT_EQ(static_cast<TestMode>(outMode), TestMode::Battle);
    EXPECT_EQ(outFixed.get(), ae::q20_12_t{9.5});
    EXPECT_EQ(outArr.cells()[0], 100);
    EXPECT_EQ(outArr.cells()[1], 0);
    EXPECT_EQ(outArr.cells()[2], 300);
    EXPECT_TRUE(outUnpackedStr.read(readText));
    EXPECT_EQ(readText, etl::string_view("Tartarus"));
    EXPECT_TRUE(outPackedStr.read(readText));
    EXPECT_EQ(readText, etl::string_view("Velvet"));

    char rawSmall[4]{};
    std::size_t rawLen = 99;
    EXPECT_FALSE(outPackedStr.read(rawSmall, rawLen));
    EXPECT_EQ(rawLen, 3u);
    EXPECT_STREQ(rawSmall, "Vel");

    mark.release();
    EXPECT_TRUE(mark.empty());
    EXPECT_EQ(harness.amx.hea, initialHea);

    // Opt-in PackedString saves AMX heap (~4x vs unpacked) and decodes via AMX/HeapString readers
    harness.amx.stk = initialStk;
    harness.amx.paramcount = initialParamCount;
    const etl::string<40> longPacked{"Persona 3 Dual Packed Input String!"}; // 35 chars -> 35/4 + 1 = 9 cells
    auto packedMark =
        pawn_bindings::pushArgs(&harness.amx,
                                pawn_bindings::PackedString{longPacked},
                                pawn_bindings::PackedString{"Caf\xC3\xA9"}, // 5 bytes -> 5/4 + 1 = 2 cells
                                pawn_bindings::PackedString{"ABCD"},        // 4 bytes -> 4/4 + 1 = 2 cells
                                pawn_bindings::PackedString{"A"}, // 1 byte -> 1/4 + 1 = 1 cell (> UNPACKEDMAX)
                                pawn_bindings::PackedString{""}); // 0 bytes -> 0/4 + 1 = 1 cell
    EXPECT_FALSE(packedMark.empty());
    const std::size_t expectedCells =
        (35u / sizeof(cell) + 1u) + (5u / sizeof(cell) + 1u) + (4u / sizeof(cell) + 1u) + 1u + 1u;
    EXPECT_EQ(harness.amx.hea - initialHea, static_cast<cell>(expectedCells * sizeof(cell)));

    auto* relPtr0 = reinterpret_cast<cell*>(mutData + readStackAt(0));
    auto* relPtr1 = reinterpret_cast<cell*>(mutData + readStackAt(1));
    const auto* relPtr3 = reinterpret_cast<const cell*>(data + readStackAt(3));
    EXPECT_GT(static_cast<ucell>(*relPtr0), static_cast<ucell>(UNPACKEDMAX));
    EXPECT_GT(static_cast<ucell>(*relPtr3), static_cast<ucell>(UNPACKEDMAX));

    char packedRead[64]{};
    amx_GetString(packedRead, relPtr0, 0, sizeof(packedRead));
    EXPECT_EQ(etl::string_view(packedRead), etl::string_view(longPacked));
    amx_GetString(packedRead, relPtr1, 0, sizeof(packedRead));
    EXPECT_STREQ(packedRead, "Caf\xC3\xA9");
    amx_GetString(packedRead, relPtr3, 0, sizeof(packedRead));
    EXPECT_STREQ(packedRead, "A");

    packedMark.release();
    EXPECT_EQ(harness.amx.hea, initialHea);

    // Multi-cell packed HeapString::read() and 1-cell HeapString edge case
    harness.amx.stk = initialStk;
    harness.amx.paramcount = initialParamCount;
    pawn_bindings::HeapString oneCellOut(1);
    EXPECT_EQ(oneCellOut.maxUnpackedLength(), 0u);
    EXPECT_EQ(oneCellOut.maxPackedLength(), 3u);
    pawn_bindings::HeapString packedHeapReadStr(9);
    auto packedReadMark = pawn_bindings::pushArgs(&harness.amx, oneCellOut, packedHeapReadStr);
    EXPECT_FALSE(packedReadMark.empty());

    EXPECT_TRUE(oneCellOut.read(readText));
    EXPECT_TRUE(readText.empty());

    amx_SetString(vmPtrAt(1), longPacked.c_str(), 1, 0, 9);
    etl::string<40> decodedLong;
    EXPECT_TRUE(packedHeapReadStr.read(decodedLong));
    EXPECT_EQ(decodedLong, longPacked);

    packedReadMark.release();
    EXPECT_EQ(harness.amx.hea, initialHea);

    // Pre-dirtied VM heap cells are cleanly zero-filled across HeapValue, HeapArray, and HeapString
    harness.amx.stk = initialStk;
    harness.amx.paramcount = initialParamCount;
    std::memset(mutData + initialHea, 0x55, 16 * sizeof(cell));
    pawn_bindings::HeapValue<int> dirtiedVal;
    pawn_bindings::HeapArray dirtiedArr(4);
    pawn_bindings::HeapString dirtiedStr(5);
    auto dirtyMark = pawn_bindings::pushArgs(&harness.amx, dirtiedVal, dirtiedArr, dirtiedStr);
    EXPECT_FALSE(dirtyMark.empty());

    EXPECT_EQ(dirtiedVal.get(), 0);
    for (const cell val : dirtiedArr.cells())
    {
        EXPECT_EQ(val, 0);
    }
    const auto* dirtiedStrCells = vmPtrAt(2);
    for (std::size_t i = 0; i < 5; ++i)
    {
        EXPECT_EQ(dirtiedStrCells[i], 0);
    }
    etl::string<16> emptyAfterZeroInit;
    EXPECT_TRUE(dirtiedStr.read(emptyAfterZeroInit));
    EXPECT_TRUE(emptyAfterZeroInit.empty());

    dirtyMark.release();
    EXPECT_EQ(harness.amx.hea, initialHea);
}

TEST(PublicCallTest, HeapMarkRaiiMoveClearAndMoveOnlyHandles)
{
    AmxTestHarness harness;
    ASSERT_TRUE(harness.init());

    const cell initialHea = harness.amx.hea;
    const cell initialStk = harness.amx.stk;

    // Scope exit automatically releases VM heap allocations via ~HeapMark()
    {
        pawn_bindings::HeapValue<int> scopedVal;
        pawn_bindings::HeapArray scopedArr(4);
        pawn_bindings::HeapString scopedStr(8);
        auto scopedMark = pawn_bindings::pushArgs(&harness.amx, scopedVal, scopedArr, scopedStr, "Scoped");
        EXPECT_FALSE(scopedMark.empty());
        EXPECT_GT(harness.amx.hea, initialHea);
        EXPECT_TRUE(scopedVal.valid());
        EXPECT_TRUE(scopedArr.valid());
        EXPECT_TRUE(scopedStr.valid());
    }
    EXPECT_EQ(harness.amx.hea, initialHea);

    // Move construction & move assignment into an empty or released HeapMark transfer ownership cleanly
    harness.amx.stk = initialStk;
    pawn_bindings::HeapMark outerMark = pawn_bindings::pushArgs(&harness.amx, etl::string_view("First"));
    const cell afterFirstHea = harness.amx.hea;
    EXPECT_GT(afterFirstHea, initialHea);

    pawn_bindings::HeapMark movedMark(std::move(outerMark));
    EXPECT_TRUE(outerMark.empty());
    EXPECT_FALSE(movedMark.empty());
    EXPECT_EQ(harness.amx.hea, afterFirstHea);

    movedMark.release();
    EXPECT_TRUE(movedMark.empty());
    EXPECT_EQ(harness.amx.hea, initialHea);

    movedMark = pawn_bindings::pushArgs(&harness.amx, etl::string_view("Second"));
    EXPECT_FALSE(movedMark.empty());
    const cell expectedSecondOnly =
        initialHea + static_cast<cell>(pawn_bindings::detail::stringCellCount(6, false) * sizeof(cell));
    EXPECT_EQ(harness.amx.hea, expectedSecondOnly);
    movedMark.release();
    EXPECT_TRUE(movedMark.empty());
    EXPECT_EQ(harness.amx.hea, initialHea);

    // clear() detaches VM metadata without releasing heap memory, keeping ~HeapMark() safe after VM teardown
    harness.amx.stk = initialStk;
    std::uint8_t* const savedBase = harness.amx.base;
    {
        auto clearedMark = pawn_bindings::pushArgs(&harness.amx, etl::string_view("Cleared"));
        EXPECT_FALSE(clearedMark.empty());
        const cell bumpedHea = harness.amx.hea;
        clearedMark.clear();
        EXPECT_TRUE(clearedMark.empty());
        EXPECT_EQ(harness.amx.hea, bumpedHea);
        harness.amx.base = nullptr;
    }
    harness.amx.base = savedBase;
    harness.amx.hea = initialHea;
    harness.amx.stk = initialStk;

    // Moving HeapValue / HeapArray / HeapString clears moved-from state cleanly
    pawn_bindings::HeapValue<int> srcVal;
    pawn_bindings::HeapArray srcArr(3);
    pawn_bindings::HeapString srcStr(6);
    auto handleMark = pawn_bindings::pushArgs(&harness.amx, srcVal, srcArr, srcStr);
    EXPECT_TRUE(srcVal.valid());
    EXPECT_TRUE(srcArr.valid());
    EXPECT_TRUE(srcStr.valid());

    pawn_bindings::HeapValue<int> dstVal = std::move(srcVal);
    pawn_bindings::HeapArray dstArr = std::move(srcArr);
    pawn_bindings::HeapString dstStr = std::move(srcStr);
    EXPECT_FALSE(srcVal.valid());
    EXPECT_FALSE(srcArr.valid());
    EXPECT_EQ(srcArr.cellCount(), 0u);
    EXPECT_TRUE(srcArr.cells().empty());
    EXPECT_FALSE(srcStr.valid());
    EXPECT_EQ(srcStr.capacityCells(), 0u);
    EXPECT_TRUE(dstVal.valid());
    EXPECT_TRUE(dstArr.valid());
    EXPECT_EQ(dstArr.cellCount(), 3u);
    EXPECT_TRUE(dstStr.valid());
    EXPECT_EQ(dstStr.capacityCells(), 6u);
    handleMark.release();
    EXPECT_EQ(harness.amx.hea, initialHea);
}

TEST(PublicCallDeathTest, FatalOnInvalidCppPreconditions)
{
    AmxTestHarness harness;
    ASSERT_TRUE(harness.init());

    // Empty HeapMark::release() remains a safe no-op
    pawn_bindings::HeapMark emptyMark{};
    emptyMark.release();
    EXPECT_TRUE(emptyMark.empty());

    // Null or uninitialized AMX and corrupted stk < hea fail fast via LogSeverity::FATAL
    EXPECT_DEATH((void)pawn_bindings::pushArgs(nullptr), "\\[FATAL\\]");
    AMX uninit{};
    EXPECT_DEATH((void)pawn_bindings::pushArgs(&uninit), "\\[FATAL\\]");

    const cell savedStk = harness.amx.stk;
    harness.amx.stk = harness.amx.hea - 16;
    EXPECT_DEATH((void)pawn_bindings::pushArgs(&harness.amx, etl::string_view("FailLayout")), "\\[FATAL\\]");
    harness.amx.stk = savedStk;

    // Zero-capacity output handles fail fast when pushed
    pawn_bindings::HeapArray zeroOutArr(0);
    pawn_bindings::HeapString zeroOutStr(0);
    EXPECT_DEATH((void)pawn_bindings::pushArgs(&harness.amx, zeroOutArr), "\\[FATAL\\]");
    EXPECT_DEATH((void)pawn_bindings::pushArgs(&harness.amx, zeroOutStr), "\\[FATAL\\]");

    // Null data with non-zero length on spans or strings fails fast
    const etl::span<const cell> nullNonEmptySpan{static_cast<const cell*>(nullptr), 5};
    const etl::string_view nullNonEmptySv(static_cast<const char*>(nullptr), 5);
    EXPECT_DEATH((void)pawn_bindings::pushArgs(&harness.amx, nullNonEmptySpan), "\\[FATAL\\]");
    EXPECT_DEATH((void)pawn_bindings::pushArgs(&harness.amx, nullNonEmptySv), "\\[FATAL\\]");
    EXPECT_DEATH((void)pawn_bindings::pushArgs(&harness.amx, pawn_bindings::PackedString{nullNonEmptySv}),
                 "\\[FATAL\\]");

    // Embedded NUL bytes in unpacked or packed strings fail fast
    EXPECT_DEATH((void)pawn_bindings::pushArgs(&harness.amx, etl::string_view("\0abc", 4)), "\\[FATAL\\]");
    EXPECT_DEATH((void)pawn_bindings::pushArgs(&harness.amx, pawn_bindings::PackedString{etl::string_view("\0abc", 4)}),
                 "\\[FATAL\\]");
    EXPECT_DEATH((void)pawn_bindings::pushArgs(&harness.amx, pawn_bindings::PackedString{etl::string_view("hi\0!", 4)}),
                 "\\[FATAL\\]");

    // Releasing a non-empty HeapMark after its originating AMX becomes uninitialized fails fast
    auto mark = pawn_bindings::pushArgs(&harness.amx, etl::string_view("LiveMark"));
    EXPECT_FALSE(mark.empty());
    EXPECT_DEATH(mark = pawn_bindings::pushArgs(&harness.amx, etl::string_view("OverwriteLive")), "\\[FATAL\\]");
    std::uint8_t* const savedBase = harness.amx.base;
    harness.amx.base = nullptr;
    EXPECT_DEATH(mark.release(), "\\[FATAL\\]");
    harness.amx.base = savedBase;
    mark.release();
    EXPECT_TRUE(mark.empty());
}

TEST(PublicCallDeathTest, FatalOnVmHeapAndStackExhaustion)
{
    AmxTestHarness harness;
    ASSERT_TRUE(harness.init());

    // Excess cell count exceeding stack/heap headroom terminates fatally in allotCells pre-check
    const etl::string<1008> hugeMsg(1000, 'Z');
    EXPECT_DEATH((void)pawn_bindings::pushArgs(&harness.amx, hugeMsg, etl::string_view("AllocatedFirst")),
                 "\\[FATAL\\]");

    pawn_bindings::HeapString hugeOutStr(1000);
    pawn_bindings::HeapValue<int> smallOutVal;
    pawn_bindings::HeapArray smallOutArr(4);
    EXPECT_DEATH((void)pawn_bindings::pushArgs(&harness.amx, hugeOutStr, smallOutVal, smallOutArr), "\\[FATAL\\]");

    // Boundary exhaustion at AMX STKMARGIN (16 cells = 64 bytes) inside amx_Allot terminates fatally
    const cell savedStk = harness.amx.stk;
    harness.amx.stk = harness.amx.hea + static_cast<cell>(16 * sizeof(cell));
    pawn_bindings::HeapArray oneCellOut(1);
    EXPECT_DEATH((void)pawn_bindings::pushArgs(&harness.amx, oneCellOut), "\\[FATAL\\]");

    // Stack exhaustion when pushing a scalar inside amx_Push (< STKMARGIN remaining) terminates fatally
    harness.amx.stk = harness.amx.hea + static_cast<cell>(15 * sizeof(cell));
    EXPECT_DEATH((void)pawn_bindings::pushArgs(&harness.amx, 42), "\\[FATAL\\]");

    // Multi-argument mid-push exhaustion after an earlier push shrinks remaining headroom terminates fatally
    harness.amx.stk = harness.amx.hea + static_cast<cell>(16 * sizeof(cell));
    EXPECT_DEATH((void)pawn_bindings::pushArgs(&harness.amx, 1, 2), "\\[FATAL\\]");

    harness.amx.stk = harness.amx.hea + static_cast<cell>(17 * sizeof(cell));
    EXPECT_DEATH((void)pawn_bindings::pushArgs(&harness.amx, oneCellOut, 2), "\\[FATAL\\]");
    harness.amx.stk = savedStk;
}
