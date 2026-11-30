#include "CommunityPopup.hpp"
#include "Lang.hpp"
#include "UIHelpers.hpp"
#include "UserData.hpp"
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
        CCMenuItemExt::createSpriteExtra(siteNode, [](auto*) { ImpossibleLevelsAPI::openWebsite("/leaderboard"); }),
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
            spec.subtitle = level ? fmt::format(fmt::runtime(ill::T("par {}", "by {}")), level->creator)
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
    m_title->setLimitLabelWidth(kWidth - 90.f, 0.6f, 0.1f);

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

    auto* api = ImpossibleLevelsAPI::get();
    auto list = addList(m_mainLayer, 20.f, kHeight - 42.f);
    std::vector<CCNode*> rows;
    CCNode* activeRow = nullptr;
    auto addRow = [&](RowSpec spec, ccColor3B color, bool active, std::optional<ill::Tier> tier) {
        if (active) spec.background = { 58, 88, 160 };
        auto row = listRow({ kListWidth, 32.f }, spec, [this, select, tier] {
            // Differe : fermer ici detruirait la ligne pendant son clic.
            queueInMainThread([self = Ref<TierPopup>(this), select, tier] {
                self->onClose(nullptr);
                if (select) select(tier ? &*tier : nullptr);
            });
        });
        // Bord clair : les paliers sombres restent visibles sur la ligne.
        auto edge = CCLayerColor::create({ 255, 255, 255, 60 }, 5.f, 24.f);
        edge->setPosition({ 3.f, 4.f });
        row->addChild(edge, 2);
        auto strip = CCLayerColor::create({ color.r, color.g, color.b, 255 }, 3.f, 22.f);
        strip->setPosition({ 4.f, 5.f });
        row->addChild(strip, 3);
        if (active) activeRow = row;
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
        RowSpec spec;
        spec.title = ill::T("Toute la liste", "Whole list");
        spec.subtitle = ill::T("Retirer le filtre de palier", "Clear the tier filter");
        spec.value = fmt::format("{} / {}", completed, total);
        spec.valueColor = completed > 0 ? kGreen : kMuted;
        addRow(spec, kAccent, activeFirstRank <= 0, std::nullopt);
    }
    for (auto const& tier : api->tiers()) {
        auto [total, completed] = countIn(tier.firstRank, tier.lastRank);
        RowSpec spec;
        spec.title = tier.name;
        spec.subtitle = fmt::format(fmt::runtime(ill::T("Rangs {} a {}", "Ranks {} to {}")), tier.firstRank, tier.lastRank);
        spec.value = fmt::format("{} / {}", completed, total);
        spec.valueColor = completed > 0 ? kGreen : kMuted;
        addRow(spec, tier.color, tier.firstRank == activeFirstRank, tier);
    }
    if (rows.empty()) fillListMessage(list, ill::T("Paliers pas encore charges\nActualise la liste", "Tiers not loaded yet\nRefresh the list"));
    else {
        fillList(list, rows);
        animateRows(list);
        if (activeRow) {
            // Palier actif sous le haut de la vue, une ligne de marge au-dessus.
            float view = list->getContentSize().height;
            float total = list->m_contentLayer->getContentSize().height;
            float y = view - 34.f - activeRow->getPositionY() - activeRow->getContentSize().height;
            list->m_contentLayer->setPositionY(std::clamp(y, view - total, 0.f));
        }
    }
    return true;
}
