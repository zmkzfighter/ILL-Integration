#include "FilterPopup.hpp"
#include "UIHelpers.hpp"
#include <utility>

using namespace geode::prelude;
using namespace ill::ui;

namespace {
    int numberOf(TextInput* input) {
        auto value = numFromString<int>(std::string(input->getString()));
        return value.isOk() ? std::max(0, value.unwrap()) : 0;
    }

    CCMenuItemSpriteExtra* textButton(char const* text, char const* texture, float scale, std::function<void()> action) {
        auto spr = ButtonSprite::create(text, "goldFont.fnt", texture, 0.8f);
        spr->setScale(scale);
        return CCMenuItemExt::createSpriteExtra(spr, [action = std::move(action)](auto*) { action(); });
    }
}

FilterPopup* FilterPopup::create(ill::Filters const& filters, ApplyCallback apply, CountCallback count) {
    auto ret = new FilterPopup();
    if (ret->init(filters, std::move(apply), std::move(count))) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool FilterPopup::init(ill::Filters const& filters, ApplyCallback apply, CountCallback count) {
    if (!Popup::init(380.f, 262.f, "GJ_square02.png")) return false;
    m_filters = filters;
    m_apply = std::move(apply);
    m_count = std::move(count);
    this->setID("FilterPopup"_spr);
    this->setTitle("Filtres", "goldFont.fnt", 0.7f, 18.f);

    addTitle("Rang", 218.f);
    m_minInput = TextInput::create(64.f, "Min");
    m_maxInput = TextInput::create(64.f, "Max");
    for (auto [input, value, x] : { std::tuple { m_minInput, filters.minRank, 106.f },
                                    std::tuple { m_maxInput, filters.maxRank, 174.f } }) {
        input->setCommonFilter(CommonFilter::Uint);
        input->setMaxCharCount(5);
        input->setScale(0.8f);
        if (value > 0) input->setString(std::to_string(value));
        input->setCallback([this](std::string const&) { refresh(); });
        m_mainLayer->addChildAtPosition(input, Anchor::BottomLeft, ccp(x, 218.f));
    }
    auto dash = label("a", "bigFont.fnt", 0.35f);
    m_mainLayer->addChildAtPosition(dash, Anchor::BottomLeft, ccp(140.f, 218.f));

    float x = 208.f;
    for (int top : { 10, 100, 500 }) {
        x = addChip(fmt::format("Top {}", top), x, 218.f,
            [this, top] { return m_filters.minRank <= 1 && m_filters.maxRank == top; },
            [this, top] {
                m_minInput->setString("");
                m_maxInput->setString(std::to_string(top));
            });
    }

    addTitle("Statut", 184.f);
    x = 80.f;
    for (int i = 0; i < static_cast<int>(ill::ClearState::COUNT); i++) {
        auto state = static_cast<ill::ClearState>(i);
        x = addChip(ill::clearStateName(state), x, 184.f,
            [this, state] { return m_filters.clearState == state; },
            [this, state] { m_filters.clearState = state; });
    }

    addTitle("FPS", 152.f);
    x = 80.f;
    for (int fps : { 0, 60, 144, 240, 360 }) {
        x = addChip(fps == 0 ? "Tous" : std::to_string(fps), x, 152.f,
            [this, fps] { return m_filters.fps == fps; },
            [this, fps] { m_filters.fps = fps; });
    }

    addTitle("Duree", 120.f);
    x = 80.f;
    for (int i = 0; i < static_cast<int>(ill::LengthRange::COUNT); i++) {
        auto range = static_cast<ill::LengthRange>(i);
        x = addChip(ill::lengthRangeName(range), x, 120.f,
            [this, range] { return m_filters.length == range; },
            [this, range] { m_filters.length = range; });
    }

    addTitle("Options", 88.f);
    x = addChip("Jouables seulement", 80.f, 88.f,
        [this] { return m_filters.playableOnly; },
        [this] { m_filters.playableOnly = !m_filters.playableOnly; });
    addChip("Masquer mes reussites", x, 88.f,
        [this] { return m_filters.hideCompleted; },
        [this] { m_filters.hideCompleted = !m_filters.hideCompleted; });

    m_countLabel = label("", "bigFont.fnt", 0.4f);
    m_mainLayer->addChildAtPosition(m_countLabel, Anchor::Bottom, ccp(0.f, 60.f));

    m_buttonMenu->addChildAtPosition(textButton("Reinitialiser", "GJ_button_06.png", 0.7f, [this] {
        m_filters = {};
        m_minInput->setString("");
        m_maxInput->setString("");
        refresh();
    }), Anchor::Bottom, ccp(-70.f, 28.f));
    m_buttonMenu->addChildAtPosition(textButton("Appliquer", "GJ_button_01.png", 0.7f, [this] {
        readRanks();
        auto callback = m_apply;
        auto result = m_filters;
        this->onClose(nullptr);
        if (callback) callback(result);
    }), Anchor::Bottom, ccp(70.f, 28.f));

    refresh();
    return true;
}

void FilterPopup::addTitle(char const* text, float y) {
    auto lbl = label(text, "goldFont.fnt", 0.5f, 60.f);
    lbl->setAnchorPoint({ 0.f, 0.5f });
    m_mainLayer->addChildAtPosition(lbl, Anchor::BottomLeft, ccp(18.f, y));
}

// Renvoie l'abscisse ou placer le bouton suivant.
float FilterPopup::addChip(
    std::string const& text, float x, float y,
    std::function<bool()> active, std::function<void()> select
) {
    auto lbl = label(text, "bigFont.fnt", 0.3f);
    CCSize size { std::max(34.f, lbl->getScaledContentSize().width + 12.f), 20.f };

    auto node = CCNode::create();
    node->setContentSize(size);
    node->setAnchorPoint({ 0.5f, 0.5f });
    auto bg = panel(size, kPanel);
    bg->setPosition(size / 2.f);
    node->addChild(bg);
    lbl->setPosition(size / 2.f);
    node->addChild(lbl);

    auto btn = CCMenuItemExt::createSpriteExtra(node, [this, select = std::move(select)](auto*) {
        readRanks();
        select();
        refresh();
    });
    m_buttonMenu->addChildAtPosition(btn, Anchor::BottomLeft, ccp(x + size.width / 2.f, y));
    m_chips.push_back({ bg, std::move(active) });
    return x + size.width + 5.f;
}

void FilterPopup::readRanks() {
    m_filters.minRank = numberOf(m_minInput);
    m_filters.maxRank = numberOf(m_maxInput);
    // "50 a 10" donnait une liste vide sans rien expliquer.
    if (m_filters.minRank > 0 && m_filters.maxRank > 0 && m_filters.minRank > m_filters.maxRank) {
        std::swap(m_filters.minRank, m_filters.maxRank);
    }
}

void FilterPopup::refresh() {
    readRanks();
    for (auto const& chip : m_chips) {
        chip.background->setColor(chip.active() ? kAccent : kPanel);
    }
    if (m_countLabel && m_count) {
        auto count = m_count(m_filters);
        m_countLabel->setString(fmt::format("{} niveau{}", count, count > 1 ? "x" : "").c_str());
        m_countLabel->setColor(count > 0 ? kGreen : kRed);
    }
}

SortPopup* SortPopup::create(ill::SortMode current, std::function<void(ill::SortMode)> callback) {
    auto ret = new SortPopup();
    if (ret->init(current, std::move(callback))) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool SortPopup::init(ill::SortMode current, std::function<void(ill::SortMode)> callback) {
    if (!Popup::init(260.f, 190.f, "GJ_square02.png")) return false;
    this->setID("SortPopup"_spr);
    this->setTitle("Trier par");

    for (int i = 0; i < static_cast<int>(ill::SortMode::COUNT); i++) {
        auto mode = static_cast<ill::SortMode>(i);
        CCSize size { 108.f, 26.f };
        auto node = CCNode::create();
        node->setContentSize(size);
        node->setAnchorPoint({ 0.5f, 0.5f });
        auto bg = panel(size, mode == current ? kAccent : kPanel);
        bg->setPosition(size / 2.f);
        node->addChild(bg);
        auto lbl = label(ill::sortModeName(mode), "bigFont.fnt", 0.38f, size.width - 10.f);
        lbl->setPosition(size / 2.f);
        node->addChild(lbl);

        auto btn = CCMenuItemExt::createSpriteExtra(node, [this, mode, callback](auto*) {
            auto apply = callback;
            this->onClose(nullptr);
            if (apply) apply(mode);
        });
        m_buttonMenu->addChildAtPosition(btn, Anchor::Top,
            ccp(i % 2 == 0 ? -60.f : 60.f, -58.f - 34.f * (i / 2)));
    }
    return true;
}

PagePopup* PagePopup::create(int pageCount, std::function<void(int)> callback) {
    auto ret = new PagePopup();
    if (ret->init(pageCount, std::move(callback))) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool PagePopup::init(int pageCount, std::function<void(int)> callback) {
    if (!Popup::init(220.f, 130.f, "GJ_square02.png")) return false;
    this->setID("PagePopup"_spr);
    this->setTitle("Aller a la page");

    m_input = TextInput::create(110.f, fmt::format("1 - {}", pageCount));
    m_input->setCommonFilter(CommonFilter::Uint);
    m_input->setMaxCharCount(5);
    m_mainLayer->addChildAtPosition(m_input, Anchor::Center, ccp(0.f, 4.f));

    m_buttonMenu->addChildAtPosition(textButton("Aller", "GJ_button_01.png", 0.75f, [this, pageCount, callback] {
        int page = numberOf(m_input);
        if (page <= 0) return;
        auto apply = callback;
        this->onClose(nullptr);
        if (apply) apply(std::min(page, pageCount) - 1);
    }), Anchor::Bottom, ccp(0.f, 28.f));
    return true;
}
