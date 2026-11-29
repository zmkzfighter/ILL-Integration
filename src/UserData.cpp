#include "UserData.hpp"
#include "Lang.hpp"
#include <Geode/Geode.hpp>
#include <Geode/binding/GJAccountManager.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <Geode/binding/GameLevelManager.hpp>
#include <Geode/binding/GameStatsManager.hpp>
#include <algorithm>
#include <vector>

using namespace geode::prelude;

namespace ill {

    UserData::UserData() {
        auto saved = Mod::get()->getSavedValue<std::vector<int>>("favorites");
        m_favorites.insert(saved.begin(), saved.end());
        loadLists();
        loadNotes();
        loadSnapshots();

        auto* mod = Mod::get();
        m_roulette.firstRank = mod->getSavedValue<int>("roulette-first", 0);
        m_roulette.lastRank  = mod->getSavedValue<int>("roulette-last", 0);
        m_roulette.round     = mod->getSavedValue<int>("roulette-round", 0);
        m_roulette.listId    = mod->getSavedValue<int>("roulette-level", 0);
        m_roulette.best      = mod->getSavedValue<int>("roulette-best", 0);
        m_roulette.played    = mod->getSavedValue<std::vector<int>>("roulette-played");

        m_daily.day      = mod->getSavedValue<int>("daily-day", 0);
        m_daily.listId   = mod->getSavedValue<int>("daily-level", 0);
        m_daily.goal     = mod->getSavedValue<int>("daily-goal", 0);
        m_daily.startBest = mod->getSavedValue<int>("daily-start-best", 0);
        m_daily.done     = mod->getSavedValue<bool>("daily-done", false);
        m_daily.streak   = mod->getSavedValue<int>("daily-streak", 0);
        m_daily.lastDone = mod->getSavedValue<int>("daily-last", 0);
    }

    void UserData::loadLists() {
        bool known = Mod::get()->hasSavedValue("lists");
        auto saved = Mod::get()->getSavedValue<matjson::Value>("lists");
        if (saved.isArray()) {
            for (auto const& item : saved) {
                PersonalList list;
                list.name = item["name"].asString().unwrapOr("");
                if (list.name.empty()) continue;
                list.levels = item["levels"].as<std::vector<int>>().unwrapOr(std::vector<int> {});
                m_lists.push_back(std::move(list));
            }
        }
        if (!known) {
            m_lists = {
                { T("A essayer", "To try"), {} },
                { T("En cours", "In progress"), {} },
                { T("Avec des amis", "With friends"), {} },
            };
            saveLists();
        }
    }

    void UserData::saveLists() {
        auto array = matjson::Value::array();
        for (auto const& list : m_lists) {
            array.push(matjson::makeObject({ { "name", list.name }, { "levels", list.levels } }));
        }
        Mod::get()->setSavedValue("lists", array);
    }

    bool UserData::inList(size_t index, int listId) const {
        if (index >= m_lists.size()) return false;
        auto const& levels = m_lists[index].levels;
        return std::find(levels.begin(), levels.end(), listId) != levels.end();
    }

    bool UserData::toggleInList(size_t index, int listId) {
        if (index >= m_lists.size()) return false;
        auto& levels = m_lists[index].levels;
        bool added = std::erase(levels, listId) == 0;
        if (added) levels.push_back(listId);
        saveLists();
        return added;
    }

    void UserData::addList(std::string name) {
        m_lists.push_back({ std::move(name), {} });
        saveLists();
    }

    void UserData::removeList(size_t index) {
        if (index >= m_lists.size()) return;
        m_lists.erase(m_lists.begin() + static_cast<std::ptrdiff_t>(index));
        saveLists();
    }

    bool UserData::isTracked(int listId) const {
        if (isFavorite(listId)) return true;
        for (size_t i = 0; i < m_lists.size(); i++) {
            if (inList(i, listId)) return true;
        }
        return false;
    }

    void UserData::loadNotes() {
        auto saved = Mod::get()->getSavedValue<matjson::Value>("notes");
        if (!saved.isArray()) return;
        for (auto const& item : saved) {
            int id = item["id"].as<int>().unwrapOr(0);
            auto text = item["text"].asString().unwrapOr("");
            if (id > 0 && !text.empty()) m_notes[id] = std::move(text);
        }
    }

