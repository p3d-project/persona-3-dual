#include "core/Logger.hpp"
#include "data/AssetDb.hpp"
#include "data/AudioDb.hpp"
#include "systems/AudioSystem.hpp"
#include "utils/IOUtils.hpp"

#include <string>

void logMessage(LogSeverity, std::string_view, std::source_location)
{
}

AudioContext::~AudioContext() = default;

namespace aegis::io
{
const std::string& getBasePath()
{
    static const std::string basePath = std::string(P3D_DATA_DIR) + "/";
    return basePath;
}
} // namespace aegis::io

namespace aegis::audio
{
void registerAudio(entt::registry&, std::string, ae::q20_12_t, ae::q20_12_t)
{
}

void playAudio()
{
}

void stopAudio(entt::registry&)
{
}
} // namespace aegis::audio

std::string getAudioFilepath(const entt::registry& registry, AudioType type, int id)
{
    const auto* db = p3d::db::getAssetsDb(registry);
    if (!db || !db->audio())
    {
        return "";
    }
    const auto* entry = db->audio()->LookupByKey(p3d::db::makeAssetKey(static_cast<int>(type), id));
    if (!entry || !entry->filename() || entry->filename()->size() == 0)
    {
        return "";
    }
    return aegis::io::getBasePath() + "music/" + entry->filename()->str() + ".qoa";
}
