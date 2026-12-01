#include "ImpossibleLevelsLayer.hpp"
#include "BannerCache.hpp"
#include "CommunityPopup.hpp"
#include "FilterPopup.hpp"
#include "Insights.hpp"
#include "Lang.hpp"
#include "LevelCell.hpp"
#include "LevelDetailsPopup.hpp"
#include "ThumbnailCache.hpp"
#include "UIHelpers.hpp"
#include "UserData.hpp"
#include <Geode/binding/GJGameLevel.hpp>
#include <Geode/binding/GJSearchObject.hpp>
#include <Geode/binding/GameLevelManager.hpp>
#include <Geode/binding/LevelInfoLayer.hpp>
#include <Geode/ui/Button.hpp>
#include <Geode/ui/LoadingSpinner.hpp>
#include <Geode/ui/Scrollbar.hpp>
#include <algorithm>
#include <ctime>
#include <random>

using namespace geode::prelude;
using namespace ill::ui;
using ill::ListCategory;

ImpossibleLevelsLayer::ViewState ImpossibleLevelsLayer::s_state;
bool ImpossibleLevelsLayer::s_stateLoaded = false;

namespace {
    constexpr std::pair<char const*, char const*> kTabNames[] = {
        { "Tous", "All" }, { "Nouveautes", "New" }, { "Favoris", "Favorites" }, { "Ma progression", "My progress" }
    };

    // Bouton fait d'un panneau arrondi et d'un texte, taille fixe : son
    // contenu peut changer sans deplacer ses voisins.
    struct PanelButton {
        CCMenuItemSpriteExtra* item;
        CCScale9Sprite* background;
        CCLabelBMFont* text;
    };

    PanelButton panelButton(char const* text, CCSize const& size, ccColor3B color, std::function<void()> action) {
        auto node = CCNode::create();
        node->setContentSize(size);
        node->setAnchorPoint({ 0.5f, 0.5f });
        auto bg = panel(size, color, 230);
        bg->setPosition(size / 2.f);
        node->addChild(bg);
        auto lbl = label(text, "bigFont.fnt", 0.34f, size.width - 10.f);
        lbl->setPosition({ size.width / 2.f, size.height / 2.f + 0.5f });
        node->addChild(lbl);
        auto item = CCMenuItemExt::createSpriteExtra(node, [action = std::move(action)](auto*) { action(); });
        return { item, bg, lbl };
    }

    CCMenuItemSpriteExtra* iconButton(char const* frame, float size, std::function<void()> action) {
        auto spr = CCSprite::createWithSpriteFrameName(frame);
        limitNodeSize(spr, { size, size }, 2.f, 0.05f);
        auto holder = CCNode::create();
        holder->setContentSize(spr->getScaledContentSize());
        holder->setAnchorPoint({ 0.5f, 0.5f });
        spr->setPosition(holder->getContentSize() / 2.f);
        holder->addChild(spr);
        return CCMenuItemExt::createSpriteExtra(holder, [action = std::move(action)](auto*) { action(); });
    }

    void setText(CCLabelBMFont* lbl, std::string const& text, float maxWidth, float scale) {
        lbl->setString(text.c_str());
        lbl->limitLabelWidth(maxWidth, scale, 0.05f);
    }
}

