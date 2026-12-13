/**
 * @file    BattleDb.cpp
 * @brief   Implements FlatBuffers BattleDb loading into the ECS registry context.
 * @author  Taha Rashid (TheBossT910 / thebosst)
 */

#include "data/BattleDb.hpp"
#include "utils/FlatBufferLoader.hpp"

#if defined(AE_PLATFORM_NDS) || defined(AE_PLATFORM_SDL3)
#include "core/Logger.hpp"
#endif

namespace p3d::db
{

bool loadBattleDb(entt::registry& registry, const std::string& path)
{
    std::vector<std::uint8_t> buffer;
    const auto* db = aegis::io::loadFlatBuffer<P3D::Battle::BattleDb>(path, P3D::Battle::VerifyBattleDbBuffer, buffer);
    if (!db)
    {
#if defined(AE_PLATFORM_NDS) || defined(AE_PLATFORM_SDL3)
        logMessage(LogSeverity::ERROR, "Failed to load BattleDb from: " + path);
#endif
        return false;
    }

    auto& ctx = registry.ctx().contains<BattleDbContext>() ? registry.ctx().get<BattleDbContext>()
                                                           : registry.ctx().emplace<BattleDbContext>();
    ctx.buffer = std::move(buffer);
    ctx.db = P3D::Battle::GetBattleDb(ctx.buffer.data());
    return true;
}

const P3D::Battle::BattleDb* getBattleDb(const entt::registry& registry)
{
    const auto* ctx = registry.ctx().find<BattleDbContext>();
    return ctx ? ctx->db : nullptr;
}

} // namespace p3d::db
