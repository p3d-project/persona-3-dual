#include "data/BattleDb.hpp"
#include "utils/FlatBufferLoader.hpp"

#ifdef __NDS__
#include "core/logger.hpp"
#endif

namespace p3d::db
{

#ifdef __NDS__
namespace
{
BattleStats buildBattleStats(const P3D::Battle::BattleStatsDef* def)
{
    BattleStats out{};
    if (!def)
    {
        return out;
    }
    out.st = def->st();
    out.ma = def->ma();
    out.en = def->en();
    out.ag = def->ag();
    out.lu = def->lu();
    if (const auto* aff = def->affinities())
    {
        for (flatbuffers::uoffset_t i = 0; i < aff->size() && i < 11; ++i)
        {
            out.affinities[i] = static_cast<BattleStats::Affinity>(aff->Get(i));
        }
    }
    return out;
}

Armour resolveArmour(const P3D::Battle::BattleDb* db, const flatbuffers::String* id)
{
    Armour out{};
    if (db && db->armours() && id)
    {
        if (const auto* def = db->armours()->LookupByKey(id->c_str()))
        {
            out.defense = def->defense();
            out.armourType = static_cast<ArmourType>(def->armour_type());
        }
    }
    return out;
}

Weapon resolveWeapon(const P3D::Battle::BattleDb* db, const flatbuffers::String* id)
{
    Weapon out{};
    if (db && db->weapons() && id)
    {
        if (const auto* def = db->weapons()->LookupByKey(id->c_str()))
        {
            out.weaponPower = def->weapon_power();
            out.hitRate = def->hit_rate();
            out.weaponType = static_cast<WeaponType>(def->weapon_type());
        }
    }
    return out;
}

Shoe resolveShoe(const P3D::Battle::BattleDb* db, const flatbuffers::String* id)
{
    Shoe out{};
    if (db && db->shoes() && id)
    {
        if (const auto* def = db->shoes()->LookupByKey(id->c_str()))
        {
            out.evasion = def->evasion();
            out.armourType = static_cast<ArmourType>(def->armour_type());
        }
    }
    return out;
}
} // namespace
#endif

bool loadBattleDb(entt::registry& registry, const std::string& path)
{
    std::vector<std::uint8_t> buffer;
    const auto* db = aegis::io::loadFlatBuffer<P3D::Battle::BattleDb>(path, P3D::Battle::VerifyBattleDbBuffer, buffer);
    if (!db)
    {
#ifdef __NDS__
        logMessage(LogSeverity::ERROR, "Failed to load BattleDb from: " + path);
#endif
        return false;
    }

    auto& ctx = registry.ctx().emplace<BattleDbContext>();
    ctx.buffer = std::move(buffer);
    ctx.db = P3D::Battle::GetBattleDb(ctx.buffer.data());

#ifdef __NDS__
    ctx.skills.clear();
    ctx.personas.clear();
    ctx.skillPointerArrays.clear();
    ctx.enemyProfiles.clear();
    ctx.characterProfiles.clear();

    // 1. Skills
    if (const auto* skills = ctx.db->skills())
    {
        for (flatbuffers::uoffset_t i = 0; i < skills->size(); ++i)
        {
            const auto* def = skills->Get(i);
            if (!def || !def->id())
            {
                continue;
            }
            Skill s{};
            s.name = def->name() ? def->name()->str() : def->id()->str();
            s.cost = def->cost();
            s.element = static_cast<Element>(def->element());
            s.hitRate = def->hit_rate();
            s.movePower = def->move_power();
            s.skillType = static_cast<SkillType>(def->skill_type());
            s.skillRace = static_cast<SkillRace>(def->skill_race());
            s.skillTarget = static_cast<SkillTarget>(def->skill_target());
            ctx.skills.emplace(def->id()->str(), std::move(s));
        }
    }

    auto findSkill = [&](const flatbuffers::String* id) -> Skill*
    {
        if (!id)
        {
            return nullptr;
        }
        auto it = ctx.skills.find(id->str());
        return (it != ctx.skills.end()) ? &it->second : nullptr;
    };

    // 2. Personas
    if (const auto* personas = ctx.db->personas())
    {
        for (flatbuffers::uoffset_t i = 0; i < personas->size(); ++i)
        {
            const auto* def = personas->Get(i);
            if (!def || !def->id())
            {
                continue;
            }
            PersonaBase p{};
            p.name = def->name() ? def->name()->str() : def->id()->str();
            p.lv = def->lv();
            p.battleStats = buildBattleStats(def->stats());

            auto& ptrArr = ctx.skillPointerArrays.emplace_back();
            if (const auto* sids = def->skill_ids())
            {
                for (flatbuffers::uoffset_t j = 0; j < sids->size(); ++j)
                {
                    if (Skill* sk = findSkill(sids->Get(j)))
                    {
                        ptrArr.push_back(sk);
                    }
                }
            }
            p.skills = ptrArr.empty() ? nullptr : ptrArr.data();
            p.skillCount = static_cast<u32>(ptrArr.size());
            ctx.personas.emplace(def->id()->str(), std::move(p));
        }
    }

    // 3. Enemy profiles
    if (const auto* enemies = ctx.db->enemies())
    {
        for (flatbuffers::uoffset_t i = 0; i < enemies->size(); ++i)
        {
            const auto* def = enemies->Get(i);
            if (!def || !def->id())
            {
                continue;
            }
            EnemyProfile ep{};
            ep.name = def->name() ? def->name()->str() : def->id()->str();
            ep.maxHp = def->max_hp();
            ep.hp = def->max_hp();
            ep.maxSp = def->max_sp();
            ep.sp = def->max_sp();
            ep.lv = def->lv();
            ep.battleStats = buildBattleStats(def->stats());
            ep.baseAttackAction = findSkill(def->base_attack_skill_id());
            ep.armour = resolveArmour(ctx.db, def->armour_id());
            ep.shoe = resolveShoe(ctx.db, def->shoe_id());

            auto& ptrArr = ctx.skillPointerArrays.emplace_back();
            if (const auto* sids = def->skill_ids())
            {
                for (flatbuffers::uoffset_t j = 0; j < sids->size(); ++j)
                {
                    if (Skill* sk = findSkill(sids->Get(j)))
                    {
                        ptrArr.push_back(sk);
                    }
                }
            }
            ep.skill = ptrArr.empty() ? nullptr : ptrArr.data();
            ep.skillCount = static_cast<u32>(ptrArr.size());
            ctx.enemyProfiles.emplace(def->id()->str(), std::move(ep));
        }
    }

    // 4. Character profiles
    if (const auto* chars = ctx.db->characters())
    {
        for (flatbuffers::uoffset_t i = 0; i < chars->size(); ++i)
        {
            const auto* def = chars->Get(i);
            if (!def || !def->id())
            {
                continue;
            }
            CharacterProfile cp{};
            cp.name = def->name() ? def->name()->str() : def->id()->str();
            cp.maxHp = def->max_hp();
            cp.hp = def->max_hp();
            cp.maxSp = def->max_sp();
            cp.sp = def->max_sp();
            cp.lv = def->lv();
            cp.participantType = static_cast<ParticipantType>(def->participant_type());
            cp.armourType = static_cast<ArmourType>(def->armour_type());
            cp.weaponType = static_cast<WeaponType>(def->weapon_type());
            cp.weapon = resolveWeapon(ctx.db, def->weapon_id());
            cp.baseAttackAction = findSkill(def->base_attack_skill_id());
            cp.armour = resolveArmour(ctx.db, def->armour_id());
            cp.shoe = resolveShoe(ctx.db, def->shoe_id());

            if (const auto* pids = def->persona_ids())
            {
                for (flatbuffers::uoffset_t j = 0; j < pids->size() && !cp.personas.full(); ++j)
                {
                    const auto* pid = pids->Get(j);
                    if (!pid)
                    {
                        continue;
                    }
                    auto it = ctx.personas.find(pid->str());
                    if (it != ctx.personas.end())
                    {
                        cp.personas.push_back(&it->second);
                    }
                }
            }
            cp.curPersona = cp.personas.empty() ? nullptr : cp.personas.at(0);
            ctx.characterProfiles.emplace(def->id()->str(), std::move(cp));
        }
    }
#endif

    return true;
}

const P3D::Battle::BattleDb* getBattleDb(const entt::registry& registry)
{
    const auto* ctx = registry.ctx().find<BattleDbContext>();
    return ctx ? ctx->db : nullptr;
}

#ifdef __NDS__
Skill* getSkill(entt::registry& registry, const char* id)
{
    auto* ctx = registry.ctx().find<BattleDbContext>();
    if (!ctx || !id)
    {
        return nullptr;
    }
    auto it = ctx->skills.find(id);
    return (it != ctx->skills.end()) ? &it->second : nullptr;
}

PersonaBase* getPersona(entt::registry& registry, const char* id)
{
    auto* ctx = registry.ctx().find<BattleDbContext>();
    if (!ctx || !id)
    {
        return nullptr;
    }
    auto it = ctx->personas.find(id);
    return (it != ctx->personas.end()) ? &it->second : nullptr;
}

const EnemyProfile* getEnemyProfile(const entt::registry& registry, const char* id)
{
    const auto* ctx = registry.ctx().find<BattleDbContext>();
    if (!ctx || !id)
    {
        return nullptr;
    }
    auto it = ctx->enemyProfiles.find(id);
    return (it != ctx->enemyProfiles.end()) ? &it->second : nullptr;
}

const CharacterProfile* getCharacterProfile(const entt::registry& registry, const char* id)
{
    const auto* ctx = registry.ctx().find<BattleDbContext>();
    if (!ctx || !id)
    {
        return nullptr;
    }
    auto it = ctx->characterProfiles.find(id);
    return (it != ctx->characterProfiles.end()) ? &it->second : nullptr;
}
#endif

} // namespace p3d::db
