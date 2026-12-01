#include "LevelCell.hpp"
#include "BannerCache.hpp"
#include "Lang.hpp"
#include "UserData.hpp"
#include <algorithm>
#include <vector>

using namespace geode::prelude;
using namespace ill::ui;

namespace {
    constexpr float kButtonColumn = 78.f;
    // FPS, duree et points a droite, comme sur le site.
    constexpr float kStatsColumn = 66.f;

    // "58s", "1m 15s" : format du site.
    std::string siteLength(double seconds) {
        int total = static_cast<int>(seconds + 0.5);
        if (total < 60) return fmt::format("{}s", total);
        return fmt::format("{}m {}s", total / 60, total % 60);
    }

    // "A", "A & B", "A, B, & C" : les tags de difficulte en une pastille.
    std::string joinDifficulty(std::vector<std::string> const& names) {
        if (names.size() == 2) return names[0] + " & " + names[1];
        std::string out;
        for (size_t i = 0; i < names.size(); i++) {
            if (i > 0) out += i + 1 == names.size() ? ", & " : ", ";
            out += names[i];
        }
        return out;
    }

    // Les boutons sont dans une liste defilante : ils ne doivent ni avaler le
    // toucher, ni s'activer quand le doigt fait glisser la liste.
    void makeScrollFriendly(Button* button) {
        button->setSwallowTouches(false);
        button->setDragCancelDistance(10.f);
    }

    // Les boutons de GD sont plus grands que la ligne : on les borne.
    CCSprite* icon(char const* frame, float size) {
        auto spr = CCSprite::createWithSpriteFrameName(frame);
        if (spr) limitNodeSize(spr, { size, size }, 2.f, 0.05f);
        return spr;
    }

    CCNode* iconHolder(float size, std::initializer_list<CCSprite*> sprites) {
        auto node = CCNode::create();
        node->setContentSize({ size, size });
        node->setAnchorPoint({ 0.5f, 0.5f });
        for (auto* spr : sprites) {
            if (!spr) continue;
            spr->setPosition({ size / 2.f, size / 2.f });
            node->addChild(spr);
        }
        return node;
    }
}

