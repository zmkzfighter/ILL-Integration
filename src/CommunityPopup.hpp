#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/ui/TextInput.hpp>
#include <array>
#include "LevelDetailsPopup.hpp"

// Classement des joueurs, derniers records valides, anciens numeros un.
class CommunityPopup : public geode::Popup {
protected:
    enum class Tab { Leaderboard, Records, FormerTops, COUNT };

    struct TabButton {
        cocos2d::extension::CCScale9Sprite* background;
        cocos2d::CCLabelBMFont* label;
    };

    Tab m_tab = Tab::Leaderboard;
    LevelDetailsPopup::Callbacks m_callbacks;
    geode::ScrollLayer* m_list = nullptr;
    geode::TextInput* m_search = nullptr;
    std::array<TabButton, static_cast<size_t>(Tab::COUNT)> m_tabs {};

    bool init(LevelDetailsPopup::Callbacks callbacks);
    void select(Tab tab);
    void showLeaderboard();
    void showRecords();
    void showFormerTops();

public:
    static CommunityPopup* create(LevelDetailsPopup::Callbacks callbacks);
};

// Tous les records d'un joueur.
class PlayerPopup : public geode::Popup {
protected:
    bool init(std::string const& player, LevelDetailsPopup::Callbacks callbacks);

public:
    static PlayerPopup* create(std::string const& player, LevelDetailsPopup::Callbacks callbacks);
};

// Les paliers de la liste, avec l'avancement du joueur dans chacun.
class TierPopup : public geode::Popup {
public:
    // nullptr : toute la liste, sans filtre de rang.
    using SelectCallback = std::function<void(ill::Tier const*)>;

protected:
    bool init(SelectCallback select, int activeFirstRank);

public:
    static TierPopup* create(SelectCallback select, int activeFirstRank = 0);
};