    std::string UserData::note(int listId) const {
        auto it = m_notes.find(listId);
        return it == m_notes.end() ? "" : it->second;
    }

    void UserData::setNote(int listId, std::string text) {
        if (text.empty()) m_notes.erase(listId);
        else m_notes[listId] = std::move(text);

        auto array = matjson::Value::array();
        for (auto const& [id, value] : m_notes) {
            array.push(matjson::makeObject({ { "id", id }, { "text", value } }));
        }
        Mod::get()->setSavedValue("notes", array);
    }

    void UserData::loadSnapshots() {
        auto saved = Mod::get()->getSavedValue<matjson::Value>("tracking");
        if (!saved.isArray()) return;
        for (auto const& item : saved) {
            int id = item["id"].as<int>().unwrapOr(0);
            if (id <= 0) continue;
            Snapshot snap;
            snap.rank    = item["rank"].as<int>().unwrapOr(0);
            snap.record  = item["record"].asDouble().unwrapOr(0.0);
            snap.records = item["records"].as<int>().unwrapOr(0);
            snap.cleared = item["cleared"].asBool().unwrapOr(false);
            m_snapshots[id] = snap;
        }
    }

    Snapshot const* UserData::snapshot(int listId) const {
        auto it = m_snapshots.find(listId);
        return it == m_snapshots.end() ? nullptr : &it->second;
    }

    void UserData::setSnapshot(int listId, Snapshot const& snapshot) {
        m_snapshots[listId] = snapshot;
    }

    void UserData::saveSnapshots() {
        auto array = matjson::Value::array();
        for (auto const& [id, snap] : m_snapshots) {
            array.push(matjson::makeObject({
                { "id", id }, { "rank", snap.rank }, { "record", snap.record },
                { "records", snap.records }, { "cleared", snap.cleared },
            }));
        }
        Mod::get()->setSavedValue("tracking", array);
    }

    void UserData::saveRoulette() {
        auto* mod = Mod::get();
        mod->setSavedValue("roulette-first", m_roulette.firstRank);
        mod->setSavedValue("roulette-last", m_roulette.lastRank);
        mod->setSavedValue("roulette-round", m_roulette.round);
        mod->setSavedValue("roulette-level", m_roulette.listId);
        mod->setSavedValue("roulette-best", m_roulette.best);
        mod->setSavedValue("roulette-played", m_roulette.played);
    }

    void UserData::saveDaily() {
        auto* mod = Mod::get();
        mod->setSavedValue("daily-day", m_daily.day);
        mod->setSavedValue("daily-level", m_daily.listId);
        mod->setSavedValue("daily-goal", m_daily.goal);
        mod->setSavedValue("daily-start-best", m_daily.startBest);
        mod->setSavedValue("daily-done", m_daily.done);
        mod->setSavedValue("daily-streak", m_daily.streak);
        mod->setSavedValue("daily-last", m_daily.lastDone);
    }

    UserData* UserData::get() {
        static auto* s_instance = new UserData();
        return s_instance;
    }

    bool UserData::toggleFavorite(int listId) {
        bool nowFavorite = m_favorites.erase(listId) == 0;
        if (nowFavorite) m_favorites.insert(listId);

        std::vector<int> saved(m_favorites.begin(), m_favorites.end());
        std::sort(saved.begin(), saved.end());
        Mod::get()->setSavedValue("favorites", saved);
        return nowFavorite;
    }

    std::string UserData::playerName() const {
        auto name = Mod::get()->getSettingValue<std::string>("player-name");
        if (name.empty()) name = std::string(GJAccountManager::sharedState()->m_username);
        return string::toLower(name);
    }

    Progress UserData::progress(int levelID) const {
        Progress out;
        if (levelID <= 0) return out;

        out.completed = GameStatsManager::sharedState()->hasCompletedOnlineLevel(levelID);
        if (auto* level = GameLevelManager::sharedState()->getSavedLevel(levelID)) {
            out.percent  = level->m_normalPercent.value();
            out.practice = level->m_practicePercent;
            out.attempts = level->m_attempts.value();
            if (out.percent >= 100) out.completed = true;
        }
        if (out.completed) out.percent = 100;
        return out;
    }

}
