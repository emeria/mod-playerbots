/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

/*
 * CoA home (emeria/coa-home-server#107): the guild theme "leveling" (AiPlayerbot.Permanent.Leveling.*).
 *
 * A guild with that theme in playerbots_themed_guilds is for characters of its level range (min_level to
 * max_level, under 30 without a max_level):
 *  - Group offer: a member standing near a real player of the range who plays alone whispers an offer to group.
 *    On "yes" it joins the player's party (the player leads; the bot keeps its level and gear).
 *  - Guild offer: an officer in the zone of a real player of the range who has no guild whispers an offer. On
 *    "yes" it sends the guild invitation.
 *  - Leaving: a random-bot member above the range says goodbye in guild chat and leaves. Real players, permanent
 *    bots and the leader stay. AssignToGuild puts lower bots in when the guild is open_to_random.
 * The officers' answer to a player who asks for a guild, and the call in General, are in CoaWorldGuildAsk.cpp and
 * CoaWorldGuilds.cpp. The rules are in CoaLevelingGuildRules.h.
 * The whisper hook marks an offer answered under a lock; the world thread does the rest.
 */

#include "CoaWorldLevelingGuild.h"

#include "CoaLevelingGuildRules.h"
#include "CoaPermanent.h"
#include "CoaSpecialization.h"
#include "CoaWorldBots.h"
#include "CoaWorldGuildAsk.h"
#include "CoaWorldGuilds.h"

#include "Config.h"
#include "Group.h"
#include "GroupMgr.h"
#include "Guild.h"
#include "GuildMgr.h"
#include "ObjectAccessor.h"
#include "Opcodes.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "Playerbots.h"
#include "RandomPlayerbotMgr.h"
#include "ScriptMgr.h"
#include "StringFormat.h"
#include "World.h"
#include "WorldPacket.h"
#include "WorldSession.h"

