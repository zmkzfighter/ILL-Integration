#include "Insights.hpp"
#include "Lang.hpp"
#include "UIHelpers.hpp"
#include <algorithm>
#include <cmath>
#include <ctime>
#include <random>
#include <unordered_map>

using namespace geode::prelude;

namespace ill {

    namespace {
        constexpr ccColor3B kGold { 255, 200, 60 };

        uint64_t mix(uint64_t x) {
            x += 0x9E3779B97F4A7C15ull;
            x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
            x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
            return x ^ (x >> 31);
        }

        std::mt19937& rng() {
            static std::mt19937 s_rng { std::random_device {}() };
            return s_rng;
        }

        int bestPercent(ImpossibleLevel const& level) {
            return level.levelID > 0 ? UserData::get()->progress(level.levelID).percent : 0;
        }

        bool pickRouletteLevel(RouletteState& state) {
            std::vector<LevelPtr> pool;
            for (auto const& level : ImpossibleLevelsAPI::get()->cached()) {
                if (level->levelID <= 0 || level->rank < state.firstRank || level->rank > state.lastRank) continue;
                if (std::find(state.played.begin(), state.played.end(), level->listId) != state.played.end()) continue;
                pool.push_back(level);
            }
            if (pool.empty()) {
                state.listId = 0;
                return false;
            }
            std::uniform_int_distribution<size_t> dist(0, pool.size() - 1);
            state.listId = pool[dist(rng())]->listId;
            state.played.push_back(state.listId);
            return true;
        }
    }

    double estimatePoints(ImpossibleLevel const& level, double percent) {
        if (percent <= 0.0 || level.points <= 0.0) return 0.0;
        if (percent >= 100.0) return level.points;
        double share = 0.0861 * (std::exp(0.0245 * percent) - 1.0);
        return level.points * std::min(1.0, share);
    }

    int today() {
        return static_cast<int>(std::time(nullptr) / 86400);
    }

    DailyState const& refreshDaily() {
        auto* user = UserData::get();
        auto& state = user->daily();
        int day = today();
        auto const& levels = ImpossibleLevelsAPI::get()->cached();

        if (state.day != day && !levels.empty()) {
            std::vector<LevelPtr> pool;
            for (auto const& level : levels) {
                if (level->levelID > 0) pool.push_back(level);
            }
            // Ordre stable entre joueurs, meme si les rangs bougent.
            std::sort(pool.begin(), pool.end(), [](auto const& a, auto const& b) { return a->listId < b->listId; });
            if (!pool.empty()) {
                auto const& level = pool[mix(static_cast<uint64_t>(day)) % pool.size()];
                int best = bestPercent(*level);
                state.day = day;
                state.listId = level->listId;
                state.goal = std::clamp(best + std::max(2, best / 10), 2, 100);
                state.startBest = best;
                state.done = false;
                user->saveDaily();
            }
        }
        if (state.lastDone < day - 1 && state.streak != 0) {
            state.streak = 0;
            user->saveDaily();
        }
        // Defi reussi pendant que le HUD etait coupe. Un niveau deja fini au
        // tirage (objectif 100 %) ne compte pas d'office.
        if (state.day == day && !state.done) {
            if (auto level = dailyLevel()) {
                int best = bestPercent(*level);
                if (best >= state.goal && best > state.startBest) reportDaily(level->listId, state.goal);
            }
        }
        return state;
    }

    LevelPtr dailyLevel() {
        auto const& state = UserData::get()->daily();
        if (state.day != today()) return nullptr;
        return ImpossibleLevelsAPI::get()->byListID(state.listId);
    }

    bool reportDaily(int listId, int percent) {
        auto* user = UserData::get();
        auto& state = user->daily();
        int day = today();
        if (state.day != day || state.done || listId != state.listId || percent < state.goal) return false;
        state.done = true;
        state.streak = state.lastDone == day - 1 ? state.streak + 1 : 1;
        state.lastDone = day;
        user->saveDaily();
        return true;
    }

    LevelPtr rouletteLevel() {
        auto const& state = UserData::get()->roulette();
        if (!state.active() || state.listId <= 0) return nullptr;
        return ImpossibleLevelsAPI::get()->byListID(state.listId);
    }

    bool rouletteStart(int firstRank, int lastRank) {
        auto* user = UserData::get();
        auto& state = user->roulette();
        RouletteState next;
        next.firstRank = firstRank;
        next.lastRank = lastRank;
        next.best = state.best;
        if (!pickRouletteLevel(next)) return false;
        state = std::move(next);
        user->saveRoulette();
        return true;
    }

