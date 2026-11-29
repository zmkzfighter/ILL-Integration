#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <string>
#include "Explore.hpp"
#include "UIHelpers.hpp"

// Fabrique commune aux fenetres de l'Explorer.
#define ILL_POPUP_CREATE(Class)                         \
    template <class... Args>                            \
    static Class* create(Args&&... args) {              \
        auto ret = new Class();                         \
        if (ret->init(std::forward<Args>(args)...)) {   \
            ret->autorelease();                         \
            return ret;                                 \
        }                                               \
        delete ret;                                     \
        return nullptr;                                 \
    }

namespace ill::explore {

    inline constexpr cocos2d::ccColor3B kGold { 255, 200, 60 };
    inline constexpr cocos2d::ccColor3B kPurple { 190, 120, 255 };
    inline constexpr cocos2d::ccColor3B kCyan { 80, 220, 255 };

    // Vignette, rang, nom, createur et palier d'un niveau.
    cocos2d::CCNode* levelCard(LevelPtr const& level, cocos2d::CCSize const& size);
    void showLevel(LevelList const& levels, size_t index, LevelDetailsPopup::Callbacks const& callbacks);
    // Chiffre et legende ; `value` recoit le label du chiffre, a animer.
    cocos2d::CCNode* statBox(cocos2d::CCSize const& size, std::string const& caption,
        cocos2d::ccColor3B color, cocos2d::CCLabelBMFont** value);
    cocos2d::CCNode* sectionTitle(std::string const& text, float width);

}