#include <algorithm>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace
{
using namespace CoaLevelingGuildRules;
using CoaWorld::LogEvent;
using CoaWorld::RandomBots;
using CoaWorld::Tr;

constexpr char const* PREFIX = "AiPlayerbot.Permanent.Leveling.";
constexpr uint32 PASS_MS = 30 * IN_MILLISECONDS;
constexpr uint32 ANSWER_MS = 1 * IN_MILLISECONDS;
constexpr float OFFER_YARDS = 60.0f;   // the member that offers to group stands within this
constexpr float JOIN_YARDS = 150.0f;   // and is still within this when the player says yes

struct Settings
{
    bool enabled = false;
    bool groupOffer = true;
    bool recruit = true;
    bool leave = true;
    uint32 restSeconds = 12 * HOUR;
};
Settings settings;

bool IsHuman(Player* player)
{
    return player && player->GetSession() && !player->GetSession()->IsBot() && !GET_PLAYERBOT_AI(player) &&
           !CoaWorld::IsTestDriver(player);
}

template <size_t N>
char const* Pick(char const* const (&lines)[N])
{
    return lines[urand(0, N - 1)];
}

struct Offer
{
    enum Kind : uint8 { PARTY, INVITE } kind;
    ObjectGuid player, bot;
    uint32 guildId;
    time_t at;
    Reply reply = Reply::None;
};

struct Leaver
{
    ObjectGuid bot;
    uint32 guildId;
    time_t at;
};

struct Rests
{
    time_t group = 0, guild = 0, any = 0;
};

class LevelingGuilds
{
public:
    static LevelingGuilds& Instance()
    {
        static LevelingGuilds instance;
        return instance;
    }

    // Any thread (whisper hook). True: the whisper answered an offer of that bot.
    bool Whispered(Player* player, Player* bot, std::string const& msg)
    {
        Reply const reply = ParseReply(msg);
        if (reply == Reply::None)
            return false;
        std::lock_guard<std::mutex> guard(_lock);
        for (Offer& offer : _offers)
            if (offer.player == player->GetGUID() && offer.bot == bot->GetGUID() && offer.reply == Reply::None)
            {
                offer.reply = reply;
                return true;
            }
        return false;
    }

    void Update(uint32 diff)
    {
        _answerTimer += diff;
        if (_answerTimer >= ANSWER_MS)
        {
            _answerTimer = 0;
            time_t const now = time(nullptr);
            Answers(now);
            Leave(now);
        }

        _passTimer += diff;
        if (_passTimer < PASS_MS)
            return;
        _passTimer = 0;
        Pass(time(nullptr));
    }

private:
    // The answered offers are acted on, the ones too old are dropped.
    void Answers(time_t now)
    {
        std::vector<Offer> answered;
        {
            std::lock_guard<std::mutex> guard(_lock);
            for (auto itr = _offers.begin(); itr != _offers.end();)
            {
                if (itr->reply != Reply::None)
                    answered.push_back(*itr);
                if (itr->reply != Reply::None || !OfferOpen(itr->at, now))
                    itr = _offers.erase(itr);
                else
                    ++itr;
            }
        }

        for (Offer const& offer : answered)
        {
            Player* player = ObjectAccessor::FindConnectedPlayer(offer.player);
            Player* bot = ObjectAccessor::FindPlayer(offer.bot);
            if (!IsHuman(player) || !player->IsInWorld() || !bot || !bot->IsInWorld())
                continue;
            if (offer.reply == Reply::No)
            {
                bot->Whisper(Tr("no worries, good luck out there", "pas de souci, bon jeu"), LANG_UNIVERSAL, player);
                continue;
            }
            bool const done = offer.kind == Offer::PARTY ?Join(player, bot) : Invite(player, bot, offer.guildId);
            if (!done)
                bot->Whisper(Tr("sorry, I can't right now, maybe later", "désolé, là je ne peux pas, plus tard peut-être"),
                             LANG_UNIVERSAL, player);
        }
    }

    // The bot joins the player's party as a recruited bot does, without a change of level or a teleport.
    bool Join(Player* player, Player* bot)
    {
        if (!CoaWorld::IsFreeBot(bot) || bot->GetMapId() != player->GetMapId() || !bot->IsWithinDistInMap(player, JOIN_YARDS) ||
            player->GetMap()->Instanceable() || player->InBattleground())
            return false;
        Group* group = player->GetGroup();
        if (group && (group->isRaidGroup() || group->isLFGGroup() || group->isBGGroup() || group->IsFull() ||
                      !group->IsLeader(player->GetGUID())))
            return false;
        PlayerbotAI* botAI = GET_PLAYERBOT_AI(bot);
        if (!botAI)
            return false;

        if (!group)
        {
            group = new Group();
            if (!group->Create(player))
            {
                delete group;
                return false;
            }
            sGroupMgr->AddGroup(group);
        }
        if (!group->AddMember(bot))
            return false;
        CoaLeaveBattlegroundQueues(bot);
        botAI->SetMaster(player);
        botAI->ResetStrategies();
        CoaAnnounceJoin(bot, player);

        bot->Whisper(Tr("on my way, lead on", "j'arrive, je te suis"), LANG_UNIVERSAL, player);
        LogEvent("guild", bot->GetName(),
                 Acore::StringFormat("grouped with {} (level {}) for the leveling guild", player->GetName(), player->GetLevel()));
        return true;
    }

    bool Invite(Player* player, Player* officer, uint32 guildId)
    {
        Guild* guild = CoaWorldGuildAsk::InvitingGuild(officer);
        if (!guild || guild->GetId() != guildId || player->GetGuildId() || player->GetGuildIdInvited())
            return false;
        CoaPermanent::GuildTheme const theme = CoaPermanent::ThemeOf(guildId);
        if (theme.theme != Theme::Leveling || !InRange(player->GetLevel(), theme.minLevel, theme.maxLevel))
            return false;
        if (!CoaPermanentRules::RaceAllowed(theme.races, player->getRace()))  // #184
            return false;

        guild->HandleInviteMember(officer->GetSession(), player->GetName());
        if (player->GetGuildIdInvited() != guildId)
            return false;
        officer->Whisper(Tr("invite sent, welcome!", "invitation envoyée, bienvenue !"), LANG_UNIVERSAL, player);
        LogEvent("guild", officer->GetName(),
                 Acore::StringFormat("invited {} (level {}) to the leveling guild <{}>", player->GetName(),
                                     player->GetLevel(), guild->GetName()));
        return true;
    }

    // The members that said goodbye leave, a few seconds after their line.
    void Leave(time_t now)
    {
        for (auto itr = _leavers.begin(); itr != _leavers.end();)
        {
            if (itr->at > now)
            {
                ++itr;
                continue;
            }
            Player* bot = ObjectAccessor::FindPlayer(itr->bot);
            if (bot && bot->IsInWorld() && bot->GetGuildId() == itr->guildId && Leaves(bot))
            {
                if (Guild* guild = sGuildMgr->GetGuildById(itr->guildId))
                    LogEvent("guild", bot->GetName(),
                             Acore::StringFormat("left <{}> at level {}, above the guild's range", guild->GetName(),
                                                 bot->GetLevel()));
                // Guild membership is shared by every map: the session handles the leave, as "guild leave" does.
                bot->GetSession()->QueuePacket(new WorldPacket(CMSG_GUILD_LEAVE));
            }
            itr = _leavers.erase(itr);
        }
    }

    static bool Leaves(Player* bot)
    {
        Guild* guild = sGuildMgr->GetGuildById(bot->GetGuildId());
        if (!guild)
            return false;
        CoaPermanent::GuildTheme const theme = CoaPermanent::ThemeOf(guild->GetId());
        return MemberLeaves(theme.theme, sRandomPlayerbotMgr.IsRandomBot(bot), CoaPermanent::IsPermanent(bot),
                            guild->GetLeaderGUID() == bot->GetGUID(), bot->GetLevel(), theme.maxLevel);
    }

    void Pass(time_t now)
    {
        std::unordered_map<uint32, CoaPermanent::GuildTheme> guilds;
        for (uint32 id : CoaPermanent::GuildsOf(Theme::Leveling))
            guilds[id] = CoaPermanent::ThemeOf(id);
        if (guilds.empty())
            return;

        std::unordered_map<uint32, std::vector<Player*>> members;
        for (auto const& [guid, bot] : RandomBots())
            if (bot && bot->IsInWorld() && guilds.count(bot->GetGuildId()))
                members[bot->GetGuildId()].push_back(bot);
        if (members.empty())
            return;

        if (settings.leave)
            for (auto const& [guildId, bots] : members)
                Goodbye(guildId, bots, now);

        if (!CoaWorld::BotChatOn() || (!settings.groupOffer && !settings.recruit))
            return;
        for (auto const& [guid, player] : ObjectAccessor::GetPlayers())
        {
            if (!IsHuman(player) || !player->IsInWorld() || !player->IsAlive() || player->IsInCombat() ||
                player->IsInFlight() || player->IsBeingTeleported() || player->InBattleground() || !player->GetMap() ||
                player->GetMap()->Instanceable() || player->IsGameMaster() || CoaWorldJustLoggedIn(player))
                continue;
            Rests& rests = _rests[player->GetGUID().GetCounter()];
            if (!Rested(rests.any, now, WHISPER_GAP_SECONDS) || Pending(player->GetGUID()))
                continue;
            for (auto const& [guildId, bots] : members)
                if (Offers(player, guildId, guilds[guildId], bots, rests, now))
                    break;
        }
    }

    // One member a pass and a guild: the guild doesn't empty at once.
    void Goodbye(uint32 guildId, std::vector<Player*> const& bots, time_t now)
    {
        if (std::any_of(_leavers.begin(), _leavers.end(), [guildId](Leaver const& l) { return l.guildId == guildId; }))
            return;
        Guild* guild = sGuildMgr->GetGuildById(guildId);
        if (!guild)
            return;
        for (Player* bot : bots)
        {
            // Not while it plays with someone: it leaves once its group is over.
            if (!Leaves(bot) || !bot->IsAlive() || bot->IsInCombat() || bot->GetGroup())
                continue;
            static char const* const lines[] = {
                "level {} now, time for me to move on. good luck everyone, and thanks for the help!",
                "I've outgrown the guild at level {}. take care all, see you out there",
                "hit {}, so I'm leaving room for someone new. it was fun, bye all!",
            };
            static char const* const linesFr[] = {
                "niveau {} maintenant, il est temps que je parte. bonne chance à tous, et merci pour l'aide !",
                "niveau {}, je suis trop grand pour la guilde. prenez soin de vous, à bientôt",
                "niveau {} atteint, je laisse ma place à un nouveau. c'était sympa, salut tout le monde !",
            };
            if (PlayerbotAI* botAI = GET_PLAYERBOT_AI(bot))
                botAI->SayToGuild(Acore::StringFormat(CoaWorld::BotsFrench() ? Pick(linesFr) : Pick(lines), bot->GetLevel()));
            _leavers.push_back({ bot->GetGUID(), guildId, now + urand(8, 15) });
            return;
        }
    }

    bool Pending(ObjectGuid player)
    {
        std::lock_guard<std::mutex> guard(_lock);
        return std::any_of(_offers.begin(), _offers.end(), [&player](Offer const& o) { return o.player == player; });
    }

    void Add(Offer::Kind kind, Player* player, Player* bot, uint32 guildId, time_t now)
    {
        std::lock_guard<std::mutex> guard(_lock);
        _offers.push_back({ kind, player->GetGUID(), bot->GetGUID(), guildId, now });
    }

    // True when a member of that guild made the player an offer.
    bool Offers(Player* player, uint32 guildId, CoaPermanent::GuildTheme const& theme, std::vector<Player*> const& bots,
                Rests& rests, time_t now)
    {
        Guild* guild = sGuildMgr->GetGuildById(guildId);
        if (!guild || !InRange(player->GetLevel(), theme.minLevel, theme.maxLevel))
            return false;
        std::string const range = std::to_string(LevelingTop(theme.maxLevel));

        if (settings.groupOffer)
        {
            Player* helper = nullptr;
            float nearest = OFFER_YARDS;
            for (Player* bot : bots)
            {
                if (bot->GetTeamId() != player->GetTeamId() || bot->GetMapId() != player->GetMapId() ||
                    !CoaWorld::IsFreeBot(bot) || Leaving(bot->GetGUID()) ||
                    !MayOfferGroup(player->GetLevel(), theme.minLevel, theme.maxLevel, bot->GetLevel(),
                                   player->GetGroup() != nullptr, rests.group, now, settings.restSeconds))
                    continue;
                float const dist = bot->GetDistance(player);
                if (dist <= nearest)
                {
                    nearest = dist;
                    helper = bot;
                }
            }
            if (helper)
            {
                helper->Whisper(Acore::StringFormat(Tr("hey {}, I'm with <{}>, we help new characters. want to group up for your "
                                                       "quests? whisper me yes",
                                                       "salut {}, je suis de <{}>, on aide les nouveaux personnages. on groupe "
                                                       "pour tes quêtes ? chuchote-moi oui"),
                                                    player->GetName(), guild->GetName()),
                                LANG_UNIVERSAL, player);
                rests.group = rests.any = now;
                Add(Offer::PARTY, player, helper, guildId, now);
                return true;
            }
        }

        if (settings.recruit &&
            MayOfferGuild(player->GetLevel(), theme.minLevel, theme.maxLevel, player->GetGuildId() != 0,
                          player->GetGuildIdInvited() != 0, rests.guild, now, settings.restSeconds))
        {
            bool const twoSide = sWorld->getBoolConfig(CONFIG_ALLOW_TWO_SIDE_INTERACTION_GUILD);
            std::vector<Player*> officers;
            for (Player* bot : bots)
                if ((twoSide || bot->GetTeamId() == player->GetTeamId()) && bot->GetMapId() == player->GetMapId() &&
                    bot->GetZoneId() == player->GetZoneId() && !Leaving(bot->GetGUID()) &&
                    CoaWorldGuildAsk::InvitingGuild(bot) == guild)
                    officers.push_back(bot);
            if (!officers.empty())
            {
                Player* officer = officers[urand(0, officers.size() - 1)];
                officer->Whisper(Acore::StringFormat(Tr("hi {}, <{}> is a guild for characters up to level {}: help with quests, "
                                                        "gear and questions. want an invite? whisper me yes",
                                                        "salut {}, <{}> est une guilde pour les personnages jusqu'au niveau {} : "
                                                        "aide pour les quêtes, l'équipement et les questions. tu veux une "
                                                        "invitation ? chuchote-moi oui"),
                                                     player->GetName(), guild->GetName(), range),
                                 LANG_UNIVERSAL, player);
                rests.guild = rests.any = now;
                Add(Offer::INVITE, player, officer, guildId, now);
                return true;
            }
        }
        return false;
    }

    bool Leaving(ObjectGuid bot) const
    {
        return std::any_of(_leavers.begin(), _leavers.end(), [&bot](Leaver const& l) { return l.bot == bot; });
    }

    std::mutex _lock;
    std::vector<Offer> _offers;  // under _lock
    std::vector<Leaver> _leavers;
    std::unordered_map<uint32, Rests> _rests;  // real player -> its last offers
    uint32 _answerTimer = 0;
    uint32 _passTimer = 0;
};

void LoadSettings()
{
    auto key = [](char const* name) { return std::string(PREFIX) + name; };
    settings.enabled = sConfigMgr->GetOption<bool>("AiPlayerbot.Permanent.Enable", true, false) &&
                       sConfigMgr->GetOption<bool>(key("Enable"), true, false);
    settings.groupOffer = sConfigMgr->GetOption<bool>(key("GroupOffer"), true, false);
    settings.recruit = sConfigMgr->GetOption<bool>(key("Recruit"), true, false);
    settings.leave = sConfigMgr->GetOption<bool>(key("Leave"), true, false);
    settings.restSeconds = std::clamp<uint32>(sConfigMgr->GetOption<uint32>(key("RestHours"), 12, false), 1, 720) * HOUR;
}

class CoaWorldLevelingGuildScript : public WorldScript
{
public:
    CoaWorldLevelingGuildScript()
        : WorldScript("CoaWorldLevelingGuildScript", { WORLDHOOK_ON_AFTER_CONFIG_LOAD, WORLDHOOK_ON_STARTUP, WORLDHOOK_ON_UPDATE })
    {
    }
    void OnAfterConfigLoad(bool reload) override
    {
        if (reload)
            LoadSettings();
    }
    void OnStartup() override { LoadSettings(); }
    void OnUpdate(uint32 diff) override
    {
        if (settings.enabled)
            LevelingGuilds::Instance().Update(diff);
    }
};
}  // namespace

bool CoaWorldLevelingGuildWhisper(Player* player, Player* bot, std::string const& msg)
{
    if (!settings.enabled || !player || !bot || !IsHuman(player))
        return false;
    return LevelingGuilds::Instance().Whispered(player, bot, msg);
}

void AddSC_coa_world_leveling_guild() { new CoaWorldLevelingGuildScript(); }
