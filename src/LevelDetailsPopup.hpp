#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include "ImpossibleLevelsAPI.hpp"

// Fiche complete d'un niveau. Les fleches passent au niveau precedent ou
// suivant de la liste affichee.
class LevelDetailsPopup : public geode::Popup {
public:
    struct Callbacks {
        std::function<void(ill::LevelPtr const&)> play;
        std::function<void(ill::LevelPtr const&)> favorite;
        std::function<void(std::string const&)> creator;
    };

protected:
    ill::LevelList m_levels;
    size_t m_index = 0;
    Callbacks m_callbacks;

    cocos2d::CCNode* m_content = nullptr;
    cocos2d::CCSprite* m_heartOn = nullptr;
    cocos2d::CCSprite* m_heartOff = nullptr;
    CCMenuItemSpriteExtra* m_prevBtn = nullptr;
    CCMenuItemSpriteExtra* m_nextBtn = nullptr;
    CCMenuItemSpriteExtra* m_playBtn = nullptr;
    CCMenuItemSpriteExtra* m_copyBtn = nullptr;
    CCMenuItemSpriteExtra* m_videoBtn = nullptr;

    bool init(ill::LevelList levels, size_t index, Callbacks callbacks);
    CCMenuItemSpriteExtra* addButton(char const* text, char const* texture, float x, std::function<void()> action);
    void refresh();
    void move(int delta);
    ill::LevelPtr const& level() const { return m_levels[m_index]; }

    void keyDown(cocos2d::enumKeyCodes key, double timestamp) override;

public:
    static LevelDetailsPopup* create(ill::LevelList levels, size_t index, Callbacks callbacks);
};