    bool rouletteReport(int listId, int percent) {
        auto* user = UserData::get();
        auto& state = user->roulette();
        if (!state.active() || state.listId <= 0 || listId != state.listId || percent < state.target()) return false;
        state.round++;
        state.best = std::max(state.best, state.round);
        pickRouletteLevel(state);
        user->saveRoulette();
        return true;
    }

    void rouletteStop() {
        auto* user = UserData::get();
        auto& state = user->roulette();
        int best = state.best;
        state = RouletteState {};
        state.best = best;
        user->saveRoulette();
    }

    std::vector<Goal> suggestGoals(size_t count) {
        auto* api = ImpossibleLevelsAPI::get();
        auto* user = UserData::get();

        // Tags des niveaux deja joues, pour proposer des niveaux du meme style.
        std::unordered_map<int, int> affinity;
        std::vector<std::pair<LevelPtr, Progress>> rows;
        for (auto const& level : api->cached()) {
            if (level->levelID <= 0) continue;
            auto progress = user->progress(level->levelID);
            if (progress.started()) {
                for (int tag : level->tags) affinity[tag]++;
            }
            rows.emplace_back(level, progress);
        }

        std::vector<Goal> goals;
        for (auto const& [level, progress] : rows) {
            if (progress.completed) continue;
            int best = progress.percent;
            double wr = level->recordPercent;

            Goal goal;
            goal.level = level;
            goal.gain = estimatePoints(*level, best + 5) - estimatePoints(*level, best);

            if (best > 0 && wr > 0.0 && best >= wr) {
                goal.score = 1000.0 + best;
                goal.reason = fmt::format(fmt::runtime(T(
                    "Tu depasses le record mondial ({}) : fais valider ton passage !",
                    "You beat the world record ({}): get your run verified!")), formatPercent(wr));
                goal.color = kGold;
            } else if (best > 0 && wr > 0.0) {
                double gap = wr - best;
                goal.score = 600.0 - gap * 6.0 + best;
                goal.reason = fmt::format(fmt::runtime(T(
                    "Record mondial a {} : il te manque {}",
                    "World record at {}: {} to go")), formatPercent(wr), formatPercent(gap));
                goal.color = gap <= 10.0 ? kGold : ui::kYellow;
            } else if (best > 0) {
                goal.score = 400.0 + best;
                goal.reason = T(
                    "Aucun record depuis 0 % : le tien serait le premier",
                    "No run from 0% yet: yours would be the first");
                goal.color = ui::kGreen;
            } else {
                int bestTag = 0, bestCount = 0;
                for (int tag : level->tags) {
                    auto it = affinity.find(tag);
                    if (it != affinity.end() && it->second > bestCount) {
                        bestTag = tag;
                        bestCount = it->second;
                    }
                }
                bool quick = level->lengthSeconds > 0.0 && level->lengthSeconds < 60.0;
                goal.score = 100.0 + std::min(bestCount, 10) * 12.0 + std::min(level->rank, 1000) / 25.0 + (quick ? 15.0 : 0.0);
                if (auto const* tag = bestCount > 0 ? api->tag(bestTag) : nullptr) {
                    goal.reason = fmt::format(fmt::runtime(T("Dans ton style : {}", "Your style: {}")), tag->name);
                } else if (quick) {
                    goal.reason = fmt::format(fmt::runtime(T("Court : {}", "Short: {}")), level->lengthString());
                } else {
                    goal.reason = T("Parmi les plus abordables de la liste", "Among the most approachable on the list");
                }
                goal.color = ui::kAccent;
            }
            goals.push_back(std::move(goal));
        }

        std::sort(goals.begin(), goals.end(), [](auto const& a, auto const& b) { return a.score > b.score; });
        if (goals.size() > count) goals.resize(count);
        return goals;
    }

    Profile buildProfile() {
        auto* api = ImpossibleLevelsAPI::get();
        auto* user = UserData::get();
        Profile out;
        std::unordered_map<int, int> tags;

        for (auto const& tier : api->tiers()) out.tiers.push_back({ tier });

        for (auto const& level : api->cached()) {
            TierProgress* tier = nullptr;
            for (auto& entry : out.tiers) {
                if (level->rank >= entry.tier.firstRank && level->rank <= entry.tier.lastRank) tier = &entry;
            }
            if (tier) tier->total++;
            if (level->levelID <= 0) continue;

            auto progress = user->progress(level->levelID);
            if (!progress.started()) continue;
            int best = progress.percent;

            out.started++;
            if (progress.completed) out.completed++;
            if (best > 0 && level->recordPercent > 0.0 && best > level->recordPercent) out.aboveRecord++;
            if (best > 0 && level->rank > 0 && (out.bestRank == 0 || level->rank < out.bestRank)) out.bestRank = level->rank;
            for (int tag : level->tags) tags[tag]++;

            double points = estimatePoints(*level, best);
            out.points += points;
            if (points > 0.0) out.top.emplace_back(level, points);

            if (tier) {
                tier->started++;
                if (progress.completed) tier->completed++;
                tier->best = std::max(tier->best, best);
            }
        }

        out.tags.assign(tags.begin(), tags.end());
        std::sort(out.tags.begin(), out.tags.end(), [](auto const& a, auto const& b) { return a.second > b.second; });
        std::sort(out.top.begin(), out.top.end(), [](auto const& a, auto const& b) { return a.second > b.second; });
        if (out.top.size() > 5) out.top.resize(5);
        return out;
    }

