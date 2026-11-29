#include "LevelDetailsPopup.hpp"
#include "CommunityPopup.hpp"
#include "Explore.hpp"
#include "Insights.hpp"
#include "Lang.hpp"
#include "UIHelpers.hpp"
#include "UserData.hpp"
#include <Geode/utils/web.hpp>
#include <algorithm>
#include <cstdlib>

using namespace geode::prelude;
using namespace ill::ui;

namespace {
    constexpr float kWidth = 400.f;
    constexpr float kHeight = 270.f;

    std::string dateString(long long timestamp) {
        auto text = ill::formatDate(timestamp);
        return text.empty() ? ill::T("inconnue", "unknown") : text;
    }

    void setUsable(CCMenuItemSpriteExtra* item, bool usable) {
        item->setEnabled(usable);
        if (auto spr = typeinfo_cast<CCNodeRGBA*>(item->getNormalImage())) {
            spr->setCascadeColorEnabled(true);
            spr->setColor(usable ? ccWHITE : ccColor3B { 110, 110, 120 });
        }
    }
}

LevelDetailsPopup* LevelDetailsPopup::create(ill::LevelList levels, size_t index, Callbacks callbacks) {
    if (index >= levels.size()) return nullptr;
    auto ret = new LevelDetailsPopup();
    if (ret->init(std::move(levels), index, std::move(callbacks))) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool LevelDetailsPopup::init(ill::LevelList levels, size_t index, Callbacks callbacks) {
    if (!Popup::init(kWidth, kHeight, "GJ_square02.png")) return false;
    m_levels = std::move(levels);
    m_index = index;
    m_callbacks = std::move(callbacks);
    this->setID("LevelDetailsPopup"_spr);

    auto place = [this](CCNode* node, float x, float y) {
        m_buttonMenu->addChildAtPosition(node, Anchor::BottomLeft, ccp(x, y));
    };

    m_playBtn = addButton(ill::T("Jouer", "Play"), "GJ_button_01.png", 58.f, [this] {
        auto current = level();
        auto play = m_callbacks.play;
        this->onClose(nullptr);
        if (play) play(current);
    });
    m_videoBtn = addButton("Video", "GJ_button_06.png", 148.f, [this] {
        web::openLinkInBrowser(level()->videoUrl);
    });
    m_copyBtn = addButton(ill::T("Copier ID", "Copy ID"), "GJ_button_04.png", 240.f, [this] {
        clipboard::write(std::to_string(level()->levelID));
        Notification::create(fmt::format(fmt::runtime(ill::T("ID {} copie !", "ID {} copied!")), level()->levelID), NotificationIcon::Success)->show();
    });
    m_creatorBtn = addButton(ill::T("Createur", "Creator"), "GJ_button_02.png", 340.f, [this] {
        auto name = level()->creator;
        auto creator = m_callbacks.creator;
        this->onClose(nullptr);
        if (creator) creator(name);
    });

    auto starHolder = CCNode::create();
    starHolder->setContentSize({ 30.f, 30.f });
    starHolder->setAnchorPoint({ 0.5f, 0.5f });
    m_star = CCSprite::createWithSpriteFrameName("GJ_starsIcon_001.png");
    if (m_star) {
        limitNodeSize(m_star, { 24.f, 24.f }, 2.f, 0.05f);
        m_star->setPosition({ 15.f, 15.f });
        starHolder->addChild(m_star);
    }
    const float starScale = m_star ? m_star->getScale() : 1.f;
    place(CCMenuItemExt::createSpriteExtra(starHolder, [this, starHolder, starScale](auto*) {
        ill::UserData::get()->toggleFavorite(level()->listId);
        refresh();
        if (m_star && ill::UserData::get()->isFavorite(level()->listId)) {
            bounce(m_star, starScale, 1.45f);
            burst(starHolder, { 15.f, 15.f }, kYellow, 8, 26.f, 0.3f);
            playSound("gold01.ogg");
        }
        if (m_callbacks.favorite) m_callbacks.favorite(level());
    }), kWidth - 24.f, kHeight - 22.f);

    // Au-dessus de la vignette, qui est dans m_content.
    m_mainLayer->reorderChild(m_buttonMenu, 2);
    WeakRef<LevelDetailsPopup> weak = this;
    auto lists = textButton(ill::T("+ Listes", "+ Lists"), { 52.f, 16.f }, kPanel, [this, weak] {
        ill::explore::openListsFor(level(), [weak] {
            auto self = weak.lock();
            if (!self) return;
            self->refresh();
            if (self->m_callbacks.favorite) self->m_callbacks.favorite(self->level());
        });
    }, 0.26f);
    lists->setID("lists-button"_spr);
    place(lists, 20.f + 4.f + 26.f, 223.5f - 4.f - 8.f);
    auto share = textButton(ill::T("Partager", "Share"), { 52.f, 16.f }, kPanel, [this] {
        clipboard::write(ill::shareText(*level()));
        Notification::create(ill::T("Resume copie : colle-le sur Discord !", "Summary copied: paste it on Discord!"),
            NotificationIcon::Success)->show();
    }, 0.26f);
    share->setID("share-button"_spr);
    place(share, 200.f - 4.f - 26.f, 223.5f - 4.f - 8.f);

    if (auto song = CCSprite::createWithSpriteFrameName("GJ_musicIcon_001.png")) {
        limitNodeSize(song, { 20.f, 20.f }, 2.f, 0.05f);
        m_songBtn = CCMenuItemExt::createSpriteExtra(song, [this](auto*) {
            web::openLinkInBrowser(level()->songUrl);
        });
        m_songBtn->setID("song-button"_spr);
        place(m_songBtn, kWidth - 52.f, kHeight - 22.f);
    }

    char const* tabNames[] = { ill::T("Infos", "Info"), "Records", ill::T("Historique", "History") };
    for (size_t i = 0; i < m_tabs.size(); i++) {
        CCSize size { 54.f, 17.f };
        auto node = CCNode::create();
        node->setContentSize(size);
        node->setAnchorPoint({ 0.5f, 0.5f });
        auto bg = panel(size, kPanel);
        bg->setPosition(size / 2.f);
        node->addChild(bg);
        auto lbl = label(tabNames[i], "bigFont.fnt", 0.28f, size.width - 6.f);
        lbl->setPosition(size / 2.f);
        node->addChild(lbl);
        m_tabs[i] = { bg, lbl };
        place(CCMenuItemExt::createSpriteExtra(node, [this, i](auto*) {
            m_tab = static_cast<Tab>(i);
            refresh();
        }), 243.f + 57.f * i, 217.f);
    }

    // En 4:3 la fenetre laisse tres peu de marge autour de la fiche.
    const float margin = (CCDirector::sharedDirector()->getWinSize().width - kWidth) / 2.f;
    const float offset = std::min(18.f, margin - 12.f);

    auto arrow = [&](bool flip, float x, int delta) {
        auto spr = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
        spr->setFlipX(flip);
        spr->setScale(0.7f);
        auto btn = CCMenuItemExt::createSpriteExtra(spr, [this, delta](auto*) { move(delta); });
        place(btn, x, kHeight / 2.f);
        return btn;
    };
    m_prevBtn = arrow(false, -offset, -1);
    m_nextBtn = arrow(true, kWidth + offset, 1);

    this->setKeyboardEnabled(true);
    refresh();
    return true;
}

CCMenuItemSpriteExtra* LevelDetailsPopup::addButton(
    char const* text, char const* texture, float x, std::function<void()> action
) {
    auto spr = ButtonSprite::create(text, "goldFont.fnt", texture, 0.8f);
    spr->setScale(0.68f);
    auto btn = CCMenuItemExt::createSpriteExtra(spr, [action = std::move(action)](auto*) { action(); });
    m_buttonMenu->addChildAtPosition(btn, Anchor::BottomLeft, ccp(x, 26.f));
    return btn;
}

void LevelDetailsPopup::move(int delta) {
    auto next = static_cast<int>(m_index) + delta;
    if (next < 0 || next >= static_cast<int>(m_levels.size())) return;
    m_index = static_cast<size_t>(next);
    refresh();
    // La fiche suivante arrive du cote de la fleche touchee.
    slideIn(m_content, 0.f, 22.f * static_cast<float>(delta));
}

void LevelDetailsPopup::refresh() {
    auto const& lvl = *level();
    auto progress = ill::UserData::get()->progress(lvl.levelID);

    this->setTitle(lvl.name, "bigFont.fnt", 0.6f, 22.f);
    m_title->setLimitLabelWidth(kWidth - 140.f, 0.6f, 0.1f);

    if (m_content) m_content->removeFromParent();
    m_list = nullptr;
    m_content = CCNode::create();
    m_content->setContentSize(m_size);
    m_mainLayer->addChild(m_content, 1);

    // --- Gauche : image, progression, palier.
    CCSize thumbSize { 180.f, 101.f };
    auto frame = panel({ thumbSize.width + 6.f, thumbSize.height + 6.f }, rankColor(lvl.rank));
    frame->setPosition({ 110.f, 173.f });
    m_content->addChild(frame);

    auto thumb = Thumbnail::create(lvl.levelID, thumbSize);
    thumb->setPosition({ 110.f, 173.f });
    thumb->load(true);
    m_content->addChild(thumb);

    // Note perso en bandeau au bas de la vignette.
    auto const& note = ill::UserData::get()->note(lvl.listId);
    if (!note.empty()) {
        auto strip = CCLayerColor::create({ 0, 0, 0, 170 }, thumbSize.width, 15.f);
        strip->setPosition({ 20.f, 122.5f });
        m_content->addChild(strip);
        auto text = label(note, "chatFont.fnt", 0.5f, thumbSize.width - 10.f);
        text->setColor(kYellow);
        text->setPosition({ 110.f, 130.f });
        m_content->addChild(text);
    }

    auto bar = progressBar({ thumbSize.width, 8.f }, progress.percent, progress.completed ? kGreen : kAccent);
    bar->setPosition({ 20.f, 105.f });
    m_content->addChild(bar);
    // Repere du record mondial sur la barre personnelle.
    if (lvl.recordPercent > 0.0 && lvl.recordPercent < 100.0) {
        auto mark = CCLayerColor::create({ 255, 206, 84, 255 }, 2.f, 12.f);
        mark->setPosition({ 20.f + thumbSize.width * static_cast<float>(lvl.recordPercent) / 100.f - 1.f, 103.f });
        m_content->addChild(mark);
    }

    std::string state = ill::T("Pas encore essaye", "Not tried yet");
    bool aboveRecord = !progress.completed && lvl.recordPercent > 0.0 && progress.percent > lvl.recordPercent;
    if (progress.completed)      state = ill::T("Niveau reussi !", "Level completed!");
    else if (aboveRecord)        state = fmt::format(fmt::runtime(ill::T("{}% : au-dessus du record mondial !", "{}%: above the world record!")), progress.percent);
    else if (progress.started()) state = fmt::format(fmt::runtime(ill::T("Record {}%  -  entrainement {}%", "Best {}%  -  practice {}%")),
                                         progress.percent, progress.practice);
    if (progress.attempts > 0 && !aboveRecord) state += fmt::format(fmt::runtime(ill::T(progress.attempts > 1 ? "  -  {} essais" : "  -  {} essai",
        progress.attempts != 1 ? "  -  {} attempts" : "  -  {} attempt")), progress.attempts);
    auto stateLabel = label(state, "bigFont.fnt", 0.3f, thumbSize.width);
    stateLabel->setPosition({ 110.f, 93.f });
    stateLabel->setColor(progress.completed ? kGreen : aboveRecord ? kYellow : kMuted);
    m_content->addChild(stateLabel);

    if (auto* tier = ill::ImpossibleLevelsAPI::get()->tierOf(lvl.rank)) {
        auto tierPill = pill(tier->name, tier->color, textOn(tier->color));
        tierPill->setPosition({ 110.f - tierPill->getContentSize().width / 2.f, 77.f });
        m_content->addChild(tierPill);
    }
    buildTags();

    // --- Droite : contenu de l'onglet.
    auto info = panel({ 170.f, 144.f }, kPanel, 170);
    info->setPosition({ 300.f, 134.f });
    m_content->addChild(info);
    for (size_t i = 0; i < m_tabs.size(); i++) {
        bool active = i == static_cast<size_t>(m_tab);
        m_tabs[i].background->setColor(active ? kAccent : kPanel);
        m_tabs[i].label->setColor(active ? ccWHITE : kMuted);
    }
    if (!lvl.records.empty()) {
        m_tabs[1].label->setString(fmt::format("Records {}", lvl.records.size()).c_str());
    } else {
        m_tabs[1].label->setString("Records");
    }
    m_tabs[1].label->limitLabelWidth(48.f, 0.28f, 0.05f);

    if (m_tab == Tab::Info) {
        buildInfo();
    } else {
        m_list = ScrollLayer::create({ 164.f, 136.f });
        m_list->setPosition({ 300.f, 134.f });
        m_content->addChild(m_list, 1);
        if (m_tab == Tab::Records) buildRecords();
        else buildHistory();
    }

    if (m_star) markFavorite(m_star, ill::UserData::get()->isFavorite(lvl.listId));

    m_prevBtn->setVisible(m_index > 0);
    m_nextBtn->setVisible(m_index + 1 < m_levels.size());
    if (m_songBtn) m_songBtn->setVisible(!lvl.songUrl.empty());
    setUsable(m_playBtn, lvl.levelID > 0 && m_callbacks.play);
    setUsable(m_copyBtn, lvl.levelID > 0);
    setUsable(m_videoBtn, !lvl.videoUrl.empty());
    setUsable(m_creatorBtn, static_cast<bool>(m_callbacks.creator));
}

void LevelDetailsPopup::buildInfo() {
    auto const& lvl = *level();

    auto rank = label(lvl.rank > 0 ? fmt::format("#{}", lvl.rank) : ill::T("Non classe", "Unranked"), "bigFont.fnt", 0.55f, 80.f);
    rank->setAnchorPoint({ 0.f, 0.5f });
    rank->setColor(rankColor(lvl.rank));
    rank->setPosition({ 224.f, 193.f });
    m_content->addChild(rank);

    auto creator = label(fmt::format(fmt::runtime(ill::T("par {}", "by {}")), lvl.creator), "goldFont.fnt", 0.45f, 78.f);
    creator->setAnchorPoint({ 1.f, 0.5f });
    creator->setPosition({ 376.f, 193.f });
    m_content->addChild(creator);

    std::string record = ill::T("aucun", "none");
    if (!lvl.records.empty()) {
        auto const& best = lvl.records.front();
        record = fmt::format("{} {}", best.runString(), best.player);
    }
    auto added = lvl.addedString();
    std::pair<char const*, std::string> rows[] = {
        { ill::T("Statut", "Status"), lvl.cleared ? ill::T("Deja battu", "Beaten") : ill::T("Jamais battu", "Never beaten") },
        { "Record",        record },
        { ill::T("Points / note", "Points / rating"), fmt::format("{:.0f} / {:.1f}", lvl.points, lvl.rating) },
        { ill::T("Duree", "Length"), lvl.lengthString().empty() ? ill::T("inconnue", "unknown") : lvl.lengthString() },
        { "FPS",           lvl.fps > 0.0 ? fmt::format("{:.0f}", lvl.fps) : ill::T("inconnu", "unknown") },
        { "ID",            lvl.levelID > 0 ? std::to_string(lvl.levelID) : ill::T("inconnu", "unknown") },
        { ill::T("Sortie", "Released"), dateString(lvl.publishedTimestamp) },
        { ill::T("Ajout liste", "Added"), added.empty() ? dateString(lvl.addedTimestamp) : added },
        { ill::T("Versions GD", "GD versions"), lvl.versions.empty() ? ill::T("non precise", "not specified") : lvl.versions },
    };
    float y = 175.f;
    for (auto const& [title, value] : rows) {
        auto left = label(title, "bigFont.fnt", 0.28f, 70.f);
        left->setAnchorPoint({ 0.f, 0.5f });
        left->setColor(kMuted);
        left->setPosition({ 224.f, y });
        m_content->addChild(left);

        auto right = label(value, "bigFont.fnt", 0.28f, 88.f);
        right->setAnchorPoint({ 1.f, 0.5f });
        right->setPosition({ 376.f, y });
        m_content->addChild(right);
        y -= 12.8f;
    }
}

void LevelDetailsPopup::buildRecords() {
    auto current = level();
    std::vector<CCNode*> rows;
    for (auto const& record : current->records) {
        RowSpec spec;
        spec.title = record.player;
        spec.subtitle = record.fps > 0.0 ? fmt::format("{:.0f} FPS{}", record.fps, record.cbs ? " CBS" : "") : "";
        auto date = ill::formatDate(record.timestamp > 0 ? record.timestamp : record.addedTimestamp);
        if (!date.empty()) spec.subtitle += (spec.subtitle.empty() ? "" : "  -  ") + date;
        spec.value = record.runString();
        spec.valueColor = record.length() >= 100.0 ? kGreen : kYellow;
        rows.push_back(listRow({ 164.f, 32.f }, spec, [this, player = record.player] {
            if (auto popup = PlayerPopup::create(player, m_callbacks)) popup->show();
        }));
        if (record.videoUrl.starts_with("http")) {
            RowSpec video;
            video.title = ill::T("Voir la video de ce passage", "Watch the video of this run");
            video.background = kPillDark;
            rows.push_back(listRow({ 164.f, 20.f }, video, [url = record.videoUrl] { web::openLinkInBrowser(url); }));
        }
    }
    if (rows.empty()) fillListMessage(m_list, ill::T("Aucun record valide\nLa place est libre !", "No valid records\nThe spot is open!"));
    else {
        fillList(m_list, rows);
        animateRows(m_list);
    }
}

void LevelDetailsPopup::buildHistory() {
    fillListMessage(m_list, ill::T("Chargement...", "Loading..."));
    Ref<LevelDetailsPopup> self = this;
    auto listId = level()->listId;
    ill::ImpossibleLevelsAPI::get()->fetchRankHistory(listId, [self, listId](auto const& changes, std::string const& error) {
        // Entre-temps, l'onglet ou le niveau affiche a pu changer.
        if (!self->m_list || self->m_tab != Tab::History || self->level()->listId != listId) return;
        if (!error.empty()) {
            fillListMessage(self->m_list, fmt::format(fmt::runtime(ill::T("Historique indisponible\n{}", "History unavailable\n{}")), error));
            return;
        }
        std::vector<CCNode*> rows;
        for (auto const& change : changes) {
            RowSpec spec;
            bool up = change.newRank < change.oldRank;
            spec.title = fmt::format("#{} > #{}", change.oldRank, change.newRank);
            spec.subtitle = ill::formatDate(change.timestamp);
            spec.value = fmt::format("{}{}", up ? "+" : "-", std::abs(change.oldRank - change.newRank));
            spec.valueColor = up ? kGreen : kRed;
            rows.push_back(listRow({ 164.f, 28.f }, spec, nullptr));
        }
        if (rows.empty()) fillListMessage(self->m_list, ill::T("Aucun changement de rang", "No rank changes"));
        else {
            fillList(self->m_list, rows);
            animateRows(self->m_list);
        }
    });
}

// Ce qui ne rentre pas sur la ligne est omis.
void LevelDetailsPopup::buildTags() {
    float x = 20.f;
    for (int id : level()->tags) {
        auto* tag = ill::ImpossibleLevelsAPI::get()->tag(id);
        if (!tag) continue;
        auto node = pill(tag->name, kPillDark, kMuted);
        float width = node->getContentSize().width;
        if (x + width > kWidth - 18.f) break;
        node->setPosition({ x, 54.f });
        m_content->addChild(node);
        x += width + 3.f;
    }
}

void LevelDetailsPopup::keyDown(enumKeyCodes key, double timestamp) {
    switch (key) {
        case enumKeyCodes::KEY_Left:
        case enumKeyCodes::KEY_ArrowLeft:
            move(-1);
            return;
        case enumKeyCodes::KEY_Right:
        case enumKeyCodes::KEY_ArrowRight:
            move(1);
            return;
        default:
            Popup::keyDown(key, timestamp);
    }
}
