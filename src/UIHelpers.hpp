#pragma once

#include <Geode/Geode.hpp>
#include <string>

namespace ill::ui {

    inline constexpr cocos2d::ccColor3B kPanel      { 16, 22, 46 };
    inline constexpr cocos2d::ccColor3B kRow        { 38, 50, 92 };
    inline constexpr cocos2d::ccColor3B kRowDone    { 26, 78, 66 };
    inline constexpr cocos2d::ccColor3B kAccent     { 74, 144, 255 };
    inline constexpr cocos2d::ccColor3B kMuted      { 165, 176, 208 };
    inline constexpr cocos2d::ccColor3B kGreen      { 92, 220, 120 };
    inline constexpr cocos2d::ccColor3B kRed        { 214, 64, 78 };
    inline constexpr cocos2d::ccColor3B kYellow     { 255, 206, 84 };
    inline constexpr cocos2d::ccColor3B kPillDark   { 20, 27, 54 };

    cocos2d::ccColor3B rankColor(int rank);

    // Rectangle arrondi colore, ancre au centre.
    cocos2d::extension::CCScale9Sprite* panel(
        cocos2d::CCSize const& size, cocos2d::ccColor3B color, GLubyte opacity = 255);

    cocos2d::CCLabelBMFont* label(
        std::string const& text, char const* font, float scale, float maxWidth = 0.f);

    // Petite etiquette arrondie, ancree a gauche au milieu.
    cocos2d::CCNode* pill(
        std::string const& text, cocos2d::ccColor3B bg,
        cocos2d::ccColor3B textColor = { 255, 255, 255 });

    // Vignette recadree pour remplir `size`. Le telechargement ne part qu'au
    // premier load().
    class Thumbnail : public cocos2d::CCNode {
    protected:
        int m_levelID = 0;
        bool m_requested = false;
        cocos2d::CCSprite* m_sprite = nullptr;

        bool init(int levelID, cocos2d::CCSize const& size);
        void apply(cocos2d::CCTexture2D* texture, bool animate);

    public:
        static Thumbnail* create(int levelID, cocos2d::CCSize const& size);
        void load();
    };

    // Etoile pleine si favori, eteinte sinon.
    void markFavorite(cocos2d::CCSprite* star, bool favorite);

    // Barre de progression fine (0-100), ancree en bas a gauche.
    cocos2d::CCNode* progressBar(cocos2d::CCSize const& size, int percent, cocos2d::ccColor3B color);

}
