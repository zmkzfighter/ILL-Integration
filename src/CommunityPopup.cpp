#include "CommunityPopup.hpp"
#include "Lang.hpp"
#include "UIHelpers.hpp"
#include "UserData.hpp"
#include <Geode/ui/Button.hpp>
#include <Geode/ui/MDPopup.hpp>
#include <Geode/utils/web.hpp>
#include <algorithm>
#include <optional>

using namespace geode::prelude;
using namespace ill::ui;
using ill::ImpossibleLevelsAPI;

namespace {
    constexpr float kWidth = 400.f;
    constexpr float kHeight = 270.f;
    constexpr float kListWidth = 372.f;
    constexpr size_t kMaxRows = 100;   // construire 600 lignes fige le jeu

    ScrollLayer* addList(CCNode* parent, float bottom, float top) {
        auto bg = panel({ kListWidth + 8.f, top - bottom + 8.f }, kPanel, 170);
        bg->setPosition({ kWidth / 2.f, (top + bottom) / 2.f });
        parent->addChild(bg);
        auto list = ScrollLayer::create({ kListWidth, top - bottom });
        list->setPosition({ kWidth / 2.f, (top + bottom) / 2.f });
        list->setID("list"_spr);
        parent->addChild(list, 1);
        return list;
    }

    void openLevel(ill::LevelPtr const& level, LevelDetailsPopup::Callbacks const& callbacks) {
        if (!level) return;
        if (auto popup = LevelDetailsPopup::create({ level }, 0, callbacks)) popup->show();
    }

    CCNode* recordRow(ImpossibleLevelsAPI::PlayerRecord const& item, bool showPlayer, LevelDetailsPopup::Callbacks const& callbacks) {
        auto const& record = *item.record;
        RowSpec spec;
        spec.lead = fmt::format("#{}", item.level->rank);
        spec.leadColor = rankColor(item.level->rank);
        spec.title = item.level->name;
        spec.subtitle = showPlayer ? record.player : fmt::format("{:.0f} points", record.points);
        if (record.fps > 0.0) spec.subtitle += fmt::format("  -  {:.0f} FPS{}", record.fps, record.cbs ? " CBS" : "");
        auto date = ill::formatDate(record.timestamp > 0 ? record.timestamp : record.addedTimestamp);
        if (!date.empty()) spec.subtitle += "  -  " + date;
        spec.value = record.runString();
        spec.valueColor = record.length() >= 100.0 ? kGreen : kYellow;
        return listRow({ kListWidth, 32.f }, spec, [level = item.level, callbacks] { openLevel(level, callbacks); });
    }
}

// --- CommunityPopup

