#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/Label.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <functional>
#include <string>
#include <vector>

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
        cocos2d::ccColor3B textColor = { 255, 255, 255 }, float maxWidth = 0.f);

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
        // `priority` : passe devant la file et survit a un changement de page.
        void load(bool priority = false);
    };

    // Texte lisible (noir ou blanc) sur un fond donne.
    cocos2d::ccColor3B textOn(cocos2d::ccColor3B background);

    struct RowSpec {
        std::string lead;
        std::string title;
        std::string subtitle;
        std::string value;
        cocos2d::ccColor3B leadColor { 255, 255, 255 };
        cocos2d::ccColor3B valueColor { 255, 255, 255 };
        cocos2d::ccColor3B background = kRow;
        std::vector<cocos2d::ccColor3B> titleColors;  // couleurs du pseudo sur le site
    };

    // Une couleur, ou un degrade lettre par lettre ; eclaircit les teintes
    // trop sombres pour les fonds du mod.
    void colorLetters(cocos2d::CCLabelBMFont* label, std::vector<cocos2d::ccColor3B> const& colors);
    void colorLetters(geode::Label* label, std::vector<cocos2d::ccColor3B> const& colors);

    // Ligne de liste tactile, qui laisse defiler la liste qui la contient.
    cocos2d::CCNode* listRow(cocos2d::CCSize const& size, RowSpec const& spec, std::function<void()> action);

    // Empile les noeuds de haut en bas et revient en haut de la liste.
    void fillList(geode::ScrollLayer* list, std::vector<cocos2d::CCNode*> const& nodes);
    void fillListMessage(geode::ScrollLayer* list, std::string const& text);

    // Ferme toutes les fenetres du mod, jamais celles du jeu ou d'un autre mod.
    void closePopups();

    // Etoile pleine si favori, eteinte sinon.
    void markFavorite(cocos2d::CCSprite* star, bool favorite);

    // Barre de progression fine (0-100), ancree en bas a gauche. `animate` :
    // la barre se remplit apres `delay` secondes.
    cocos2d::CCNode* progressBar(
        cocos2d::CCSize const& size, int percent, cocos2d::ccColor3B color, bool animate = false, float delay = 0.f);

    // Bouton texte sur fond arrondi.
    CCMenuItemSpriteExtra* textButton(std::string const& text, cocos2d::CCSize const& size,
        cocos2d::ccColor3B color, std::function<void()> action, float scale = 0.34f);
    // Sprite du jeu ramene a `size`, nullptr si la frame n'existe pas.
    cocos2d::CCSprite* frameSprite(char const* frame, float size);
    // Liste defilante sur fond sombre, centree en x, entre `bottom` et `top`.
    geode::ScrollLayer* addScrollList(cocos2d::CCNode* parent, float centerX, float width, float bottom, float top);

    // --- Animations et sons

    // Apparition avec rebond, jusqu'a l'echelle actuelle du noeud.
    void popIn(cocos2d::CCNode* node, float delay = 0.f);
    // Glisse depuis la droite jusqu'a sa position actuelle.
    void slideIn(cocos2d::CCNode* node, float delay, float distance = 26.f);
    // Rebond autour de `baseScale` (relance proprement s'il est deja en cours).
    void bounce(cocos2d::CCNode* node, float baseScale, float peak = 1.3f);
    // Fait defiler le texte de `from` a `to`, en ralentissant a la fin.
    void countUp(cocos2d::CCLabelBMFont* label, double from, double to,
        std::function<std::string(double)> format, float duration = 0.7f, float delay = 0.f);
    // Gerbe d'etoiles qui partent du point `pos` de `parent`, puis disparaissent.
    void burst(cocos2d::CCNode* parent, cocos2d::CCPoint pos, cocos2d::ccColor3B color,
        int count = 12, float radius = 46.f, float scale = 0.45f);
    // Son du jeu, si le reglage des sons du mod est actif.
    void playSound(char const* file);
    // Fait glisser les premieres lignes d'une liste remplie par fillList.
    void animateRows(geode::ScrollLayer* list, size_t maxRows = 12);

}
