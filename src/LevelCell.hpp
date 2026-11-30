#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/Button.hpp>
#include "ImpossibleLevelsAPI.hpp"
#include "UIHelpers.hpp"

// Une ligne de la liste. Toucher la ligne ouvre la fiche du niveau ; l'etoile
// et le bouton Jouer sont a droite, hors de cette zone.
class ILLLevelCell : public cocos2d::CCNode {
public:
    using LevelCallback = std::function<void(ill::LevelPtr const&)>;

    struct Callbacks {
        LevelCallback open;
        LevelCallback play;
        LevelCallback favorite;   // apres bascule du favori
    };

protected:
    ill::LevelPtr m_level;
    Callbacks m_callbacks;
    ill::ui::Thumbnail* m_thumbnail = nullptr;
    cocos2d::CCSprite* m_star = nullptr;
    cocos2d::CCSprite* m_banner = nullptr;
    cocos2d::CCSize m_bannerSize;          // nulle si le reglage est coupe
    bool m_bannerRequested = false;

    bool init(ill::LevelPtr level, cocos2d::CCSize const& size, Callbacks callbacks);
    cocos2d::CCNode* createContent(cocos2d::CCSize const& size, bool completed, int percent);
    void addPills(cocos2d::CCNode* parent, float x, float y, float maxX, bool completed, int percent);
    void loadBanner();
    void applyBanner(cocos2d::CCTexture2D* texture, bool animate);

public:
    static ILLLevelCell* create(ill::LevelPtr level, cocos2d::CCSize const& size, Callbacks callbacks);

    // Grande carte a vignette du bandeau "Derniers ajouts".
    static geode::Button* createCard(ill::LevelPtr level, cocos2d::CCSize const& size, LevelCallback open);

    void updateFavorite();
    int listId() const { return m_level->listId; }

    // ScrollLayer masque les lignes hors de la zone visible : c'est ce qui
    // declenche le chargement de la vignette a la premiere apparition.
    void setVisible(bool visible) override;
};
