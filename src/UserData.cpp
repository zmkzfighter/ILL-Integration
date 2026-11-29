#include "UserData.hpp"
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