    int estimatePlace(std::vector<LeaderboardEntry> const& board, double points) {
        int place = 1;
        for (auto const& entry : board) {
            if (entry.points > points) place++;
        }
        return place;
    }

    // La route de repli (/levels) n'a aucun record : comparer avec elle
    // inventerait de faux records mondiaux.
    static bool hasRecordData() {
        auto const& levels = ImpossibleLevelsAPI::get()->cached();
        return std::any_of(levels.begin(), levels.end(), [](auto const& level) { return !level->records.empty(); });
    }

    std::vector<Change> trackedChanges() {
        auto* api = ImpossibleLevelsAPI::get();
        auto* user = UserData::get();
        std::vector<Change> out;
        bool added = false;
        if (!hasRecordData()) return out;

        std::vector<int> tracked(user->favorites().begin(), user->favorites().end());
        for (auto const& list : user->lists()) tracked.insert(tracked.end(), list.levels.begin(), list.levels.end());
        std::sort(tracked.begin(), tracked.end());
        tracked.erase(std::unique(tracked.begin(), tracked.end()), tracked.end());

        for (int listId : tracked) {
            auto level = api->byListID(listId);
            if (!level) continue;
            Snapshot now { level->rank, level->recordPercent, static_cast<int>(level->records.size()), level->cleared };
            auto const* before = user->snapshot(listId);
            if (!before) {
                user->setSnapshot(listId, now);
                added = true;
                continue;
            }
            if (now.cleared && !before->cleared) {
                out.push_back({ level, T("Battu pour la premiere fois !", "Beaten for the first time!"), ui::kGreen });
            }
            if (now.record > before->record) {
                out.push_back({ level, fmt::format(fmt::runtime(T("Record mondial : {} -> {}", "World record: {} -> {}")),
                    formatPercent(before->record), formatPercent(now.record)), kGold });
            }
            if (now.records > before->records) {
                int count = now.records - before->records;
                out.push_back({ level, fmt::format(fmt::runtime(T("Nouveaux records : +{}", "New records: +{}")), count), ui::kYellow });
            }
            if (now.rank != before->rank && now.rank > 0 && before->rank > 0) {
                out.push_back({ level, fmt::format(fmt::runtime(T("Rang : #{} -> #{}", "Rank: #{} -> #{}")), before->rank, now.rank),
                    now.rank < before->rank ? ui::kRed : ui::kAccent });
            }
        }
        if (added) user->saveSnapshots();
        return out;
    }

    void acknowledgeChanges() {
        if (!hasRecordData()) return;
        auto* api = ImpossibleLevelsAPI::get();
        auto* user = UserData::get();
        std::vector<int> tracked(user->favorites().begin(), user->favorites().end());
        for (auto const& list : user->lists()) tracked.insert(tracked.end(), list.levels.begin(), list.levels.end());
        for (int listId : tracked) {
            if (auto level = api->byListID(listId)) {
                user->setSnapshot(listId, { level->rank, level->recordPercent, static_cast<int>(level->records.size()), level->cleared });
            }
        }
        user->saveSnapshots();
    }

    std::string shareText(ImpossibleLevel const& level) {
        std::string out = fmt::format("**{}{}** - {} ({})", level.rank > 0 ? fmt::format("#{} ", level.rank) : std::string(), level.name,
            fmt::format(fmt::runtime(T("par {}", "by {}")), level.creditsString()), "Impossible Levels List");
        if (level.levelID > 0) out += fmt::format(fmt::runtime(T("\nID : {}", "\nID: {}")), level.levelID);
        if (!level.records.empty()) {
            auto const& top = level.records.front();
            out += fmt::format(fmt::runtime(T("\nMeilleur record : {} par {}", "\nBest record: {} by {}")), top.runString(), top.player);
        }
        int best = bestPercent(level);
        if (best > 0) out += fmt::format(fmt::runtime(T("\nMon meilleur : {}%", "\nMy best: {}%")), best);
        if (!level.videoUrl.empty()) out += "\n" + level.videoUrl;
        return out;
    }

}
