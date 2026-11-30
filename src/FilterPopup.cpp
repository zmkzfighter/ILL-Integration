#include "FilterPopup.hpp"
#include "Lang.hpp"
#include "UIHelpers.hpp"
#include <Geode/ui/Button.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <algorithm>
#include <unordered_map>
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
    if (!Popup::init(380.f, 290.f, "GJ_square02.png")) return false;
    m_filters = filters;
    m_apply = std::move(apply);
    m_count = std::move(count);
    this->setID("FilterPopup"_spr);
    this->setTitle(ill::T("Filtres", "Filters"), "goldFont.fnt", 0.7f, 18.f);

    addTitle(ill::T("Rang", "Rank"), 244.f);
    m_minInput = TextInput::create(64.f, "Min");
    m_maxInput = TextInput::create(64.f, "Max");
    for (auto [input, value, x] : { std::tuple { m_minInput, filters.minRank, 106.f },
                                    std::tuple { m_maxInput, filters.maxRank, 174.f } }) {
        input->setCommonFilter(CommonFilter::Uint);
        input->setMaxCharCount(5);
        input->setScale(0.8f);
        if (value > 0) input->setString(std::to_string(value));
        input->setCallback([this](std::string const&) { refresh(); });
        m_mainLayer->addChildAtPosition(input, Anchor::BottomLeft, ccp(x, 244.f));
    }
    auto dash = label(ill::T("a", "to"), "bigFont.fnt", 0.35f);
    m_mainLayer->addChildAtPosition(dash, Anchor::BottomLeft, ccp(140.f, 244.f));

    float x = 208.f;
    for (int top : { 10, 100, 500 }) {
        x = addChip(fmt::format("Top {}", top), x, 244.f,
            [this, top] { return m_filters.minRank <= 1 && m_filters.maxRank == top; },
            [this, top] {
                m_minInput->setString("");
                m_maxInput->setString(std::to_string(top));
            });
    }

    // Battu par n'importe quel joueur ; ta propre progression est sur la ligne "Toi".
    addTitle(ill::T("Monde", "World"), 212.f);
    x = 80.f;
    for (int i = 0; i < static_cast<int>(ill::ClearState::COUNT); i++) {
        auto state = static_cast<ill::ClearState>(i);
        x = addChip(ill::clearStateName(state), x, 212.f,
            [this, state] { return m_filters.clearState == state; },
            [this, state] { m_filters.clearState = state; });
    }
    addChip(ill::T("Jouables", "Playable"), x, 212.f,
        [this] { return m_filters.playableOnly; },
        [this] { m_filters.playableOnly = !m_filters.playableOnly; });

    addTitle("FPS", 180.f);
    x = 80.f;
    for (int fps : { 0, 60, 144, 240, 360 }) {
        x = addChip(fps == 0 ? ill::T("Tous", "All") : std::to_string(fps), x, 180.f,
            [this, fps] { return m_filters.fps == fps; },
            [this, fps] { m_filters.fps = fps; });
    }

    addTitle(ill::T("Duree", "Length"), 148.f);
    x = 80.f;
    for (int i = 0; i < static_cast<int>(ill::LengthRange::COUNT); i++) {
        auto range = static_cast<ill::LengthRange>(i);
        x = addChip(ill::lengthRangeName(range), x, 148.f,
            [this, range] { return m_filters.length == range; },
            [this, range] { m_filters.length = range; });
    }

    addTitle(ill::T("Toi", "You"), 116.f);
    x = addChip(ill::T("Tous", "All"), 80.f, 116.f,
        [this] { return m_filters.progress == 0; },
        [this] { m_filters.progress = 0; });
    auto mine = [&](char const* text, int bit) {
        x = addChip(text, x, 116.f,
            [this, bit] { return (m_filters.progress & bit) != 0; },
            [this, bit] {
                m_filters.progress ^= bit;
                // Les trois cochees reviennent a "Tous".
                if (m_filters.progress == ill::kProgressAll) m_filters.progress = 0;
            });
    };
    mine(ill::T("Pas joues", "Not played"), ill::kProgressNotPlayed);
    mine(ill::T("En cours", "In progress"), ill::kProgressStarted);
    mine(ill::T("Reussis", "Completed"), ill::kProgressCompleted);

    addTitle("Records", 84.f);
    x = 80.f;
    for (int i = 0; i < static_cast<int>(ill::RecordState::COUNT); i++) {
        auto state = static_cast<ill::RecordState>(i);
        x = addChip(ill::recordStateName(state), x, 84.f,
            [this, state] { return m_filters.records == state; },
            [this, state] { m_filters.records = state; });
    }
    // Cree avec son texte le plus long, qui fixe la largeur du bouton.
    addChip(ill::T("Tags : 00", "Tags: 00"), x, 84.f,
        [this] { return !m_filters.tags.empty() || !m_filters.excludedTags.empty(); },
        [this] {
            Ref<FilterPopup> self = this;
            auto selected = m_filters.tags;
            for (int id : m_filters.excludedTags) selected.push_back(-id);
            auto popup = TagPopup::create(selected, [self](std::vector<int> const& tags) {
                self->m_filters.tags.clear();
                self->m_filters.excludedTags.clear();
                for (int id : tags) (id > 0 ? self->m_filters.tags : self->m_filters.excludedTags).push_back(std::abs(id));
                self->refresh();
            });
            if (popup) popup->show();
        });
    m_tagLabel = m_chips.back().text;

    m_countLabel = label("", "bigFont.fnt", 0.4f);
    m_mainLayer->addChildAtPosition(m_countLabel, Anchor::Bottom, ccp(0.f, 60.f));

    m_buttonMenu->addChildAtPosition(textButton(ill::T("Reinitialiser", "Reset"), "GJ_button_06.png", 0.7f, [this] {
        m_filters = {};
        m_minInput->setString("");
        m_maxInput->setString("");
        refresh();
    }), Anchor::Bottom, ccp(-70.f, 28.f));
    m_buttonMenu->addChildAtPosition(textButton(ill::T("Appliquer", "Apply"), "GJ_button_01.png", 0.7f, [this] {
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
    m_chips.push_back({ bg, lbl, std::move(active) });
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
    if (m_tagLabel) {
        auto count = m_filters.tags.size() + m_filters.excludedTags.size();
        m_tagLabel->setString(count == 0
            ? "Tags..." : fmt::format(fmt::runtime(ill::T("Tags : {}", "Tags: {}")), count).c_str());
    }
    if (m_countLabel && m_count) {
        auto count = m_count(m_filters);
        m_countLabel->setString(fmt::format(fmt::runtime(ill::T(
            count > 1 ? "{} niveaux" : "{} niveau",
            count != 1 ? "{} levels" : "{} level")), count).c_str());
        m_countLabel->setColor(count > 0 ? kGreen : kRed);
    }
}

TagPopup* TagPopup::create(std::vector<int> selected, std::function<void(std::vector<int> const&)> callback) {
    auto ret = new TagPopup();
    if (ret->init(std::move(selected), std::move(callback))) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool TagPopup::init(std::vector<int> selected, std::function<void(std::vector<int> const&)> callback) {
    if (!Popup::init(400.f, 270.f, "GJ_square02.png")) return false;
    m_selected = std::move(selected);
    this->setID("TagPopup"_spr);
    this->setTitle(ill::T("Tags : bleu exige, rouge exclut", "Tags: blue required, red excluded"));

    auto* api = ill::ImpossibleLevelsAPI::get();
    std::unordered_map<int, int> uses;
    for (auto const& level : api->cached()) {
        for (int id : level->tags) uses[id]++;
    }
    // Les plus courants d'abord ; un tag sans niveau viderait la liste.
    std::vector<ill::Tag> tags;
    for (auto const& tag : api->tags()) {
        if (uses.contains(tag.id)) tags.push_back(tag);
    }
    std::stable_sort(tags.begin(), tags.end(), [&](auto const& a, auto const& b) { return uses[a.id] > uses[b.id]; });

    const CCSize listSize { 372.f, 172.f };
    auto bg = panel({ listSize.width + 8.f, listSize.height + 8.f }, kPanel, 170);
    m_mainLayer->addChildAtPosition(bg, Anchor::Center, ccp(0.f, 8.f));
    auto list = ScrollLayer::create(listSize);
    list->setID("tag-list"_spr);
    m_mainLayer->addChildAtPosition(list, Anchor::Center, ccp(0.f, 8.f));

    std::vector<CCNode*> rows;
    float x = 0.f;
    for (auto const& tag : tags) {
        auto lbl = label(fmt::format("{} ({})", tag.name, uses[tag.id]), "bigFont.fnt", 0.32f, 160.f);
        CCSize size { lbl->getScaledContentSize().width + 14.f, 22.f };
        if (rows.empty() || x + size.width > listSize.width - 4.f) {
            auto row = CCNode::create();
            row->setContentSize({ listSize.width, 27.f });
            rows.push_back(row);
            x = 6.f;
        }

        auto node = CCNode::create();
        node->setContentSize(size);
        node->setAnchorPoint({ 0.5f, 0.5f });
        // Un toucher exige le tag, le suivant l'exclut, le troisieme l'oublie.
        auto state = [this, id = tag.id] {
            if (std::find(m_selected.begin(), m_selected.end(), id) != m_selected.end()) return 1;
            if (std::find(m_selected.begin(), m_selected.end(), -id) != m_selected.end()) return 2;
            return 0;
        };
        auto colorOf = [](int s) { return s == 1 ? kAccent : s == 2 ? kRed : kRow; };
        auto chipBg = panel(size, colorOf(state()));
        chipBg->setPosition(size / 2.f);
        node->addChild(chipBg);
        lbl->setPosition(size / 2.f);
        node->addChild(lbl);

        auto button = Button::createWithNode(node, [this, id = tag.id, chipBg, state, colorOf](Button*) {
            int s = state();
            std::erase(m_selected, id);
            std::erase(m_selected, -id);
            if (s == 0) m_selected.push_back(id);
            else if (s == 1) m_selected.push_back(-id);
            chipBg->setColor(colorOf(state()));
        });
        button->setSwallowTouches(false);
        button->setDragCancelDistance(10.f);
        button->setPosition({ x + size.width / 2.f, 13.5f });
        rows.back()->addChild(button);
        x += size.width + 5.f;
    }
    if (rows.empty()) fillListMessage(list, ill::T("Tags pas encore charges\nActualise la liste", "Tags not loaded yet\nRefresh the list"));
    else fillList(list, rows);

    m_buttonMenu->addChildAtPosition(textButton(ill::T("Valider", "Confirm"), "GJ_button_01.png", 0.7f, [this, callback] {
        auto apply = callback;
        auto result = m_selected;
        this->onClose(nullptr);
        if (apply) apply(result);
    }), Anchor::Bottom, ccp(0.f, 26.f));
    return true;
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
    if (!Popup::init(260.f, 224.f, "GJ_square02.png")) return false;
    this->setID("SortPopup"_spr);
    this->setTitle(ill::T("Trier par", "Sort by"));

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
    this->setTitle(ill::T("Aller a la page", "Go to page"));

    m_input = TextInput::create(110.f, fmt::format("1 - {}", pageCount));
    m_input->setCommonFilter(CommonFilter::Uint);
    m_input->setMaxCharCount(5);
    m_mainLayer->addChildAtPosition(m_input, Anchor::Center, ccp(0.f, 4.f));

    m_buttonMenu->addChildAtPosition(textButton(ill::T("Aller", "Go"), "GJ_button_01.png", 0.75f, [this, pageCount, callback] {
        int page = numberOf(m_input);
        if (page <= 0) return;
        auto apply = callback;
        this->onClose(nullptr);
        if (apply) apply(std::min(page, pageCount) - 1);
    }), Anchor::Bottom, ccp(0.f, 28.f));
    return true;
}