CommunityPopup* CommunityPopup::create(LevelDetailsPopup::Callbacks callbacks) {
    auto ret = new CommunityPopup();
    if (ret->init(std::move(callbacks))) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool CommunityPopup::init(LevelDetailsPopup::Callbacks callbacks) {
    if (!Popup::init(kWidth, kHeight, "GJ_square02.png")) return false;
    m_callbacks = std::move(callbacks);
    this->setID("CommunityPopup"_spr);
    this->setTitle(ill::T("Communaute", "Community"));

    char const* names[] = {
        ill::T("Classement", "Leaderboard"), ill::T("Derniers records", "Latest records"), ill::T("Ex-numeros 1", "Former #1s")
    };
    for (size_t i = 0; i < m_tabs.size(); i++) {
        CCSize size { 112.f, 20.f };
        auto node = CCNode::create();
        node->setContentSize(size);
        node->setAnchorPoint({ 0.5f, 0.5f });
        auto bg = panel(size, kPanel);
        bg->setPosition(size / 2.f);
        node->addChild(bg);
        auto lbl = label(names[i], "bigFont.fnt", 0.32f, size.width - 10.f);
        lbl->setPosition(size / 2.f);
        node->addChild(lbl);
        m_tabs[i] = { bg, lbl };

        auto btn = CCMenuItemExt::createSpriteExtra(node, [this, i](auto*) { select(static_cast<Tab>(i)); });
        m_buttonMenu->addChildAtPosition(btn, Anchor::Top, ccp((static_cast<float>(i) - 1.f) * 118.f, -48.f));
    }

    m_search = TextInput::create(kListWidth / 0.8f, ill::T("Chercher un joueur", "Find a player"));
    m_search->setScale(0.8f);
    m_search->setCallback([this](std::string const&) { showLeaderboard(); });
    m_mainLayer->addChildAtPosition(m_search, Anchor::Top, ccp(0.f, -76.f));

    m_list = addList(m_mainLayer, 20.f, kHeight - 98.f);

    auto site = label(ill::T("Site web", "Website"), "bigFont.fnt", 0.3f);
    auto siteNode = CCNode::create();
    siteNode->setContentSize({ 54.f, 18.f });
    siteNode->setAnchorPoint({ 0.5f, 0.5f });
    auto siteBg = panel({ 54.f, 18.f }, kPanel);
    siteBg->setPosition({ 27.f, 9.f });
    siteNode->addChild(siteBg);
    site->setPosition({ 27.f, 9.f });
    siteNode->addChild(site);
    m_buttonMenu->addChildAtPosition(
        CCMenuItemExt::createSpriteExtra(siteNode, [](auto*) { ImpossibleLevelsAPI::get()->openWebsite("/leaderboard"); }),
        Anchor::TopRight, ccp(-38.f, -20.f));

    select(Tab::Leaderboard);
    return true;
}

void CommunityPopup::select(Tab tab) {
    m_tab = tab;
    for (size_t i = 0; i < m_tabs.size(); i++) {
        bool active = i == static_cast<size_t>(tab);
        m_tabs[i].background->setColor(active ? kAccent : kPanel);
        m_tabs[i].label->setColor(active ? ccWHITE : kMuted);
    }
    m_search->unfocus();
    m_search->setVisible(tab == Tab::Leaderboard);
    m_search->setEnabled(tab == Tab::Leaderboard);

    switch (tab) {
        case Tab::Records:    showRecords(); break;
        case Tab::FormerTops: showFormerTops(); break;
        default:              showLeaderboard(); break;
    }
}

void CommunityPopup::showLeaderboard() {
    fillListMessage(m_list, ill::T("Chargement...", "Loading..."));
    Ref<CommunityPopup> self = this;
    ImpossibleLevelsAPI::get()->fetchNameStyles([self] {
    ImpossibleLevelsAPI::get()->fetchLeaderboard([self](auto const& entries, std::string const& error) {
        if (self->m_tab != Tab::Leaderboard) return;
        if (!error.empty()) {
            fillListMessage(self->m_list, fmt::format(fmt::runtime(ill::T("Classement indisponible\n{}", "Leaderboard unavailable\n{}")), error));
            return;
        }

        auto query = string::toLower(std::string(self->m_search->getString()));
        auto me = ill::UserData::get()->playerName();
        std::vector<CCNode*> rows;
        auto add = [&](ill::LeaderboardEntry const& entry, bool mine) {
            RowSpec spec;
            spec.lead = fmt::format("#{}", entry.place);
            spec.leadColor = rankColor(entry.place);
            spec.title = mine ? fmt::format(fmt::runtime(ill::T("{}  (toi)", "{}  (you)")), entry.name) : entry.name;
            spec.titleColors = ImpossibleLevelsAPI::get()->nameColors(entry.profileSlug);
            spec.subtitle = fmt::format(fmt::runtime(ill::T(
                entry.records > 1 ? "{} records" : "{} record",
                entry.records != 1 ? "{} records" : "{} record")), entry.records);
            spec.value = fmt::format("{:.0f} pts", entry.points);
            spec.valueColor = kYellow;
            if (mine) spec.background = kRowDone;
            rows.push_back(listRow({ kListWidth, 32.f }, spec, [popup = self.data(), name = entry.name] {
                if (auto player = PlayerPopup::create(name, popup->m_callbacks)) player->show();
            }));
        };

        // Ta place d'abord, sans avoir a defiler.
        if (query.empty() && !me.empty()) {
            for (auto const& entry : entries) {
                if (entry.nameLower == me) add(entry, true);
            }
        }
        for (auto const& entry : entries) {
            if (rows.size() >= kMaxRows) break;
            if (!query.empty() && entry.nameLower.find(query) == std::string::npos) continue;
            add(entry, !me.empty() && entry.nameLower == me);
        }
        if (rows.empty()) fillListMessage(self->m_list, ill::T("Aucun joueur trouve", "No player found"));
        else {
            fillList(self->m_list, rows);
            animateRows(self->m_list);
        }
    });
    });
}

void CommunityPopup::showRecords() {
    auto records = ImpossibleLevelsAPI::get()->latestRecords(60);
    std::vector<CCNode*> rows;
    for (auto const& item : records) rows.push_back(recordRow(item, true, m_callbacks));
    if (rows.empty()) fillListMessage(m_list, ill::T("Aucun record connu\nActualise la liste", "No known records\nRefresh the list"));
    else {
        fillList(m_list, rows);
        animateRows(m_list);
    }
}

void CommunityPopup::showFormerTops() {
    fillListMessage(m_list, ill::T("Chargement...", "Loading..."));
    Ref<CommunityPopup> self = this;
    ImpossibleLevelsAPI::get()->fetchFormerTops([self](auto const& tops, std::string const& error) {
        if (self->m_tab != Tab::FormerTops) return;
        if (!error.empty()) {
            fillListMessage(self->m_list, fmt::format(fmt::runtime(ill::T("Historique indisponible\n{}", "History unavailable\n{}")), error));
            return;
        }
        std::vector<CCNode*> rows;
        for (auto const& top : tops) {
            auto level = ImpossibleLevelsAPI::get()->byListID(top.listId);
            RowSpec spec;
            spec.lead = level ? fmt::format("#{}", level->rank) : "-";
            spec.leadColor = rankColor(level ? level->rank : 0);
            spec.title = level ? level->name : top.name;
            spec.subtitle = level ? fmt::format(fmt::runtime(ill::T("par {}", "by {}")), level->creditsString())
                                  : ill::T("absent de la liste actuelle", "not in the current list");
            spec.value = ill::formatDate(top.timestamp);
            spec.valueColor = kMuted;
            std::function<void()> open;
            if (level) open = [level, popup = self.data()] { openLevel(level, popup->m_callbacks); };
            rows.push_back(listRow({ kListWidth, 32.f }, spec, std::move(open)));
        }
        if (rows.empty()) fillListMessage(self->m_list, ill::T("Aucune donnee", "No data"));
        else {
            fillList(self->m_list, rows);
            animateRows(self->m_list);
        }
    });
}

// --- PlayerPopup

PlayerPopup* PlayerPopup::create(std::string const& player, LevelDetailsPopup::Callbacks callbacks) {
    auto ret = new PlayerPopup();
    if (ret->init(player, std::move(callbacks))) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool PlayerPopup::init(std::string const& player, LevelDetailsPopup::Callbacks callbacks) {
    if (!Popup::init(kWidth, kHeight, "GJ_square02.png")) return false;
    this->setID("PlayerPopup"_spr);
    this->setTitle(player, "bigFont.fnt", 0.6f, 22.f);
    auto slug = ImpossibleLevelsAPI::get()->profileSlug(player);
    m_title->setLimitLabelWidth(kWidth - (slug.empty() ? 90.f : 160.f), 0.6f, 0.1f);
    colorLetters(m_title, ImpossibleLevelsAPI::get()->nameColors(slug));
    if (!slug.empty()) {
        auto profile = textButton(ill::T("Profil", "Profile"), { 58.f, 22.f }, kAccent, [slug] {
            ImpossibleLevelsAPI::get()->openWebsite("/profile/" + slug);
        }, 0.32f);
        m_buttonMenu->addChildAtPosition(profile, Anchor::TopRight, ccp(-40.f, -22.f));
    }

    auto records = ImpossibleLevelsAPI::get()->recordsOf(player);
    size_t completed = 0;
    int hardest = 0;
    for (auto const& item : records) {
        if (item.record->length() < 100.0) continue;
        completed++;
        if (hardest == 0 || item.level->rank < hardest) hardest = item.level->rank;
    }
    auto text = fmt::format(fmt::runtime(ill::T(
            records.size() > 1 ? "{} records" : "{} record",
            records.size() != 1 ? "{} records" : "{} record")), records.size())
        + fmt::format(fmt::runtime(ill::T(
            completed > 1 ? "   |   {} niveaux reussis" : "   |   {} niveau reussi",
            completed != 1 ? "   |   {} levels completed" : "   |   {} level completed")), completed);
    if (hardest > 0) text += fmt::format(fmt::runtime(ill::T("   |   le plus dur : #{}", "   |   hardest: #{}")), hardest);
    auto summary = label(text, "chatFont.fnt", 0.6f, kListWidth);
    summary->setColor(kMuted);
    m_mainLayer->addChildAtPosition(summary, Anchor::Top, ccp(0.f, -44.f));

    auto list = addList(m_mainLayer, 20.f, kHeight - 62.f);
    std::vector<CCNode*> rows;
    for (auto const& item : records) {
        if (rows.size() >= kMaxRows) break;
        rows.push_back(recordRow(item, false, callbacks));
    }
    if (rows.empty()) fillListMessage(list, ill::T("Aucun record connu pour ce joueur", "No known records for this player"));
    else {
        fillList(list, rows);
        animateRows(list);
    }
    return true;
}

namespace {
    constexpr float kTierRowHeight = 38.f;

    struct TierRowSpec {
        std::string name;
        std::string detail;
        ccColor3B color;
        int total = 0;
        int completed = 0;
        bool active = false;
        ccColor3B color2 { 255, 255, 255 };
        bool gradient = false;
    };

    // Ligne de palier : bande de couleur, nom, rangs, compteur et jauge.
    // Les couleurs de palier du site vont jusqu'au noir : sur une ligne sombre
    // la barre et la jauge disparaissaient, on les eclaircit vers le blanc.
    ccColor3B liftDark(ccColor3B c) {
        int lum = (c.r * 299 + c.g * 587 + c.b * 114) / 1000;
        if (lum >= 90) return c;
        float t = static_cast<float>(90 - lum) / 180.f;
        auto mix = [t](GLubyte v) { return static_cast<GLubyte>(v + (255 - v) * t); };
        return { mix(c.r), mix(c.g), mix(c.b) };
    }

    CCNode* tierRow(TierRowSpec const& spec, std::function<void()> action) {
        CCSize size { kListWidth, kTierRowHeight };
        float h = size.height;
        ccColor3B tone = liftDark(spec.color);
        auto root = CCNode::create();
        root->setContentSize(size);
        root->setAnchorPoint({ 0.5f, 0.5f });

        if (spec.active) {
            auto ring = panel({ size.width - 2.f, h - 1.f }, kAccent, 255);
            ring->setPosition(size / 2.f);
            root->addChild(ring, -2);
        }
        auto bg = panel({ size.width - 4.f, h - 3.f }, spec.active ? ccColor3B { 44, 62, 116 } : kRow, spec.active ? 255 : 215);
        bg->setPosition(size / 2.f);
        root->addChild(bg, -1);

        auto tone2 = liftDark(spec.color2);
        CCLayerColor* bar = spec.gradient
            ? CCLayerGradient::create({ tone.r, tone.g, tone.b, 255 }, { tone2.r, tone2.g, tone2.b, 255 })
            : CCLayerColor::create({ tone.r, tone.g, tone.b, 255 });
        bar->setContentSize({ 4.f, h - 14.f });
        bar->setPosition({ 9.f, 7.f });
        root->addChild(bar);

        constexpr float gauge = 78.f;
        float right = size.width - 12.f;
        bool done = spec.total > 0 && spec.completed >= spec.total;
        auto count = label(fmt::format("{} / {}", spec.completed, spec.total), "bigFont.fnt", 0.32f, gauge);
        count->setColor(done ? kYellow : spec.completed > 0 ? kGreen : kMuted);
        count->setAnchorPoint({ 1.f, 0.5f });
        count->setPosition({ right, h * 0.66f });
        root->addChild(count);

        auto track = CCLayerColor::create({ 0, 0, 0, 120 }, gauge, 4.f);
        track->setPosition({ right - gauge, h * 0.28f - 2.f });
        root->addChild(track);
        float ratio = spec.total > 0 ? static_cast<float>(spec.completed) / static_cast<float>(spec.total) : 0.f;
        if (ratio > 0.f) {
            auto fill = CCLayerColor::create({ tone.r, tone.g, tone.b, 255 }, std::max(2.f, gauge * ratio), 4.f);
            fill->setPosition(track->getPosition());
            root->addChild(fill);
        }
        auto percent = label(fmt::format("{}%", spec.total > 0 ? spec.completed * 100 / spec.total : 0), "bigFont.fnt", 0.22f);
        percent->setColor(kMuted);
        percent->setAnchorPoint({ 1.f, 0.5f });
        percent->setPosition({ right - gauge - 5.f, h * 0.28f });
        root->addChild(percent);

        float left = 21.f;
        float textWidth = right - gauge - 40.f - left;
        auto title = label(spec.name, "bigFont.fnt", 0.36f, textWidth - (spec.active ? 44.f : 0.f));
        title->setAnchorPoint({ 0.f, 0.5f });
        title->setPosition({ left, h * 0.66f });
        root->addChild(title);
        if (spec.active) {
            auto tag = pill(ill::T("ACTIF", "ACTIVE"), kAccent, ccWHITE);
            tag->setPosition({ left + title->getScaledContentSize().width + 6.f, h * 0.66f });
            root->addChild(tag);
        }
        auto detail = label(spec.detail, "chatFont.fnt", 0.44f, textWidth);
        detail->setColor(kMuted);
        detail->setAnchorPoint({ 0.f, 0.5f });
        detail->setPosition({ left, h * 0.28f });
        root->addChild(detail);

        auto holder = CCNode::create();
        holder->setContentSize(size);
        auto button = Button::createWithNode(root, [action = std::move(action)](Button*) {
            if (action) action();
        });
        button->setPosition(size / 2.f);
        button->setScaleMultiplier(0.98f);
        button->setSwallowTouches(false);
        button->setDragCancelDistance(10.f);
        holder->addChild(button);
        return holder;
    }
}

// --- TierPopup

TierPopup* TierPopup::create(SelectCallback select, int activeFirstRank) {
    auto ret = new TierPopup();
    if (ret->init(std::move(select), activeFirstRank)) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool TierPopup::init(SelectCallback select, int activeFirstRank) {
    if (!Popup::init(kWidth, kHeight, "GJ_square02.png")) return false;
    this->setID("TierPopup"_spr);
    this->setTitle(ill::T("Paliers de la liste", "List tiers"));

    auto infoIcon = CCSprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
    if (infoIcon) {
        infoIcon->setScale(0.75f);
        auto info = CCMenuItemExt::createSpriteExtra(infoIcon, [](auto*) {
            std::string md;
            for (auto const& tier : ImpossibleLevelsAPI::get()->tiers()) {
                md += fmt::format("**{}** (#{} - #{})\n\n", tier.name, tier.firstRank, tier.lastRank);
                if (!tier.description.empty()) md += tier.description + "\n\n";
            }
            if (!md.empty()) MDPopup::create(ill::T("Paliers", "Tiers"), md, "OK")->show();
        });
        m_buttonMenu->addChildAtPosition(info, Anchor::TopRight, ccp(-22.f, -22.f));
    }

    auto* api = ImpossibleLevelsAPI::get();
    auto list = addList(m_mainLayer, 20.f, kHeight - 42.f);
    std::vector<CCNode*> rows;
    CCNode* activeRow = nullptr;
    auto choose = [this, select](std::optional<ill::Tier> tier) {
        // Differe : fermer ici detruirait la ligne pendant son clic.
        queueInMainThread([self = Ref<TierPopup>(this), select, tier] {
            self->onClose(nullptr);
            if (select) select(tier ? &*tier : nullptr);
        });
    };
    auto add = [&](TierRowSpec const& spec, std::optional<ill::Tier> tier) {
        auto row = tierRow(spec, [choose, tier] { choose(tier); });
        if (spec.active) activeRow = row;
        rows.push_back(row);
    };
    auto countIn = [api](int first, int last) {
        std::pair<int, int> out { 0, 0 };
        for (auto const& level : api->cached()) {
            if (first > 0 && (level->rank < first || level->rank > last)) continue;
            out.first++;
            if (ill::UserData::get()->progress(level->levelID).completed) out.second++;
        }
        return out;
    };

    if (!api->tiers().empty()) {
        auto [total, completed] = countIn(0, 0);
        add({ ill::T("Toute la liste", "Whole list"),
            fmt::format(fmt::runtime(ill::T("{} niveaux  -  sans filtre de palier", "{} levels  -  no tier filter")), total),
            kAccent, total, completed, activeFirstRank <= 0 }, std::nullopt);
    }
    for (auto const& tier : api->tiers()) {
        auto [total, completed] = countIn(tier.firstRank, tier.lastRank);
        TierRowSpec spec { tier.name,
            fmt::format(fmt::runtime(ill::T("Rangs {} a {}  -  {} niveaux", "Ranks {} to {}  -  {} levels")), tier.firstRank, tier.lastRank, total),
            tier.color, total, completed, tier.firstRank == activeFirstRank };
        spec.color2 = tier.color2;
        spec.gradient = tier.gradient;
        add(spec, tier);
    }
    if (rows.empty()) fillListMessage(list, ill::T("Paliers pas encore charges\nActualise la liste", "Tiers not loaded yet\nRefresh the list"));
    else {
        fillList(list, rows);
        animateRows(list);
        if (activeRow) {
            // Palier actif sous le haut de la vue, une ligne de marge au-dessus.
            float view = list->getContentSize().height;
            float total = list->m_contentLayer->getContentSize().height;
            float y = view - kTierRowHeight - activeRow->getPositionY() - activeRow->getContentSize().height;
            list->m_contentLayer->setPositionY(std::clamp(y, view - total, 0.f));
        }
    }
    return true;
}
