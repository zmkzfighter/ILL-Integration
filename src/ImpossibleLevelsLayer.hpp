#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/ui/TextInput.hpp>
#include <array>
#include "Explore.hpp"
#include "ImpossibleLevelsAPI.hpp"
#include "LevelDetailsPopup.hpp"

class ImpossibleLevelsLayer : public cocos2d::CCLayer, public LevelManagerDelegate {
protected:
    // Garde d'une ouverture a l'autre. Onglet, tri et filtres sont aussi
    // enregistres d'une session de jeu a l'autre.
    struct ViewState {
        ill::ListCategory category = ill::ListCategory::All;
        ill::SortMode sort = ill::SortMode::Rank;
        ill::Filters filters;
        std::string search;
        int page = 0;
        float scroll = 0.f;
        int personalList = -1;   // liste perso affichee dans l'onglet Favoris
    };
    static ViewState s_state;
    static bool s_stateLoaded;

    ill::LevelList m_results;          // liste filtree, toutes pages confondues
    int m_pageCount = 1;
    bool m_enteredOnce = false;
    bool m_loading = false;
    bool m_built = false;
    std::string m_error;
    std::string m_pendingSearch;

    geode::ScrollLayer* m_scrollLayer = nullptr;
    geode::TextInput* m_searchInput = nullptr;
    cocos2d::CCNode* m_scrollbar = nullptr;
    cocos2d::CCNode* m_spinner = nullptr;
    cocos2d::CCLabelBMFont* m_statusLabel = nullptr;
    cocos2d::CCLabelBMFont* m_progressLabel = nullptr;
    cocos2d::CCLabelBMFont* m_pageLabel = nullptr;
    cocos2d::CCLabelBMFont* m_sortLabel = nullptr;
    cocos2d::CCLabelBMFont* m_filterBadge = nullptr;
    cocos2d::CCNode* m_filterBadgeBg = nullptr;
    cocos2d::CCNode* m_exploreDot = nullptr;
    bool m_animateRows = false;
    CCMenuItemSpriteExtra* m_prevBtn = nullptr;
    CCMenuItemSpriteExtra* m_nextBtn = nullptr;
    CCMenuItemSpriteExtra* m_clearSearchBtn = nullptr;
    CCMenuItemSpriteExtra* m_resetBtn = nullptr;
    cocos2d::extension::CCScale9Sprite* m_tiersBg = nullptr;
    cocos2d::CCLabelBMFont* m_tiersLabel = nullptr;
    CCMenuItemSpriteExtra* m_tiersClearBtn = nullptr;
    CCMenuItemSpriteExtra* m_retryBtn = nullptr;

    struct Tab {
        cocos2d::extension::CCScale9Sprite* background;
        cocos2d::CCLabelBMFont* label;
    };
    std::array<Tab, static_cast<size_t>(ill::ListCategory::COUNT)> m_tabs {};

    int m_pendingLoadLevelID = 0;
    long long m_pendingSince = 0;
    std::string m_pendingKey;
    geode::Ref<geode::Notification> m_loadingToast;

    bool init() override;
    void setupHeader(cocos2d::CCMenu* menu, float listWidth);
    void setupList(cocos2d::CCMenu* menu, float listWidth, float listTop, float listBottom);
    void setupFooter(cocos2d::CCMenu* menu, float listWidth);

    void onEnter() override;
    void onExit() override;
    void keyBackClicked() override;
    void keyDown(cocos2d::enumKeyCodes key, double timestamp) override;

    static void loadState();
    static void saveState();

    void reloadData(bool forceNetwork);
    void refresh(bool keepScroll);
    void buildPage(bool keepScroll);
    cocos2d::CCNode* createFeatured(float width, bool sectionTitle);
    cocos2d::CCNode* createTierHeader(ill::Tier const& tier, float width);
    cocos2d::CCNode* createCollections(float width);
    bool showsTiers() const;
    void updateChrome();
    void updateProgressLabel();

    void setCategory(ill::ListCategory category);
    void setPage(int page);
    void setSearch(std::string const& text);
    void resetFilters();
    void openFilters();
    void openRandom();
    void openDetails(ill::LevelPtr const& level);
    void openCommunity();
    void openTiers();
    void switchList();
    ill::Tier const* activeTier() const;
    void clearTier();
    void openExplore();
    void showPersonalList(int index);
    ill::explore::Context exploreContext();
    LevelDetailsPopup::Callbacks popupCallbacks();
    void announceNewLevels(bool forced);
    void onFavoriteChanged();
    void onSearchDebounced(float);
    void onDeferredRefresh(float);

    void playLevel(ill::LevelPtr const& level);
    void openLevelInfo(GJGameLevel* level);
    void finishLoading();

    // LevelManagerDelegate : les deux formes, avec et sans type.
    void loadLevelsFinished(cocos2d::CCArray* levels, char const* key) override;
    void loadLevelsFailed(char const* key) override;
    void loadLevelsFinished(cocos2d::CCArray* levels, char const* key, int type) override;
    void loadLevelsFailed(char const* key, int type) override;

public:
    static ImpossibleLevelsLayer* create();
    static cocos2d::CCScene* scene();

    // Ouvre l'ecran depuis n'importe quel menu. `search` vide garde la vue
    // precedente.
    static void open(std::string const& search = "");
    static LevelDetailsPopup::Callbacks externalCallbacks();
};
