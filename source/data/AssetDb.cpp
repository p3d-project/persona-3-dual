#include "data/AssetDb.hpp"
#include "data/audioDb.hpp"
#include "data/spriteDb.hpp"
#include "utils/FlatBufferLoader.hpp"

#ifdef __NDS__
#include "core/globals.hpp"
#include "core/logger.hpp"
#endif

namespace p3d::db
{

bool loadAssetsDb(entt::registry& registry, const std::string& path)
{
    std::vector<std::uint8_t> buffer;
    const auto* db = aegis::io::loadFlatBuffer<P3D::AssetsDb>(path, P3D::VerifyAssetsDbBuffer, buffer);
    if (!db)
    {
#ifdef __NDS__
        logMessage(LogSeverity::ERROR, "Failed to load AssetsDb from: " + path);
#endif
        return false;
    }

    auto& ctx = registry.ctx().emplace<AssetsDbContext>();
    ctx.buffer = std::move(buffer);
    ctx.db = P3D::GetAssetsDb(ctx.buffer.data());
    return true;
}

const P3D::AssetsDb* getAssetsDb(const entt::registry& registry)
{
    const auto* ctx = registry.ctx().find<AssetsDbContext>();
    return ctx ? ctx->db : nullptr;
}

const Types::EnvironmentConfig* getEnvironmentConfig(const entt::registry& registry, const char* name)
{
    const auto* db = getAssetsDb(registry);
    if (!db || !db->environments() || !name)
    {
        return nullptr;
    }
    return db->environments()->LookupByKey(name);
}

} // namespace p3d::db

#ifdef __NDS__
namespace
{
const P3D::AudioEntry* findAudioEntry(AudioType type, int id)
{
    const auto* db = p3d::db::getAssetsDb(registry);
    if (!db || !db->audio())
    {
        return nullptr;
    }
    return db->audio()->LookupByKey(p3d::db::makeAssetKey(static_cast<int>(type), id));
}
} // namespace

AudioDBEntry getAudioDBEntry(AudioType type, int id)
{
    const auto* entry = findAudioEntry(type, id);
    if (!entry)
    {
        logMessage(LogSeverity::WARNING,
                   "AudioDBEntry not found for type: " + std::to_string(static_cast<int>(type)) +
                       " id: " + std::to_string(id));
        return AudioDBEntry{AudioType::NONE, 0, "", ae::q20_12_t{0}, ae::q20_12_t{-1}};
    }

    return AudioDBEntry{
        static_cast<AudioType>(entry->type()),
        static_cast<int>(entry->id()),
        entry->filename() ? entry->filename()->c_str() : "",
        ae::q20_12_t::from_raw_value(entry->loop_start_raw()),
        ae::q20_12_t::from_raw_value(entry->loop_end_raw()),
    };
}

std::string getAudioFilepath(AudioType type, int id)
{
    const auto* entry = findAudioEntry(type, id);
    return (entry && entry->filename()) ? entry->filename()->str() : "";
}

ae::q20_12_t getLoopStart(AudioType type, int id)
{
    const auto* entry = findAudioEntry(type, id);
    return entry ? ae::q20_12_t::from_raw_value(entry->loop_start_raw()) : ae::q20_12_t{0};
}

ae::q20_12_t getLoopEnd(AudioType type, int id)
{
    const auto* entry = findAudioEntry(type, id);
    return entry ? ae::q20_12_t::from_raw_value(entry->loop_end_raw()) : ae::q20_12_t{-1};
}

std::string getSpriteFilename(SpriteType type, int id)
{
    const auto* db = p3d::db::getAssetsDb(registry);
    if (db && db->sprites())
    {
        if (const auto* entry = db->sprites()->LookupByKey(p3d::db::makeAssetKey(static_cast<int>(type), id)))
        {
            return entry->filename() ? entry->filename()->str() : "";
        }
    }

    logMessage(LogSeverity::WARNING,
               "Sprite not found for type: " + std::to_string(static_cast<int>(type)) + " id: " + std::to_string(id));
    return "";
}
#endif
