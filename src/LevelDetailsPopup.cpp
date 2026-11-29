#include "LevelDetailsPopup.hpp"
#include "UIHelpers.hpp"
#include "UserData.hpp"
#include <ctime>

using namespace geode::prelude;
using namespace ill::ui;

namespace {
    constexpr float kWidth = 400.f;
    constexpr float kHeight = 240.f;

    std::string dateString(long long timestamp) {
        if (timestamp <= 0) return "inconnue";
        std::time_t t = static_cast<std::time_t>(timestamp);
        auto* tm = std::gmtime(&t);
        if (!tm) return "inconnue";
        return fmt::format("{:02d}/{:02d}/{}", tm->tm_mday, tm->tm_mon + 1, tm->tm_year + 1900);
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

    m_playBtn = addButton("Jouer", "GJ_button_01.png", 58.f, [this] {
        auto current = level();
        auto play = m_callbacks.play;
        this->onClose(nullptr);
        if (play) play(current);
    });
    m_videoBtn = addButton("Video", "GJ_button_06.png", 148.f, [this] {
        web::openLinkInBrowser(level()->videoUrl);
    });
    m_copyBtn = addButton("Copier ID", "GJ_button_04.png", 240.f, [this] {
        clipboard::write(std::to_string(level()->levelID));
        Notification::create(fmt::format("ID {} copie !", level()->levelID), NotificationIcon::Success)->show();
    });
    addButton("Createur", "GJ_button_02.png", 340.f, [this] {
        auto name = level()->creator;
        auto creator = m_callbacks.creator;
        this->onClose(nullptr);
        if (creator) creator(name);
    });

    auto hearts = CCNode::create();
    hearts->setContentSize({ 30.f, 30.f });
    hearts->setAnchorPoint({ 0.5f, 0.5f });
    for (auto [frame, slot] : { std::pair { "gj_heartOn_001.png", &m_heartOn },
                                std::pair { "gj_heartOff_001.png", &m_heartOff } }) {
        auto spr = CCSprite::createWithSpriteFrameName(frame);
        if (!spr) continue;
        limitNodeSize(spr, { 24.f, 24.f }, 2.f, 0.05f);
        spr->setPosition({ 15.f, 15.f });
        hearts->addChild(spr);
        *slot = spr;
    }
    place(CCMenuItemExt::createSpriteExtra(hearts, [this](auto*) {
        ill::UserData::get()->toggleFavorite(level()->listId);
        refresh();
        if (m_callbacks.favorite) m_callbacks.favorite(level());
    }), kWidth - 24.f, kHeight - 22.f);

    auto arrow = [&](bool flip, float x, int delta) {
        auto spr = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
        spr->setFlipX(flip);
        spr->setScale(0.7f);
        auto btn = CCMenuItemExt::createSpriteExtra(spr, [this, delta](auto*) { move(delta); });
        place(btn, x, kHeight / 2.f);
        return btn;
    };
    m_prevBtn = arrow(false, -18.f, -1);
    m_nextBtn = arrow(true, kWidth + 18.f, 1);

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
}

void LevelDetailsPopup::refresh() {
    auto const& lvl = *level();
    auto progress = ill::UserData::get()->progress(lvl.levelID);

    this->setTitle(lvl.name, "bigFont.fnt", 0.6f, 22.f);
    m_title->setLimitLabelWidth(kWidth - 90.f, 0.6f, 0.1f);

    if (m_content) m_content->removeFromParent();
    m_content = CCNode::create();
    m_content->setContentSize(m_size);
    m_mainLayer->addChild(m_content, 1);

    // --- Gauche : image et progression.
    CCSize thumbSize { 180.f, 101.f };
    auto frame = panel({ thumbSize.width + 6.f, thumbSize.height + 6.f }, rankColor(lvl.rank));
    frame->setPosition({ 110.f, 146.f });
    m_content->addChild(frame);

    auto thumb = Thumbnail::create(lvl.levelID, thumbSize);
    thumb->setPosition({ 110.f, 146.f });
    thumb->load();
    m_content->addChild(thumb);

    auto bar = progressBar({ thumbSize.width, 8.f }, progress.percent, progress.completed ? kGreen : kAccent);
    bar->setPosition({ 20.f, 78.f });
    m_content->addChild(bar);

    std::string state = "Pas encore essaye";
    if (progress.completed)      state = "Niveau reussi !";
    else if (progress.started()) state = fmt::format("Record {}%  -  entrainement {}%", progress.percent, progress.practice);
    if (progress.attempts > 0)   state += fmt::format("  -  {} essais", progress.attempts);
    auto stateLabel = label(state, "bigFont.fnt", 0.3f, thumbSize.width);
    stateLabel->setPosition({ 110.f, 65.f });
    stateLabel->setColor(progress.completed ? kGreen : kMuted);
    m_content->addChild(stateLabel);

    // --- Droite : classement, createur, informations.
    auto info = panel({ 168.f, 148.f }, kPanel, 170);
    info->setPosition({ 300.f, 127.f });
    m_content->addChild(info);

    auto rank = label(lvl.rank > 0 ? fmt::format("#{}", lvl.rank) : "Non classe", "bigFont.fnt", 0.6f, 80.f);
    rank->setAnchorPoint({ 0.f, 0.5f });
    rank->setColor(rankColor(lvl.rank));
    rank->setPosition({ 224.f, 186.f });
    m_content->addChild(rank);

    auto creator = label(fmt::format("par {}", lvl.creator), "goldFont.fnt", 0.45f, 78.f);
    creator->setAnchorPoint({ 1.f, 0.5f });
    creator->setPosition({ 376.f, 186.f });
    m_content->addChild(creator);

    auto added = lvl.addedString();
    std::pair<char const*, std::string> rows[] = {
        { "Statut",        lvl.cleared ? "Deja battu" : "Jamais battu" },
        { "Duree",         lvl.lengthString().empty() ? "inconnue" : lvl.lengthString() },
        { "FPS",           lvl.fps > 0.0 ? fmt::format("{:.0f}", lvl.fps) : "inconnu" },
        { "Note ILL",      fmt::format("{:.1f}", lvl.rating) },
        { "ID",            lvl.levelID > 0 ? std::to_string(lvl.levelID) : "inconnu" },
        { "Sortie",        dateString(lvl.publishedTimestamp) },
        { "Ajout liste",   added.empty() ? dateString(lvl.addedTimestamp) : added },
        { "Versions GD",   lvl.versions.empty() ? "non precise" : lvl.versions },
    };
    float y = 166.f;
    for (auto const& [title, value] : rows) {
        auto left = label(title, "bigFont.fnt", 0.3f, 70.f);
        left->setAnchorPoint({ 0.f, 0.5f });
        left->setColor(kMuted);
        left->setPosition({ 224.f, y });
        m_content->addChild(left);

        auto right = label(value, "bigFont.fnt", 0.3f, 88.f);
        right->setAnchorPoint({ 1.f, 0.5f });
        right->setPosition({ 376.f, y });
        m_content->addChild(right);
        y -= 14.5f;
    }

    bool favorite = ill::UserData::get()->isFavorite(lvl.listId);
    if (m_heartOn)  m_heartOn->setVisible(favorite);
    if (m_heartOff) m_heartOff->setVisible(!favorite);

    m_prevBtn->setVisible(m_index > 0);
    m_nextBtn->setVisible(m_index + 1 < m_levels.size());
    setUsable(m_playBtn, lvl.levelID > 0);
    setUsable(m_copyBtn, lvl.levelID > 0);
    setUsable(m_videoBtn, !lvl.videoUrl.empty());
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