ImpossibleLevelsLayer* ImpossibleLevelsLayer::create() {
    auto ret = new ImpossibleLevelsLayer();
    if (ret->init()) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

CCScene* ImpossibleLevelsLayer::scene() {
    auto scene = CCScene::create();
    scene->addChild(ImpossibleLevelsLayer::create());
    return scene;
}

void ImpossibleLevelsLayer::open(std::string const& search) {
    auto* director = CCDirector::sharedDirector();
    auto* running = director->getRunningScene();
    if (!running || typeinfo_cast<CCTransitionScene*>(running)) return;
    loadState();
    closePopups();

    auto* current = running->getChildByType<ImpossibleLevelsLayer>(0);
    if (!search.empty()) {
        s_state.filters = {};
        s_state.category = ListCategory::All;
        s_state.search = search;
        s_state.page = 0;
        s_state.scroll = 0.f;
        if (current) current->setSearch(search);
    }
    if (!current) director->pushScene(CCTransitionFade::create(0.5f, scene()));
}

// Pour les fiches ouvertes hors de la liste : pas de bouton Jouer.
LevelDetailsPopup::Callbacks ImpossibleLevelsLayer::externalCallbacks() {
    return { nullptr, nullptr, [](std::string const& creator) { open("@" + creator); } };
}

void ImpossibleLevelsLayer::loadState() {
    if (s_stateLoaded) return;
    s_stateLoaded = true;

    auto* mod = Mod::get();
    auto read = [mod](char const* key, int count) {
        return std::clamp(mod->getSavedValue<int>(key, 0), 0, count - 1);
    };
    s_state.category = static_cast<ListCategory>(read("view-category", static_cast<int>(ListCategory::COUNT)));
    s_state.sort = static_cast<ill::SortMode>(read("view-sort", static_cast<int>(ill::SortMode::COUNT)));
    s_state.filters.minRank = read("filter-min-rank", 100000);
    s_state.filters.maxRank = read("filter-max-rank", 100000);
    s_state.filters.fps = read("filter-fps", 100000);
    s_state.filters.clearState = static_cast<ill::ClearState>(read("filter-clear", static_cast<int>(ill::ClearState::COUNT)));
    s_state.filters.length = static_cast<ill::LengthRange>(read("filter-length", static_cast<int>(ill::LengthRange::COUNT)));
    s_state.filters.records = static_cast<ill::RecordState>(read("filter-records", static_cast<int>(ill::RecordState::COUNT)));
    s_state.filters.tags = mod->getSavedValue<std::vector<int>>("filter-tags");
    s_state.filters.excludedTags = mod->getSavedValue<std::vector<int>>("filter-tags-excluded");
    s_state.filters.playableOnly = mod->getSavedValue<bool>("filter-playable", false);
    // Avant 1.2 : simple case "Masquer mes reussites".
    s_state.filters.progress = mod->hasSavedValue("filter-progress")
        ? std::clamp(mod->getSavedValue<int>("filter-progress", 0), 0, ill::kProgressAll) % ill::kProgressAll
        : mod->getSavedValue<bool>("filter-hide-completed", false)
            ? ill::kProgressNotPlayed | ill::kProgressStarted : 0;
}

void ImpossibleLevelsLayer::saveState() {
    auto* mod = Mod::get();
    mod->setSavedValue<int>("view-category", static_cast<int>(s_state.category));
    mod->setSavedValue<int>("view-sort", static_cast<int>(s_state.sort));
    mod->setSavedValue<int>("filter-min-rank", s_state.filters.minRank);
    mod->setSavedValue<int>("filter-max-rank", s_state.filters.maxRank);
    mod->setSavedValue<int>("filter-fps", s_state.filters.fps);
    mod->setSavedValue<int>("filter-clear", static_cast<int>(s_state.filters.clearState));
    mod->setSavedValue<int>("filter-length", static_cast<int>(s_state.filters.length));
    mod->setSavedValue<int>("filter-records", static_cast<int>(s_state.filters.records));
    mod->setSavedValue("filter-tags", s_state.filters.tags);
    mod->setSavedValue("filter-tags-excluded", s_state.filters.excludedTags);
    mod->setSavedValue<bool>("filter-playable", s_state.filters.playableOnly);
    mod->setSavedValue<int>("filter-progress", s_state.filters.progress);
}

bool ImpossibleLevelsLayer::init() {
    if (!CCLayer::init()) return false;
    loadState();
    this->setID("ImpossibleLevelsLayer"_spr);

    auto winSize = CCDirector::sharedDirector()->getWinSize();
    const float listWidth  = std::min(470.f, winSize.width - 60.f);
    const float listTop    = winSize.height - 101.f;
    const float listBottom = 42.f;

    auto bg = CCSprite::create("GJ_gradientBG.png");
    bg->setScaleX(winSize.width / bg->getContentSize().width);
    bg->setScaleY(winSize.height / bg->getContentSize().height);
    bg->setColor({ 20, 48, 128 });
    bg->setID("background"_spr);
    this->addChildAtPosition(bg, Anchor::Center, ccp(0.f, 0.f), false);

    auto menu = CCMenu::create();
    menu->setContentSize(winSize);
    menu->setPosition({ 0.f, 0.f });
    menu->setAnchorPoint({ 0.f, 0.f });
    menu->setID("main-menu"_spr);
    addChild(menu, 5);

    setupHeader(menu, listWidth);
    setupList(menu, listWidth, listTop, listBottom);
    setupFooter(menu, listWidth);

    updateChrome();
    reloadData(false);

    setKeypadEnabled(true);
    setKeyboardEnabled(true);
    return true;
}

void ImpossibleLevelsLayer::setupHeader(CCMenu* menu, float listWidth) {
    auto winSize = CCDirector::sharedDirector()->getWinSize();

    // Le titre change de liste : nom de la liste affichee, puis l'autre.
    auto active = ill::ImpossibleLevelsAPI::active();
    auto other = active == ill::ListType::ILL ? ill::ListType::SLL : ill::ListType::ILL;
    auto swap = pill(fmt::format("{} >", ill::listShortName(other)), { 98, 66, 160 }, ccWHITE);
    const float swapWidth = swap->getContentSize().width;
    auto title = label(ill::listName(active), "goldFont.fnt", 0.65f, winSize.width - 242.f - swapWidth);
    title->setID("title"_spr);
    const auto titleSize = title->getScaledContentSize();
    auto titleNode = CCNode::create();
    titleNode->setContentSize({ titleSize.width + 6.f + swapWidth, std::max(titleSize.height, 20.f) });
    title->setAnchorPoint({ 0.f, 0.5f });
    title->setPosition({ 0.f, titleNode->getContentSize().height / 2.f });
    titleNode->addChild(title);
    swap->setPosition({ titleSize.width + 6.f, titleNode->getContentSize().height / 2.f });
    titleNode->addChild(swap);
    auto switchBtn = CCMenuItemExt::createSpriteExtra(titleNode, [this](auto*) { switchList(); });
    switchBtn->setID("list-switch-button"_spr);
    menu->addChildAtPosition(switchBtn, Anchor::Top, ccp(0.f, -16.f));

    m_progressLabel = label("", "chatFont.fnt", 0.5f);
    m_progressLabel->setColor(kMuted);
    m_progressLabel->setID("progress-label"_spr);
    this->addChildAtPosition(m_progressLabel, Anchor::Top, ccp(0.f, -33.f), false);
    m_progressLabel->setZOrder(5);

    auto backBtn = iconButton("GJ_arrow_01_001.png", 34.f, [this] { keyBackClicked(); });
    backBtn->setID("back-button"_spr);
    menu->addChildAtPosition(backBtn, Anchor::TopLeft, ccp(24.f, -24.f));

    auto tiers = panelButton(ill::T("Paliers", "Tiers"), { 56.f, 20.f }, kPanel, [this] { openTiers(); });
    tiers.item->setID("tiers-button"_spr);
    menu->addChildAtPosition(tiers.item, Anchor::TopLeft, ccp(74.f, -22.f));
    m_tiersBg = tiers.background;
    m_tiersLabel = tiers.text;
    m_tiersClearBtn = iconButton("GJ_deleteIcon_001.png", 14.f, [this] { clearTier(); });
    m_tiersClearBtn->setID("tiers-clear-button"_spr);
    m_tiersClearBtn->setVisible(false);
    menu->addChildAtPosition(m_tiersClearBtn, Anchor::TopLeft, ccp(111.f, -22.f));

    auto topRight = CCMenu::create();
    topRight->setContentSize({ 110.f, 30.f });
    topRight->setAnchorPoint({ 1.f, 0.5f });
    topRight->setLayout(
        RowLayout::create()->setGap(6.f)->setAxisAlignment(AxisAlignment::End)->setAutoScale(false));
    topRight->setID("top-right-menu"_spr);
    auto community = panelButton(ill::T("Communaute", "Community"), { 72.f, 20.f }, kPanel, [this] { openCommunity(); }).item;
    community->setID("community-button"_spr);
    topRight->addChild(community);
    topRight->addChild(iconButton("GJ_updateBtn_001.png", 28.f, [this] { reloadData(true); }));
    topRight->updateLayout();
    this->addChildAtPosition(topRight, Anchor::TopRight, ccp(-8.f, -22.f), false);
    topRight->setZOrder(5);

    auto tabMenu = CCMenu::create();
    tabMenu->setContentSize({ listWidth, 24.f });
    tabMenu->setLayout(
        RowLayout::create()->setGap(6.f)->setAxisAlignment(AxisAlignment::Center)->setAutoScale(false));
    tabMenu->setID("tab-menu"_spr);
    const float tabWidth = (listWidth - 24.f) / 5.f;
    for (size_t i = 0; i < m_tabs.size(); i++) {
        auto category = static_cast<ListCategory>(i);
        auto btn = panelButton(ill::T(kTabNames[i].first, kTabNames[i].second), { tabWidth, 22.f }, kPanel, [this, category] { setCategory(category); });
        btn.item->m_scaleMultiplier = 1.05f;
        m_tabs[i] = { btn.background, btn.text };
        tabMenu->addChild(btn.item);
    }
    auto explore = panelButton(ill::T("Explorer", "Explore"), { tabWidth, 22.f }, { 196, 140, 30 }, [this] { openExplore(); });
    explore.item->m_scaleMultiplier = 1.08f;
    explore.item->setID("explore-button"_spr);
    // Pastille : defi du jour a faire ou nouveautes sur les niveaux suivis.
    auto dot = panel({ 9.f, 9.f }, kRed);
    dot->setPosition({ tabWidth - 3.f, 19.f });
    // panel() reduit l'echelle des petits panneaux : on pulse autour d'elle.
    const float dotScale = dot->getScale();
    dot->runAction(CCRepeatForever::create(CCSequence::create(
        CCEaseSineInOut::create(CCScaleTo::create(0.55f, dotScale * 1.25f)),
        CCEaseSineInOut::create(CCScaleTo::create(0.55f, dotScale)),
        nullptr)));
    explore.item->getNormalImage()->addChild(dot, 3);
    m_exploreDot = dot;
    tabMenu->addChild(explore.item);
    tabMenu->updateLayout();
    this->addChildAtPosition(tabMenu, Anchor::Top, ccp(0.f, -53.f), false);
    tabMenu->setZOrder(5);

    const float left = -listWidth / 2.f;
    const float searchWidth = listWidth - 36.f;
    m_searchInput = TextInput::create(searchWidth / 0.8f,
        ill::T("Nom, createur, ID, #rang ou @createur", "Name, creator, ID, #rank or @creator"));
    m_searchInput->setScale(0.8f);
    if (!s_state.search.empty()) m_searchInput->setString(s_state.search);
    // Courte pause avant de filtrer : chaque frappe reconstruisait la page.
    m_searchInput->setCallback([this](std::string const& text) {
        m_pendingSearch = text;
        this->unschedule(schedule_selector(ImpossibleLevelsLayer::onSearchDebounced));
        this->scheduleOnce(schedule_selector(ImpossibleLevelsLayer::onSearchDebounced), 0.2f);
    });
    m_searchInput->setID("search-input"_spr);
    this->addChildAtPosition(m_searchInput, Anchor::Top, ccp(left + searchWidth / 2.f, -80.f), false);
    m_searchInput->setZOrder(4);

    m_clearSearchBtn = iconButton("GJ_deleteIcon_001.png", 16.f, [this] { setSearch(""); });
    m_clearSearchBtn->setID("clear-search-button"_spr);
    menu->addChildAtPosition(m_clearSearchBtn, Anchor::Top, ccp(left + searchWidth - 14.f, -80.f));

    auto filterBtn = iconButton("GJ_filterIcon_001.png", 26.f, [this] { openFilters(); });
    filterBtn->setID("filters-button"_spr);
    menu->addChildAtPosition(filterBtn, Anchor::Top, ccp(-left - 15.f, -80.f));

    m_filterBadgeBg = panel({ 14.f, 14.f }, kRed);
    m_filterBadge = label("", "bigFont.fnt", 0.32f);
    for (CCNode* node : { m_filterBadgeBg, static_cast<CCNode*>(m_filterBadge) }) {
        this->addChildAtPosition(node, Anchor::Top, ccp(-left - 4.f, -71.f), false);
        node->setZOrder(6);
    }
}

void ImpossibleLevelsLayer::setupList(CCMenu* menu, float listWidth, float listTop, float listBottom) {
    auto winSize = CCDirector::sharedDirector()->getWinSize();
    const float listHeight = std::max(60.f, listTop - listBottom);
    const CCPoint center { winSize.width / 2.f, (listTop + listBottom) / 2.f };

    auto listBg = panel({ listWidth + 10.f, listHeight + 8.f }, kPanel, 190);
    listBg->setPosition(center);
    listBg->setID("list-background"_spr);
    addChild(listBg, 3);

    // Depuis Geode 6, ScrollLayer est ancre au centre.
    m_scrollLayer = ScrollLayer::create({ listWidth, listHeight });
    m_scrollLayer->setPosition(center);
    m_scrollLayer->setID("level-list"_spr);
    addChild(m_scrollLayer, 4);

    auto scrollbar = Scrollbar::create(m_scrollLayer);
    scrollbar->setPosition({ center.x + listWidth / 2.f + 12.f, center.y });
    scrollbar->setID("scrollbar"_spr);
    addChild(scrollbar, 4);
    m_scrollbar = scrollbar;

    auto spinner = LoadingSpinner::create(44.f);
    spinner->setPosition(center);
    addChild(spinner, 6);
    m_spinner = spinner;

    m_statusLabel = label("", "bigFont.fnt", 0.4f);
    m_statusLabel->setAlignment(kCCTextAlignmentCenter);
    m_statusLabel->setPosition({ center.x, center.y + 14.f });
    m_statusLabel->setID("status-label"_spr);
    addChild(m_statusLabel, 6);

    auto addAction = [&](char const* text, std::function<void()> action) {
        auto btn = panelButton(text, { 120.f, 24.f }, kAccent, std::move(action)).item;
        btn->setPosition({ center.x, center.y - 22.f });
        menu->addChild(btn);
        return btn;
    };
    m_resetBtn = addAction(ill::T("Tout afficher", "Show all"), [this] { resetFilters(); });
    m_retryBtn = addAction(ill::T("Reessayer", "Retry"), [this] { reloadData(true); });
}

void ImpossibleLevelsLayer::setupFooter(CCMenu* menu, float listWidth) {
    const float left = -listWidth / 2.f;

    auto sort = panelButton("", { 104.f, 22.f }, kPanel, [this] {
        m_searchInput->unfocus();
        SortPopup::create(s_state.sort, [this](ill::SortMode mode) {
            s_state.sort = mode;
            s_state.page = 0;
            refresh(false);
        })->show();
    });
    m_sortLabel = sort.text;
    sort.item->setID("sort-button"_spr);
    menu->addChildAtPosition(sort.item, Anchor::Bottom, ccp(left + 52.f, 21.f));

    auto arrow = [&](bool flip, float x, int delta, char const* id) {
        auto btn = iconButton("GJ_arrow_03_001.png", 22.f, [this, delta] { setPage(s_state.page + delta); });
        if (auto spr = btn->getNormalImage()->getChildByType<CCSprite>(0)) spr->setFlipX(flip);
        btn->setID(id);
        menu->addChildAtPosition(btn, Anchor::Bottom, ccp(x, 21.f));
        return btn;
    };
    m_prevBtn = arrow(false, -56.f, -1, "prev-page-button"_spr);
    m_nextBtn = arrow(true, 56.f, 1, "next-page-button"_spr);

    auto page = panelButton("", { 84.f, 22.f }, kPanel, [this] {
        if (m_pageCount <= 1) return;
        m_searchInput->unfocus();
        PagePopup::create(m_pageCount, [this](int target) { setPage(target); })->show();
    });
    m_pageLabel = page.text;
    m_pageLabel->setID("page-label"_spr);
    page.item->setID("page-button"_spr);
    menu->addChildAtPosition(page.item, Anchor::Bottom, ccp(0.f, 21.f));

    auto random = panelButton(ill::T("Au hasard", "Random"), { 84.f, 22.f }, { 130, 66, 190 }, [this] { openRandom(); });
    random.item->setID("random-button"_spr);
    menu->addChildAtPosition(random.item, Anchor::Bottom, ccp(-left - 42.f, 21.f));
}

void ImpossibleLevelsLayer::reloadData(bool forceNetwork) {
    if (m_loading) return;
    m_loading = true;
    m_error.clear();
    updateChrome();

    // Le layer est retenu : la reponse peut arriver apres la fermeture.
    Ref<ImpossibleLevelsLayer> self = this;
    auto* api = ill::ImpossibleLevelsAPI::get();
    api->fetchLevels(forceNetwork, [self, forceNetwork, api](auto const& result) {
        // Liste changee entre-temps : ce layer n'est plus affiche.
        if (api != ill::ImpossibleLevelsAPI::get()) return;
        self->m_loading = result.pending;
        self->m_error = result.error;
        bool hasData = !ill::ImpossibleLevelsAPI::get()->cached().empty();

        if (!result.success && hasData) {
            Notification::create(fmt::format(fmt::runtime(ill::T("Liste non actualisee : {}", "List not updated: {}")), result.error), NotificationIcon::Warning)->show();
            self->updateChrome();
            return;
        }
        if (result.success && !result.pending) {
            self->announceNewLevels(forceNetwork);
            auto changes = ill::trackedChanges().size();
            if (changes > 0) {
                Notification::create(fmt::format(fmt::runtime(ill::T(
                    "Tes niveaux suivis ont bouge ({}) : Explorer > Quoi de neuf",
                    "Your tracked levels changed ({}): Explore > What's new")), changes),
                    NotificationIcon::Info)->show();
            }
        }
        self->updateProgressLabel();
        self->refresh(true);
    });
}

void ImpossibleLevelsLayer::announceNewLevels(bool forced) {
    auto* mod = Mod::get();
    // Les id croissent sur les deux listes a la fois : un repere par liste.
    auto key = ill::ImpossibleLevelsAPI::active() == ill::ListType::SLL ? "last-seen-id-sll" : "last-seen-id";
    const int lastSeen = mod->getSavedValue<int>(key, 0);
    int newest = lastSeen, count = 0;
    for (auto const& lvl : ill::ImpossibleLevelsAPI::get()->cached()) {
        newest = std::max(newest, lvl->listId);
        if (lvl->listId > lastSeen) count++;
    }
    mod->setSavedValue<int>(key, newest);

    if (lastSeen > 0 && count > 0) {
        Notification::create(
            fmt::format(fmt::runtime(ill::T(
                count > 1 ? "{} nouveaux niveaux depuis ta derniere visite" : "{} nouveau niveau depuis ta derniere visite",
                count != 1 ? "{} new levels since your last visit" : "{} new level since your last visit")), count),
            NotificationIcon::Info)->show();
    } else if (forced) {
        Notification::create(ill::T("Liste a jour", "List up to date"), NotificationIcon::Success)->show();
    }
}

void ImpossibleLevelsLayer::updateProgressLabel() {
    auto const& levels = ill::ImpossibleLevelsAPI::get()->cached();
    if (levels.empty()) return;

    int completed = 0, started = 0;
    for (auto const& lvl : levels) {
        auto progress = ill::UserData::get()->progress(lvl->levelID);
        if (progress.completed) completed++;
        else if (progress.started()) started++;
    }
    m_progressLabel->setString(fmt::format(fmt::runtime(ill::T(
        completed > 1 ? "{} niveaux   |   {} reussis   |   {} en cours" : "{} niveaux   |   {} reussi   |   {} en cours",
        "{} levels   |   {} completed   |   {} in progress")),
        levels.size(), completed, started).c_str());
}

void ImpossibleLevelsLayer::refresh(bool keepScroll) {
    if (s_state.personalList >= static_cast<int>(ill::UserData::get()->lists().size())) s_state.personalList = -1;
    m_results = ill::ImpossibleLevelsAPI::get()->filter(
        s_state.category, s_state.search, s_state.filters, s_state.sort, s_state.personalList);

    auto pageSize = std::max<int64_t>(1, Mod::get()->getSettingValue<int64_t>("page-size"));
    m_pageCount = std::max(1, static_cast<int>((m_results.size() + pageSize - 1) / pageSize));
    s_state.page = std::clamp(s_state.page, 0, m_pageCount - 1);

    buildPage(keepScroll);
    updateChrome();
}

void ImpossibleLevelsLayer::buildPage(bool keepScroll) {
    float scroll = 0.f;
    if (keepScroll) scroll = m_built ? m_scrollLayer->getScrollFromTop() : s_state.scroll;

    ill::ThumbnailCache::get()->dropQueued();
    ill::BannerCache::get()->dropQueued();
    m_scrollLayer->m_contentLayer->removeAllChildren();

    const auto pageSize = static_cast<size_t>(std::max<int64_t>(1, Mod::get()->getSettingValue<int64_t>("page-size")));
    const float width = m_scrollLayer->getContentSize().width;
    const float rowHeight = Mod::get()->getSettingValue<bool>("show-thumbnails") ? 46.f : 42.f;

    std::vector<CCNode*> nodes;
    if (s_state.category == ListCategory::All && s_state.page == 0
        && s_state.search.empty() && s_state.filters.activeCount() == 0) {
        if (auto featured = createFeatured(width, !showsTiers())) nodes.push_back(featured);
    }
    const bool collections = s_state.category == ListCategory::Favorites && s_state.page == 0;
    if (collections) nodes.push_back(createCollections(width));

    ILLLevelCell::Callbacks callbacks {
        [this](auto const& lvl) { openDetails(lvl); },
        [this](auto const& lvl) { playLevel(lvl); },
        [this](auto const&) { onFavoriteChanged(); },
    };
    const size_t from = static_cast<size_t>(s_state.page) * pageSize;
    const size_t to = std::min(m_results.size(), from + pageSize);
    auto* api = ill::ImpossibleLevelsAPI::get();
    ill::Tier const* lastTier = nullptr;
    for (size_t i = from; i < to; i++) {
        if (showsTiers()) {
            auto* tier = api->tierOf(m_results[i]->rank);
            if (tier && tier != lastTier) nodes.push_back(createTierHeader(*tier, width));
            lastTier = tier;
        }
        nodes.push_back(ILLLevelCell::create(m_results[i], { width, rowHeight }, callbacks));
    }

    float total = 4.f;
    for (auto* node : nodes) total += node->getContentSize().height;
    total = std::max(total, m_scrollLayer->getContentSize().height);

    float y = total - 2.f;
    for (auto* node : nodes) {
        y -= node->getContentSize().height;
        node->setPosition({ 0.f, y });
        m_scrollLayer->m_contentLayer->addChild(node);
    }
    m_scrollLayer->m_contentLayer->setContentSize({ width, total });
    m_scrollLayer->scrollToFromTop(scroll);

    if (m_animateRows) {
        m_animateRows = false;
        for (size_t i = collections ? 1 : 0, n = 0; i < nodes.size() && n < 10; i++, n++) {
            slideIn(nodes[i], 0.025f * static_cast<float>(n));
        }
    }

    if (m_scrollbar) m_scrollbar->setVisible(total > m_scrollLayer->getContentSize().height + 1.f);
    m_built = m_built || !nodes.empty();
}

bool ImpossibleLevelsLayer::showsTiers() const {
    return s_state.sort == ill::SortMode::Rank && s_state.category == ListCategory::All
        && s_state.search.empty() && !ill::ImpossibleLevelsAPI::get()->tiers().empty();
}

CCNode* ImpossibleLevelsLayer::createTierHeader(ill::Tier const& tier, float width) {
    auto root = CCNode::create();
    root->setContentSize({ width, 24.f });
    root->setAnchorPoint({ 0.f, 0.f });

    auto strip = panel({ width - 6.f, 18.f }, tier.color, 235);
    strip->setPosition({ width / 2.f, 11.f });
    root->addChild(strip);

    auto color = textOn(tier.color);
    auto name = label(tier.name, "bigFont.fnt", 0.38f, width * 0.6f);
    name->setColor(color);
    name->setAnchorPoint({ 0.f, 0.5f });
    name->setPosition({ 12.f, 11.5f });
    root->addChild(name);

    auto range = label(fmt::format(fmt::runtime(ill::T("#{} a #{}", "#{} to #{}")), tier.firstRank, tier.lastRank), "bigFont.fnt", 0.3f, width * 0.3f);
    range->setColor(color);
    range->setAnchorPoint({ 1.f, 0.5f });
    range->setPosition({ width - 12.f, 11.5f });
    root->addChild(range);
    return root;
}

// Onglet Favoris : puces des favoris et des listes perso, plus un bandeau
// quand des niveaux suivis ont bouge.
CCNode* ImpossibleLevelsLayer::createCollections(float width) {
    auto* user = ill::UserData::get();
    const size_t changes = ill::trackedChanges().size();

    const float chipHeight = 20.f, gap = 5.f, inner = width - 16.f;
    struct Placed { CCNode* node; float x; int row; };
    std::vector<Placed> placed;
    float x = 0.f;
    int rows = 1;

    auto addChip = [&](std::string const& text, ccColor3B color, std::function<void()> action) {
        auto lbl = label(text, "bigFont.fnt", 0.3f, 150.f);
        CCSize size { lbl->getScaledContentSize().width + 16.f, chipHeight };
        auto root = CCNode::create();
        root->setContentSize(size);
        root->setAnchorPoint({ 0.5f, 0.5f });
        auto bg = panel(size, color, 235);
        bg->setPosition(size / 2.f);
        root->addChild(bg);
        lbl->setPosition({ size.width / 2.f, size.height / 2.f + 0.5f });
        root->addChild(lbl);
        auto button = Button::createWithNode(root, [action = std::move(action)](Button*) { action(); });
        button->setScaleMultiplier(1.06f);
        button->setSwallowTouches(false);
        button->setDragCancelDistance(10.f);

        if (x > 0.f && x + size.width > inner) {
            x = 0.f;
            rows++;
        }
        placed.push_back({ button, x + size.width / 2.f, rows - 1 });
        x += size.width + gap;
    };

    auto select = [this](int index) {
        if (s_state.personalList == index) return;
        s_state.personalList = index;
        s_state.page = 0;
        m_animateRows = true;
        playSound("gold02.ogg");
        // Differe : la puce touchee fait partie de la page reconstruite.
        this->scheduleOnce(schedule_selector(ImpossibleLevelsLayer::onDeferredRefresh), 0.f);
    };
    addChip(fmt::format("{} ({})", ill::T("Favoris", "Favorites"), user->favorites().size()),
        s_state.personalList < 0 ? kAccent : kPanel, [select] { select(-1); });
    auto const& lists = user->lists();
    for (size_t i = 0; i < lists.size(); i++) {
        int index = static_cast<int>(i);
        addChip(fmt::format("{} ({})", lists[i].name, lists[i].levels.size()),
            s_state.personalList == index ? kAccent : kPanel, [select, index] { select(index); });
    }
    addChip(ill::T("+ Gerer", "+ Manage"), { 60, 74, 130 }, [this] { ill::explore::openLists(exploreContext()); });

    const float bannerHeight = changes > 0 ? 28.f : 0.f;
    const float chipsHeight = rows * (chipHeight + gap);
    const float height = 22.f + bannerHeight + chipsHeight + 6.f;

    auto root = CCNode::create();
    root->setContentSize({ width, height });
    root->setAnchorPoint({ 0.f, 0.f });

    auto title = label(ill::T("Mes collections", "My collections"), "goldFont.fnt", 0.48f);
    title->setAnchorPoint({ 0.f, 0.5f });
    title->setPosition({ 8.f, height - 11.f });
    root->addChild(title);

    if (changes > 0) {
        auto text = fmt::format(fmt::runtime(ill::T(
            changes > 1 ? "{} nouveautes sur tes niveaux suivis  >" : "{} nouveaute sur tes niveaux suivis  >",
            changes != 1 ? "{} updates on your tracked levels  >" : "{} update on your tracked levels  >")), changes);
        auto lbl = label(text, "bigFont.fnt", 0.32f, width - 40.f);
        CCSize size { width - 12.f, 22.f };
        auto node = CCNode::create();
        node->setContentSize(size);
        node->setAnchorPoint({ 0.5f, 0.5f });
        auto bg = panel(size, { 196, 140, 30 }, 240);
        bg->setPosition(size / 2.f);
        node->addChild(bg);
        lbl->setPosition({ size.width / 2.f, size.height / 2.f + 0.5f });
        node->addChild(lbl);
        auto button = Button::createWithNode(node, [this](Button*) {
            ill::explore::openWhatsNew(exploreContext());
            // La fenetre valide les nouveautes a l'ouverture : le bandeau part.
            this->scheduleOnce(schedule_selector(ImpossibleLevelsLayer::onDeferredRefresh), 0.f);
        });
        button->setScaleMultiplier(1.03f);
        button->setSwallowTouches(false);
        button->setDragCancelDistance(10.f);
        button->setPosition({ width / 2.f, height - 22.f - bannerHeight / 2.f });
        root->addChild(button);
        popIn(button, 0.05f);
    }

    const float chipsTop = height - 22.f - bannerHeight;
    for (auto const& chip : placed) {
        chip.node->setPosition({ 8.f + chip.x, chipsTop - chipHeight / 2.f - chip.row * (chipHeight + gap) });
        root->addChild(chip.node);
    }
    return root;
}

CCNode* ImpossibleLevelsLayer::createFeatured(float width, bool sectionTitle) {
    auto recent = ill::ImpossibleLevelsAPI::get()->filter(
        ListCategory::Recent, "", {}, ill::SortMode::RecentFirst);
    if (recent.empty()) return nullptr;

    const float cardHeight = 74.f;
    const float gap = 6.f;
    const size_t count = std::min<size_t>(3, recent.size());
    const float cardWidth = (width - 12.f - gap * 2.f) / 3.f;

    auto root = CCNode::create();
    const float bottom = sectionTitle ? 20.f : 6.f;
    root->setContentSize({ width, cardHeight + bottom + 22.f });
    root->setAnchorPoint({ 0.f, 0.f });

    auto title = label(ill::T("Derniers ajouts", "Recently added"), "goldFont.fnt", 0.48f);
    title->setAnchorPoint({ 0.f, 0.5f });
    title->setPosition({ 8.f, cardHeight + bottom + 11.f });
    root->addChild(title);

    for (size_t i = 0; i < count; i++) {
        auto card = ILLLevelCell::createCard(recent[i], { cardWidth, cardHeight },
            [this](auto const& lvl) { openDetails(lvl); });
        card->setPosition({ 6.f + cardWidth / 2.f + i * (cardWidth + gap), bottom + cardHeight / 2.f });
        root->addChild(card);
    }

    if (!sectionTitle) return root;
    auto section = label(ill::T("Liste complete", "Full list"), "goldFont.fnt", 0.48f);
    section->setAnchorPoint({ 0.f, 0.5f });
    section->setPosition({ 8.f, 8.f });
    root->addChild(section);
    return root;
}

// Met a jour tout ce qui entoure la liste, sans la reconstruire.
void ImpossibleLevelsLayer::updateChrome() {
    for (size_t i = 0; i < m_tabs.size(); i++) {
        bool active = i == static_cast<size_t>(s_state.category);
        m_tabs[i].background->setColor(active ? kAccent : kPanel);
        m_tabs[i].label->setColor(active ? ccWHITE : kMuted);
    }

    setText(m_sortLabel, fmt::format(fmt::runtime(ill::T("Tri : {}", "Sort: {}")), ill::sortModeName(s_state.sort)), 94.f, 0.34f);
    setText(m_pageLabel, fmt::format("Page {} / {}", s_state.page + 1, m_pageCount), 74.f, 0.34f);
    m_prevBtn->setVisible(s_state.page > 0);
    m_nextBtn->setVisible(s_state.page + 1 < m_pageCount);
    m_clearSearchBtn->setVisible(!s_state.search.empty());

    int active = s_state.filters.activeCount();
    m_filterBadge->setString(std::to_string(active).c_str());
    m_filterBadge->setVisible(active > 0);
    m_filterBadgeBg->setVisible(active > 0);
    // Palier actif : son nom remplace "Paliers", la croix en sort.
    auto const* tier = activeTier();
    m_tiersBg->setColor(tier ? tier->color : kPanel);
    setText(m_tiersLabel, tier ? tier->name : std::string(ill::T("Paliers", "Tiers")), 46.f, 0.34f);
    m_tiersClearBtn->setVisible(tier != nullptr);
    if (m_exploreDot) {
        auto const& daily = ill::refreshDaily();
        bool dailyPending = !daily.done && ill::dailyLevel() != nullptr;
        m_exploreDot->setVisible(dailyPending || !ill::trackedChanges().empty());
    }

    bool hasData = !ill::ImpossibleLevelsAPI::get()->cached().empty();
    bool empty = m_results.empty();
    bool narrowed = active > 0 || !s_state.search.empty();

    m_spinner->setVisible(m_loading && !hasData);
    m_retryBtn->setVisible(!m_loading && !hasData);
    m_resetBtn->setVisible(hasData && empty && narrowed);
    m_statusLabel->setVisible(empty && !(m_loading && !hasData));

    std::string status;
    if (!hasData) {
        status = fmt::format(fmt::runtime(ill::T("Chargement impossible\n{}", "Loading failed\n{}")), m_error);
    } else if (narrowed) {
        status = ill::T("Aucun niveau ne correspond\na ta recherche ou a tes filtres",
            "No level matches\nyour search or filters");
    } else if (s_state.category == ListCategory::Favorites && s_state.personalList >= 0) {
        status = ill::T("Cette liste est vide\nAjoute des niveaux depuis leur fiche",
            "This list is empty\nAdd levels from their details page");
    } else if (s_state.category == ListCategory::Favorites) {
        status = ill::T("Aucun favori pour l'instant\nTouche l'etoile d'un niveau pour l'ajouter",
            "No favorites yet\nTap a level's star to add it");
    } else if (s_state.category == ListCategory::Progress) {
        status = ill::T("Aucun niveau de la liste commence\nJoues-en un et il apparaitra ici",
            "No list level started yet\nPlay one and it will show up here");
    } else {
        status = ill::T("La liste est vide", "The list is empty");
    }
    setText(m_statusLabel, status, m_scrollLayer->getContentSize().width - 30.f, 0.4f);
}

void ImpossibleLevelsLayer::setCategory(ListCategory category) {
    if (s_state.category == category) {
        m_scrollLayer->scrollToTop();
        return;
    }
    s_state.category = category;
    s_state.page = 0;
    m_animateRows = true;
    refresh(false);
}

void ImpossibleLevelsLayer::setPage(int page) {
    m_searchInput->unfocus();
    page = std::clamp(page, 0, m_pageCount - 1);
    if (page == s_state.page) return;
    s_state.page = page;
    m_animateRows = true;
    buildPage(false);
    updateChrome();
}

void ImpossibleLevelsLayer::setSearch(std::string const& text) {
    this->unschedule(schedule_selector(ImpossibleLevelsLayer::onSearchDebounced));
    m_searchInput->setString(text);
    s_state.search = text;
    s_state.page = 0;
    refresh(false);
}

void ImpossibleLevelsLayer::onSearchDebounced(float) {
    if (s_state.search == m_pendingSearch) return;
    s_state.search = m_pendingSearch;
    s_state.page = 0;
    refresh(false);
}

void ImpossibleLevelsLayer::resetFilters() {
    s_state.filters = {};
    setSearch("");
}

void ImpossibleLevelsLayer::openCommunity() {
    m_searchInput->unfocus();
    if (auto popup = CommunityPopup::create(popupCallbacks())) popup->show();
}

void ImpossibleLevelsLayer::openTiers() {
    m_searchInput->unfocus();
    auto const* current = activeTier();
    auto popup = TierPopup::create([this](ill::Tier const* tier) {
        if (!tier) {
            clearTier();
            return;
        }
        s_state.filters = {};
        s_state.filters.minRank = tier->firstRank;
        s_state.filters.maxRank = tier->lastRank;
        s_state.category = ListCategory::All;
        s_state.sort = ill::SortMode::Rank;
        setSearch("");
    }, current ? current->firstRank : 0);
    if (popup) popup->show();
}

ill::Tier const* ImpossibleLevelsLayer::activeTier() const {
    if (s_state.filters.minRank <= 0 || s_state.filters.maxRank <= 0) return nullptr;
    for (auto const& tier : ill::ImpossibleLevelsAPI::get()->tiers()) {
        if (tier.firstRank == s_state.filters.minRank && tier.lastRank == s_state.filters.maxRank) return &tier;
    }
    return nullptr;
}

void ImpossibleLevelsLayer::clearTier() {
    s_state.filters.minRank = 0;
    s_state.filters.maxRank = 0;
    s_state.page = 0;
    refresh(false);
}

LevelDetailsPopup::Callbacks ImpossibleLevelsLayer::popupCallbacks() {
    return {
        [this](auto const& lvl) { playLevel(lvl); },
        [this](auto const&) { onFavoriteChanged(); },
        [this](std::string const& creator) {
            closePopups();
            s_state.filters = {};
            s_state.category = ListCategory::All;
            setSearch("@" + creator);
        },
    };
}

ill::explore::Context ImpossibleLevelsLayer::exploreContext() {
    WeakRef<ImpossibleLevelsLayer> self = this;
    return {
        popupCallbacks(),
        [self](int index) {
            if (auto layer = self.lock()) layer->showPersonalList(index);
        },
        [self] {
            auto layer = self.lock();
            if (!layer) return;
            // Une liste a pu etre creee, videe ou supprimee.
            if (s_state.category == ListCategory::Favorites) {
                layer->scheduleOnce(schedule_selector(ImpossibleLevelsLayer::onDeferredRefresh), 0.f);
            } else {
                layer->updateChrome();
            }
        },
        [](size_t index) {
            int removed = static_cast<int>(index);
            if (s_state.personalList == removed) s_state.personalList = -1;
            else if (s_state.personalList > removed) s_state.personalList--;
        },
    };
}

void ImpossibleLevelsLayer::openExplore() {
    m_searchInput->unfocus();
    ill::explore::openHub(exploreContext());
}

void ImpossibleLevelsLayer::showPersonalList(int index) {
    s_state.personalList = index;
    s_state.category = ListCategory::Favorites;
    s_state.page = 0;
    m_animateRows = true;
    if (!s_state.search.empty()) {
        // setSearch reconstruit deja la page.
        setSearch("");
        return;
    }
    refresh(false);
}

void ImpossibleLevelsLayer::openFilters() {
    m_searchInput->unfocus();
    FilterPopup::create(s_state.filters,
        [this](ill::Filters const& filters) {
            s_state.filters = filters;
            s_state.page = 0;
            refresh(false);
        },
        [](ill::Filters const& filters) {
            return ill::ImpossibleLevelsAPI::get()->filter(
                s_state.category, s_state.search, filters, ill::SortMode::Rank, s_state.personalList).size();
        })->show();
}

void ImpossibleLevelsLayer::openRandom() {
    m_searchInput->unfocus();
    if (m_results.empty()) {
        Notification::create(ill::T("Aucun niveau dans cette liste", "No levels in this list"), NotificationIcon::Info)->show();
        return;
    }
    static std::mt19937 s_random { std::random_device {}() };
    std::uniform_int_distribution<size_t> pick(0, m_results.size() - 1);
    openDetails(m_results[pick(s_random)]);
}

void ImpossibleLevelsLayer::openDetails(ill::LevelPtr const& level) {
    m_searchInput->unfocus();
    ill::LevelList list = m_results;
    auto it = std::find_if(list.begin(), list.end(), [&](auto const& other) { return other->listId == level->listId; });
    size_t index = 0;
    if (it != list.end()) index = static_cast<size_t>(it - list.begin());
    else list = { level };

    auto popup = LevelDetailsPopup::create(std::move(list), index, popupCallbacks());
    if (popup) popup->show();
}

void ImpossibleLevelsLayer::onFavoriteChanged() {
    // Differe : l'appel vient d'un bouton de la ligne, qu'une reconstruction
    // immediate detruirait pendant son propre clic.
    if (s_state.category == ListCategory::Favorites) {
        this->scheduleOnce(schedule_selector(ImpossibleLevelsLayer::onDeferredRefresh), 0.f);
        return;
    }
    for (auto* node : CCArrayExt<CCNode*>(m_scrollLayer->m_contentLayer->getChildren())) {
        if (auto* cell = typeinfo_cast<ILLLevelCell*>(node)) cell->updateFavorite();
    }
}

void ImpossibleLevelsLayer::onDeferredRefresh(float) {
    refresh(true);
}

void ImpossibleLevelsLayer::onEnter() {
    CCLayer::onEnter();
    // Retour d'un niveau : la progression a pu changer.
    if (m_enteredOnce && std::string(m_searchInput->getString()) != s_state.search) {
        m_searchInput->setString(s_state.search);
    }
    if (m_enteredOnce && !m_results.empty()) {
        updateProgressLabel();
        refresh(true);
    }
    m_enteredOnce = true;
}

void ImpossibleLevelsLayer::onExit() {
    if (m_built) s_state.scroll = m_scrollLayer->getScrollFromTop();
    saveState();
    ill::ThumbnailCache::get()->dropQueued();
    ill::BannerCache::get()->dropQueued();

    // GameLevelManager garde un pointeur nu vers ce layer pendant qu'il
    // charge un niveau.
    auto* glm = GameLevelManager::sharedState();
    if (glm->m_levelManagerDelegate == this) glm->m_levelManagerDelegate = nullptr;
    finishLoading();
    CCLayer::onExit();
}

void ImpossibleLevelsLayer::switchList() {
    auto* director = CCDirector::sharedDirector();
    if (typeinfo_cast<CCTransitionScene*>(director->getRunningScene())) return;
    auto current = ill::ImpossibleLevelsAPI::active();
    ill::ImpossibleLevelsAPI::setActive(current == ill::ListType::ILL ? ill::ListType::SLL : ill::ListType::ILL);

    // Tags, paliers, recherche et listes perso ne valent que pour une liste.
    // m_built a false : onExit ne garde pas la position de l'ancienne liste.
    m_built = false;
    s_state.filters = {};
    s_state.search.clear();
    s_state.page = 0;
    s_state.scroll = 0.f;
    s_state.personalList = -1;

    auto* glm = GameLevelManager::sharedState();
    if (glm->m_levelManagerDelegate == this) glm->m_levelManagerDelegate = nullptr;
    finishLoading();
    director->replaceScene(CCTransitionFade::create(0.4f, scene()));
}

void ImpossibleLevelsLayer::keyBackClicked() {
    // Sinon une reponse arrivant pendant la transition ouvre le niveau.
    auto* glm = GameLevelManager::sharedState();
    if (glm->m_levelManagerDelegate == this) glm->m_levelManagerDelegate = nullptr;
    finishLoading();
    CCDirector::sharedDirector()->popSceneWithTransition(0.4f, kPopTransitionFade);
}

void ImpossibleLevelsLayer::keyDown(enumKeyCodes key, double timestamp) {
    auto* scene = CCScene::get();
    bool popupOpen = scene && scene->getChildByType<FLAlertLayer>(0);
    if (popupOpen || m_searchInput->isFocused()) return;

    switch (key) {
        case enumKeyCodes::KEY_Left:
        case enumKeyCodes::KEY_ArrowLeft:
            setPage(s_state.page - 1);
            break;
        case enumKeyCodes::KEY_Right:
        case enumKeyCodes::KEY_ArrowRight:
            setPage(s_state.page + 1);
            break;
        case enumKeyCodes::KEY_F5:
            reloadData(true);
            break;
        default:
            CCLayer::keyDown(key, timestamp);
    }
}

void ImpossibleLevelsLayer::playLevel(ill::LevelPtr const& level) {
    m_searchInput->unfocus();
    if (level->levelID <= 0) {
        Notification::create(ill::T("L'ID de ce niveau est inconnu", "This level's ID is unknown"), NotificationIcon::Error)->show();
        return;
    }

    auto now = static_cast<long long>(std::time(nullptr));
    if (m_pendingLoadLevelID != 0 && now - m_pendingSince < 8) return;

    auto* glm = GameLevelManager::sharedState();
    if (auto* saved = glm->getSavedLevel(level->levelID)) {
        openLevelInfo(saved);
        return;
    }

    finishLoading();
    m_pendingLoadLevelID = level->levelID;
    m_pendingSince = now;
    m_loadingToast = Notification::create(fmt::format(fmt::runtime(ill::T("Chargement de {}...", "Loading {}...")), level->name), NotificationIcon::Loading, 8.f);
    m_loadingToast->show();

    auto* search = GJSearchObject::create(SearchType::Search, std::to_string(level->levelID));
    m_pendingKey = search->getKey();
    glm->m_levelManagerDelegate = this;
    glm->getOnlineLevels(search);
}

void ImpossibleLevelsLayer::openLevelInfo(GJGameLevel* level) {
    CCDirector::sharedDirector()->pushScene(
        CCTransitionFade::create(0.5f, LevelInfoLayer::scene(level, false)));
}

void ImpossibleLevelsLayer::finishLoading() {
    m_pendingLoadLevelID = 0;
    if (m_loadingToast) {
        m_loadingToast->cancel();
        m_loadingToast = nullptr;
    }
}

void ImpossibleLevelsLayer::loadLevelsFinished(CCArray* levels, char const* key, int) {
    loadLevelsFinished(levels, key);
}

void ImpossibleLevelsLayer::loadLevelsFailed(char const* key, int) {
    loadLevelsFailed(key);
}

void ImpossibleLevelsLayer::loadLevelsFinished(CCArray* levels, char const* key) {
    if (m_pendingLoadLevelID == 0) return;

    GJGameLevel* found = nullptr;
    if (levels) {
        for (auto* lvl : CCArrayExt<GJGameLevel*>(levels)) {
            if (lvl->m_levelID.value() == m_pendingLoadLevelID) {
                found = lvl;
                break;
            }
        }
    }

    // Reponse tardive a une demande precedente.
    if (!found && key && m_pendingKey != key) return;

    GameLevelManager::sharedState()->m_levelManagerDelegate = nullptr;
    finishLoading();
    if (found) {
        openLevelInfo(found);
    } else {
        Notification::create(ill::T("Niveau introuvable sur les serveurs GD", "Level not found on the GD servers"), NotificationIcon::Error)->show();
    }
}

void ImpossibleLevelsLayer::loadLevelsFailed(char const* key) {
    if (m_pendingLoadLevelID == 0 || (key && m_pendingKey != key)) return;
    GameLevelManager::sharedState()->m_levelManagerDelegate = nullptr;
    finishLoading();
    Notification::create(ill::T("Les serveurs GD n'ont pas repondu", "The GD servers did not respond"), NotificationIcon::Error)->show();
}
