#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <array>
#include "ImpossibleLevelsAPI.hpp"

// Fiche complete d'un niveau. Les fleches passent au niveau precedent ou
// suivant de la liste affichee.
class LevelDetailsPopup : public geode::Popup {
public:
    // Une action absente grise son bouton.
    struct Callbacks {
        std::function<void(ill::LevelPtr const&)> play;
        std::function<void(ill::LevelPtr const&)> favorite;
        std::function<void(std::string const&)> creator;
    };

protected:
    enum class Tab { Info, Records, History, COUNT };

    struct TabButton {
        cocos2d::extension::CCScale9Sprite* background;
        cocos2d::CCLabelBMFont* label;
    };

    ill::LevelList m_levels;
    size_t m_index = 0;
    Callbacks m_callbacks;

    cocos2d::CCNode* m_content = nullptr;
    cocos2d::CCSprite* m_star = nullptr;
    CCMenuItemSpriteExtra* m_prevBtn = nullptr;
    CCMenuItemSpriteExtra* m_nextBtn = nullptr;
    CCMenuItemSpriteExtra* m_playBtn = nullptr;
    CCMenuItemSpriteExtra* m_copyBtn = nullptr;
    CCMenuItemSpriteExtra* m_videoBtn = nullptr;
    CCMenuItemSpriteExtra* m_creatorBtn = nullptr;
    CCMenuItemSpriteExtra* m_songBtn = nullptr;
    Tab m_tab = Tab::Info;
    std::array<TabButton, static_cast<size_t>(Tab::COUNT)> m_tabs {};
    geode::ScrollLayer* m_list = nullptr;

    bool init(ill::LevelList levels, size_t index, Callbacks callbacks);
    CCMenuItemSpriteExtra* addButton(char const* text, char const* texture, float x, std::function<void()> action);
    void refresh();
    void buildInfo();
    void fillInfo();
    void buildRecords();
    void buildHistory();
    void buildTags();
    void move(int delta);
    ill::LevelPtr const& level() const { return m_levels[m_index]; }

    void keyDown(cocos2d::enumKeyCodes key, double timestamp) override;

public:
    static LevelDetailsPopup* create(ill::LevelList levels, size_t index, Callbacks callbacks);
};