ILLLevelCell* ILLLevelCell::create(ill::LevelPtr level, CCSize const& size, Callbacks callbacks) {
    auto ret = new ILLLevelCell();
    if (ret->init(std::move(level), size, std::move(callbacks))) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool ILLLevelCell::init(ill::LevelPtr level, CCSize const& size, Callbacks callbacks) {
    if (!CCNode::init()) return false;
    m_level = std::move(level);
    m_callbacks = std::move(callbacks);
    setContentSize(size);
    setAnchorPoint({ 0.f, 0.f });

    auto progress = ill::UserData::get()->progress(m_level->levelID);

    auto bg = panel({ size.width - 6.f, size.height - 4.f },
                    progress.completed ? kRowDone : kRow, 215);
    bg->setPosition(size / 2.f);
    addChild(bg, -1);

    // En retrait du panneau pour ne pas deborder de ses coins arrondis.
    if (Mod::get()->getSettingValue<bool>("show-banners")) {
        m_bannerSize = CCSize(size.width - 10.f, size.height - 8.f);
    }

    CCSize contentSize { size.width - kButtonColumn, size.height };
    auto open = Button::createWithNode(
        createContent(contentSize, progress.completed, progress.percent),
        [this](Button*) { if (m_callbacks.open) m_callbacks.open(m_level); });
    open->setPosition(contentSize / 2.f);
    open->setScaleMultiplier(0.98f);
    makeScrollFriendly(open);
    open->setID("open-button"_spr);
    addChild(open);

    m_star = icon("GJ_starsIcon_001.png", 20.f);
    auto star = Button::createWithNode(iconHolder(28.f, { m_star }), [this](Button*) {
        ill::UserData::get()->toggleFavorite(m_level->listId);
        updateFavorite();
        if (m_callbacks.favorite) m_callbacks.favorite(m_level);
    });
    star->setPosition({ size.width - 60.f, size.height / 2.f });
    makeScrollFriendly(star);
    star->setID("favorite-button"_spr);
    addChild(star);
    updateFavorite();

    bool playable = m_level->levelID > 0;
    auto playIcon = icon(playable ? "GJ_playBtn2_001.png" : "GJ_lock_001.png", playable ? 32.f : 20.f);
    if (playIcon && !playable) playIcon->setOpacity(120);
    auto play = Button::createWithNode(iconHolder(34.f, { playIcon }), [this](Button*) {
        if (m_callbacks.play) m_callbacks.play(m_level);
    });
    play->setPosition({ size.width - 26.f, size.height / 2.f });
    makeScrollFriendly(play);
    play->setID("play-button"_spr);
    addChild(play);

    return true;
}

CCNode* ILLLevelCell::createContent(CCSize const& size, bool completed, int percent) {
    auto root = CCNode::create();
    root->setContentSize(size);
    root->setAnchorPoint({ 0.5f, 0.5f });

    auto tint = rankColor(m_level->rank);
    auto strip = panel({ 5.f, size.height - 12.f }, tint, 255);
    strip->setPosition({ 9.f, size.height / 2.f });
    root->addChild(strip);

    auto rank = label(m_level->rank > 0 ? fmt::format("#{}", m_level->rank) : "-", "bigFont.fnt", 0.42f, 38.f);
    rank->setColor(tint);
    rank->setPosition({ 35.f, size.height / 2.f });
    root->addChild(rank);

    float textLeft = 60.f;
    if (Mod::get()->getSettingValue<bool>("show-thumbnails")) {
        CCSize thumbSize { (size.height - 10.f) * 16.f / 9.f, size.height - 10.f };
        m_thumbnail = Thumbnail::create(m_level->levelID, thumbSize);
        m_thumbnail->setPosition({ 58.f + thumbSize.width / 2.f, size.height / 2.f });
        root->addChild(m_thumbnail);
        if (percent > 0) {
            m_thumbnail->addChild(progressBar({ thumbSize.width, 3.f }, percent,
                                              completed ? kGreen : kAccent), 2);
        }
        textLeft = 58.f + thumbSize.width + 8.f;
    }
    float statsRight = size.width - 4.f;
    float textWidth = std::max(40.f, size.width - textLeft - kStatsColumn - 6.f);

    auto stat = [&](std::string const& text, float y, ccColor3B color) {
        auto node = label(text, "bigFont.fnt", 0.26f, kStatsColumn);
        node->setAnchorPoint({ 1.f, 0.5f });
        node->setPosition({ statsRight, size.height * y });
        node->setColor(color);
        root->addChild(node);
    };
    if (m_level->fps > 0.0)
        stat(fmt::format("{:.0f} {}", m_level->fps, ill::ImpossibleLevelsAPI::of(*m_level)->fpsUnit(*m_level)), 0.76f, ccWHITE);
    if (m_level->lengthSeconds > 0.0) stat(siteLength(m_level->lengthSeconds), 0.5f, kMuted);
    stat(fmt::format("{:.2f} pts", m_level->points), 0.23f, { 110, 220, 120 });

    // WR colle au nom comme sur le site : toujours affiche, le nom retrecit pour lui.
    CCNode* wrPill = nullptr;
    if (auto* wr = m_level->siteWr()) {
        wrPill = pill(fmt::format("WR: {} - {}", wr->runString(), wr->player), { 98, 66, 160 }, ccWHITE, textWidth * 0.55f);
    }
    float nameWidth = wrPill ? std::max(30.f, textWidth - wrPill->getContentSize().width - 4.f) : textWidth;
    auto name = label(m_level->name, "bigFont.fnt", 0.38f, nameWidth);
    name->setAnchorPoint({ 0.f, 0.5f });
    name->setPosition({ textLeft, size.height * 0.76f });
    root->addChild(name);
    if (wrPill) {
        wrPill->setPosition({ textLeft + name->getScaledContentSize().width + 4.f, size.height * 0.76f });
        root->addChild(wrPill);
    }

    auto creator = label(m_level->creditsString(), "goldFont.fnt", 0.36f, textWidth);
    creator->setAnchorPoint({ 0.f, 0.5f });
    creator->setPosition({ textLeft, size.height * 0.5f });
    root->addChild(creator);

    addPills(root, textLeft, size.height * 0.23f, statsRight - kStatsColumn - 2.f, completed, percent);
    return root;
}

// Du plus au moins utile : ce qui ne rentre pas dans la ligne est omis.
void ILLLevelCell::addPills(CCNode* parent, float x, float y, float maxX, bool completed, int percent) {
    struct Pill { std::string text; ccColor3B bg; ccColor3B fg; };
    std::vector<Pill> pills;

    if (completed)                pills.push_back({ ill::T("Reussi", "Completed"), { 46, 150, 80 }, ccWHITE });
    else if (percent > 0)         pills.push_back({ fmt::format("{}%", percent), { 40, 96, 190 }, ccWHITE });

    auto* api = ill::ImpossibleLevelsAPI::of(*m_level);
    std::vector<ill::Tag const*> tags;
    for (int id : m_level->tags) {
        if (auto* tag = api->tag(id)) tags.push_back(tag);
    }
    std::sort(tags.begin(), tags.end(), [](auto* a, auto* b) { return a->id < b->id; });

    // Tags que le site ajoute au nom du niveau ("Unreleased", "Top 1"...).
    for (auto* tag : tags) {
        if (tag->inTitle) pills.push_back({ tag->name, { 52, 58, 140 }, ccWHITE });
    }
    if (auto added = m_level->addedString(); !added.empty())
        pills.push_back({ added, { 196, 140, 30 }, ccWHITE });

    // Comme le site : difficulte en or, autres tags en bleu, annotations cachees.
    std::vector<std::string> difficulty;
    for (auto* tag : tags) {
        if (tag->difficulty && !tag->inTitle) difficulty.push_back(tag->name);
    }
    if (!difficulty.empty())
        pills.push_back({ joinDifficulty(difficulty), { 120, 92, 30 }, { 255, 222, 150 } });
    for (auto* tag : tags) {
        if (!tag->inTitle && !tag->annotation && !tag->difficulty)
            pills.push_back({ tag->name, { 52, 58, 140 }, ccWHITE });
    }

    for (auto const& item : pills) {
        auto node = pill(item.text, item.bg, item.fg);
        if (x + node->getContentSize().width > maxX) break;
        node->setPosition({ x, y });
        parent->addChild(node);
        x += node->getContentSize().width + 3.f;
    }
}

void ILLLevelCell::updateFavorite() {
    bool favorite = ill::UserData::get()->isFavorite(m_level->listId);
    if (m_star) markFavorite(m_star, favorite);
}

void ILLLevelCell::setVisible(bool visible) {
    CCNode::setVisible(visible);
    if (!visible) return;
    if (m_thumbnail) m_thumbnail->load();
    loadBanner();
}

void ILLLevelCell::loadBanner() {
    if (m_bannerRequested || m_bannerSize.width <= 0.f) return;
    m_bannerRequested = true;

    Ref<ILLLevelCell> self = this;
    auto* cached = ill::BannerCache::get()->request(m_level->listId, m_level->bannerUrl,
        [self](CCTexture2D* tex) { self->applyBanner(tex, true); });
    if (cached) applyBanner(cached, false);
}

void ILLLevelCell::applyBanner(CCTexture2D* texture, bool animate) {
    auto full = texture->getContentSize();
    if (m_banner || full.width <= 0.f || full.height <= 0.f) return;

    float scale = std::max(m_bannerSize.width / full.width, m_bannerSize.height / full.height);
    CCSize crop { m_bannerSize.width / scale, m_bannerSize.height / scale };
    m_banner = CCSprite::createWithTexture(texture, {
        (full.width - crop.width) / 2.f, (full.height - crop.height) / 2.f, crop.width, crop.height
    });
    if (!m_banner) return;
    m_banner->setScale(scale);
    // Assombrie pour garder le texte lisible ; le fondu a gauche est dans la texture.
    m_banner->setColor({ 190, 190, 190 });
    m_banner->setPosition(getContentSize() / 2.f);
    m_banner->setID("banner"_spr);
    addChild(m_banner, -1);
    if (animate && isRunning()) {
        m_banner->setOpacity(0);
        m_banner->runAction(CCFadeIn::create(0.2f));
    }
}

Button* ILLLevelCell::createCard(ill::LevelPtr level, CCSize const& size, LevelCallback open) {
    auto root = CCNode::create();
    root->setContentSize(size);
    root->setAnchorPoint({ 0.5f, 0.5f });

    auto frame = panel(size, rankColor(level->rank), 255);
    frame->setPosition(size / 2.f);
    root->addChild(frame, -1);

    auto thumb = Thumbnail::create(level->levelID, { size.width - 4.f, size.height - 4.f });
    thumb->setPosition(size / 2.f);
    thumb->load();
    root->addChild(thumb);

    // Voile sombre en bas pour que le texte reste lisible sur l'image.
    auto shade = CCLayerGradient::create({ 0, 0, 0, 0 }, { 0, 0, 0, 230 });
    shade->setContentSize({ size.width - 4.f, size.height * 0.75f });
    shade->setPosition({ 2.f, 2.f });
    root->addChild(shade, 1);

    auto name = label(level->name, "bigFont.fnt", 0.34f, size.width - 14.f);
    name->setAnchorPoint({ 0.f, 0.5f });
    name->setPosition({ 7.f, 20.f });
    root->addChild(name, 2);

    auto info = label(fmt::format("#{}  {}", level->rank, level->creditsString()), "goldFont.fnt", 0.3f, size.width - 14.f);
    info->setAnchorPoint({ 0.f, 0.5f });
    info->setPosition({ 7.f, 9.f });
    root->addChild(info, 2);

    auto added = level->addedString();
    auto tag = pill(added.empty() ? ill::T("Nouveau", "New") : added, { 196, 140, 30 });
    tag->setPosition({ 6.f, size.height - 11.f });
    root->addChild(tag, 2);

    auto button = Button::createWithNode(root, [level, open = std::move(open)](Button*) {
        if (open) open(level);
    });
    button->setScaleMultiplier(0.96f);
    makeScrollFriendly(button);
    return button;
}
