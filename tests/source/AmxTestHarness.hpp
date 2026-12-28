/**
 * @file AmxTestHarness.hpp
 * @brief Shared AMX VM fixture and test enums for Pawn scripting unit tests.
 */

#pragma once

#include <amx.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <etl/string_view.h>

namespace pawn_test
{

enum class TestMode : std::uint8_t
{
    Idle = 0,
    Explore = 1,
    Battle = 2
};

enum UnscopedColor
{
    ColorRed = 10,
    ColorBlue = 20
};

/**
 * @brief Minimal initialized AMX virtual machine instance in static buffer.
 */
struct AmxTestHarness
{
    static constexpr std::size_t kDataReserve = 768;
    static constexpr std::size_t kStpSize = 3072;
    static constexpr std::size_t kBufferSize = 4096;

    alignas(cell) std::array<std::uint8_t, kBufferSize> buffer{};
    AMX amx{};

    bool init(etl::string_view nativeStubName = {})
    {
        buffer.fill(0);
        std::memset(&amx, 0, sizeof(amx));

        constexpr std::uint32_t publicsOffset = sizeof(AMX_HEADER);
        constexpr std::uint32_t nativesOffset = publicsOffset;
        const std::uint32_t librariesOffset =
            nativesOffset + (nativeStubName.empty() ? 0u : static_cast<std::uint32_t>(sizeof(AMX_FUNCSTUB)));
        const std::uint32_t nametableOffset = librariesOffset;
        const std::uint32_t stubNameOffset = nametableOffset + static_cast<std::uint32_t>(sizeof(std::uint16_t));
        const std::uint32_t unalignedEnd =
            stubNameOffset + (nativeStubName.empty() ? 0u : static_cast<std::uint32_t>(nativeStubName.size() + 1));
        const std::uint32_t codOffset = (unalignedEnd + static_cast<std::uint32_t>(sizeof(cell) - 1)) &
                                        ~static_cast<std::uint32_t>(sizeof(cell) - 1);
        const std::uint32_t datOffset = codOffset;
        const std::uint32_t heaOffset = datOffset + kDataReserve;

        AMX_HEADER hdr{};
        hdr.size = static_cast<int32_t>(heaOffset);
        hdr.magic = AMX_MAGIC;
        hdr.file_version = CUR_FILE_VERSION;
        hdr.amx_version = MIN_FILE_VERSION;
        hdr.flags = 0;
        hdr.defsize = sizeof(AMX_FUNCSTUB);
        hdr.publics = static_cast<int32_t>(publicsOffset);
        hdr.natives = static_cast<int32_t>(nativesOffset);
        hdr.libraries = static_cast<int32_t>(librariesOffset);
        hdr.pubvars = static_cast<int32_t>(librariesOffset);
        hdr.tags = static_cast<int32_t>(librariesOffset);
        hdr.nametable = static_cast<int32_t>(nametableOffset);
        hdr.overlays = static_cast<int32_t>(librariesOffset);
        hdr.cod = static_cast<int32_t>(codOffset);
        hdr.dat = static_cast<int32_t>(datOffset);
        hdr.hea = static_cast<int32_t>(heaOffset);
        hdr.stp = static_cast<int32_t>(kStpSize);
        hdr.cip = 0;

        std::memcpy(buffer.data(), &hdr, sizeof(hdr));
        const std::uint16_t maxName = sNAMEMAX;
        std::memcpy(buffer.data() + nametableOffset, &maxName, sizeof(maxName));

        if (!nativeStubName.empty())
        {
            AMX_FUNCSTUB stub{};
            stub.address = 0;
            stub.nameofs = stubNameOffset;
            std::memcpy(buffer.data() + nativesOffset, &stub, sizeof(stub));
            std::memcpy(buffer.data() + stubNameOffset, nativeStubName.data(), nativeStubName.size());
            buffer[stubNameOffset + nativeStubName.size()] = '\0';
        }

        return amx_Init(&amx, buffer.data()) == AMX_ERR_NONE;
    }

    ~AmxTestHarness()
    {
        if (amx.base != nullptr)
        {
            amx_Cleanup(&amx);
        }
    }

    [[nodiscard]] cell writeTestString(std::size_t dataOffset, const char* text, int pack)
    {
        const auto* hdr = reinterpret_cast<const AMX_HEADER*>(amx.base);
        std::uint8_t* dataBase = amx.base + hdr->dat;
        cell* dest = reinterpret_cast<cell*>(dataBase + dataOffset);
        const std::size_t capacityCells = (kDataReserve - dataOffset) / sizeof(cell);
        amx_SetString(dest, text, pack, 0, capacityCells);
        return static_cast<cell>(reinterpret_cast<std::uintptr_t>(dest));
    }

    [[nodiscard]] std::uint8_t* dataPtr()
    {
        const auto* hdr = reinterpret_cast<const AMX_HEADER*>(amx.base);
        return amx.base + hdr->dat;
    }
};

} // namespace pawn_test
