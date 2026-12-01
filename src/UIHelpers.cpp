#include "UIHelpers.hpp"
#include "ThumbnailCache.hpp"
#include <Geode/binding/FMODAudioEngine.hpp>
#include <Geode/ui/Button.hpp>
#include <algorithm>
#include <cmath>
#include <random>

using namespace geode::prelude;
using cocos2d::extension::CCScale9Sprite;

namespace ill::ui {

    ccColor3B rankColor(int rank) {
        if (rank <= 0)   return kMuted;
        if (rank == 1)   return { 255, 215, 80 };
        if (rank == 2)   return { 214, 224, 240 };
        if (rank == 3)   return { 236, 156, 98 };
        if (rank <= 10)  return { 255, 122, 112 };
        if (rank <= 100) return { 122, 202, 255 };
        return { 182, 192, 220 };
    }

    CCScale9Sprite* panel(CCSize const& size, ccColor3B color, GLubyte opacity) {
        // Les coins suivent l'echelle : on la reduit pour les petits
        // panneaux, sinon ils se chevauchent.
        bool tiny = std::min(size.width, size.height) < 30.f;
        float scale = tiny ? std::min(0.5f, size.height / 34.f) : 0.3f;
        auto spr = CCScale9Sprite::create(tiny ? "square02b_small.png" : "square02b_001.png");
        spr->setScale(scale);
        spr->setContentSize({ size.width / scale, size.height / scale });
        spr->setColor(color);
        spr->setOpacity(opacity);
        return spr;
    }

    CCLabelBMFont* label(std::string const& text, char const* font, float scale, float maxWidth) {
        auto lbl = CCLabelBMFont::create(text.c_str(), font);
        lbl->setScale(scale);
        if (maxWidth > 0.f) lbl->limitLabelWidth(maxWidth, scale, 0.05f);
        return lbl;
    }

    CCNode* pill(std::string const& text, ccColor3B bg, ccColor3B textColor, float maxWidth) {
        auto lbl = label(text, "bigFont.fnt", 0.24f, maxWidth > 9.f ? maxWidth - 9.f : 0.f);
        lbl->setColor(textColor);

        CCSize size { lbl->getScaledContentSize().width + 9.f, 11.f };
        auto node = CCNode::create();
        node->setContentSize(size);
        node->setAnchorPoint({ 0.f, 0.5f });

        auto back = panel(size, bg, 235);
        back->setPosition(size / 2.f);
        node->addChild(back);

        lbl->setPosition({ size.width / 2.f, size.height / 2.f + 0.5f });
        node->addChild(lbl);
        return node;
    }

    // bigFont a un contour noir : un texte sombre y devient illisible, meme
    // sur fond clair. On reste donc en blanc, comme les boutons de GD.
    ccColor3B textOn(ccColor3B) {
        return { 255, 255, 255 };
    }

    namespace {
        ccColor3B liftColor(ccColor3B c) {
            int lum = (c.r * 299 + c.g * 587 + c.b * 114) / 1000;
            if (lum >= 90) return c;
            float t = static_cast<float>(90 - lum) / 180.f;
            auto mix = [t](GLubyte v) { return static_cast<GLubyte>(v + (255 - v) * t); };
            return { mix(c.r), mix(c.g), mix(c.b) };
        }

        // Teinte a la lettre `i` sur `count`, repartie sur tout le degrade.
        ccColor3B colorAt(std::vector<ccColor3B> const& colors, size_t i, size_t count) {
            float pos = static_cast<float>(i) / static_cast<float>(std::max<size_t>(1, count - 1))
                      * static_cast<float>(colors.size() - 1);
            size_t k = std::min(static_cast<size_t>(pos), colors.size() - 2);
            float f = pos - static_cast<float>(k);
            auto a = liftColor(colors[k]);
            auto b = liftColor(colors[k + 1]);
            auto mix = [f](GLubyte x, GLubyte y) { return static_cast<GLubyte>(x + (y - x) * f); };
            return { mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b) };
        }
    }

    void colorLetters(CCLabelBMFont* label, std::vector<ccColor3B> const& colors) {
        if (!label || colors.empty()) return;
        if (colors.size() == 1) {
            label->setColor(liftColor(colors[0]));
            return;
        }
        auto* children = label->getChildren();
        if (!children || children->count() == 0) return;
        size_t count = children->count();
        size_t i = 0;
        for (auto* node : CCArrayExt<CCNode*>(children)) {
            if (auto* letter = typeinfo_cast<CCSprite*>(node)) letter->setColor(colorAt(colors, i, count));
            i++;
        }
    }

    void colorLetters(geode::Label* label, std::vector<ccColor3B> const& colors) {
        if (!label || colors.empty()) return;
        if (colors.size() == 1) {
            label->setColor(liftColor(colors[0]));
            return;
        }
        label->validate();
        size_t count = label->getCharCount();
        for (size_t i = 0; i < count; i++) {
            auto c = colorAt(colors, i, count);
            label->setCharColor(static_cast<uint32_t>(i), { c.r, c.g, c.b, 255 });
        }
    }

    CCNode* listRow(CCSize const& size, RowSpec const& spec, std::function<void()> action) {
        auto root = CCNode::create();
        root->setContentSize(size);
        root->setAnchorPoint({ 0.5f, 0.5f });

        auto bg = panel({ size.width - 4.f, size.height - 3.f }, spec.background, 215);
        bg->setPosition(size / 2.f);
        root->addChild(bg, -1);

        float left = 8.f;
        if (!spec.lead.empty()) {
            auto lead = label(spec.lead, "bigFont.fnt", 0.34f, 38.f);
            lead->setColor(spec.leadColor);
            lead->setPosition({ 25.f, size.height / 2.f });
            root->addChild(lead);
            left = 48.f;
        }

        float right = size.width - 8.f;
        if (!spec.value.empty()) {
            auto value = label(spec.value, "bigFont.fnt", 0.34f, size.width * 0.3f);
            value->setColor(spec.valueColor);
            value->setAnchorPoint({ 1.f, 0.5f });
            value->setPosition({ right, size.height / 2.f });
            root->addChild(value);
            right -= value->getScaledContentSize().width + 6.f;
        }

        float width = std::max(30.f, right - left);
        bool two = !spec.subtitle.empty();
        auto title = label(spec.title, "bigFont.fnt", 0.34f, width);
        title->setAnchorPoint({ 0.f, 0.5f });
        title->setPosition({ left, size.height * (two ? 0.68f : 0.5f) });
        colorLetters(title, spec.titleColors);
        root->addChild(title);
        if (two) {
            auto subtitle = label(spec.subtitle, "chatFont.fnt", 0.46f, width);
            subtitle->setColor(kMuted);
            subtitle->setAnchorPoint({ 0.f, 0.5f });
            subtitle->setPosition({ left, size.height * 0.3f });
            root->addChild(subtitle);
        }

        auto holder = CCNode::create();
        holder->setContentSize(size);
        if (!action) {
            root->setPosition(size / 2.f);
            holder->addChild(root);
            return holder;
        }
        auto button = Button::createWithNode(root, [action = std::move(action)](Button*) { action(); });
        button->setPosition(size / 2.f);
        button->setScaleMultiplier(0.98f);
        button->setSwallowTouches(false);
        button->setDragCancelDistance(10.f);
        holder->addChild(button);
        return holder;
    }

    void fillList(ScrollLayer* list, std::vector<CCNode*> const& nodes) {
        list->m_contentLayer->removeAllChildren();
        auto view = list->getContentSize();

        float total = 4.f;
        for (auto* node : nodes) total += node->getContentSize().height;
        total = std::max(total, view.height);

        float y = total - 2.f;
        for (auto* node : nodes) {
            y -= node->getContentSize().height;
            node->setPosition({ 0.f, y });
            list->m_contentLayer->addChild(node);
        }
        list->m_contentLayer->setContentSize({ view.width, total });
        list->scrollToTop();
    }

    void fillListMessage(ScrollLayer* list, std::string const& text) {
        auto view = list->getContentSize();
        auto holder = CCNode::create();
        holder->setContentSize({ view.width, view.height - 6.f });
        auto lbl = label(text, "bigFont.fnt", 0.34f, view.width - 16.f);
        lbl->setAlignment(kCCTextAlignmentCenter);
        lbl->setColor(kMuted);
        lbl->setPosition(holder->getContentSize() / 2.f);
        holder->addChild(lbl);
        fillList(list, { holder });
    }

    void closePopups() {
        auto* scene = CCScene::get();
        if (!scene) return;
        std::vector<Ref<FLAlertLayer>> open;
        for (auto* node : CCArrayExt<CCNode*>(scene->getChildren())) {
            auto* popup = typeinfo_cast<FLAlertLayer*>(node);
            if (popup && std::string(popup->getID()).starts_with(Mod::get()->getID())) open.push_back(popup);
        }
        for (auto& popup : open) popup->keyBackClicked();
    }

    void markFavorite(CCSprite* star, bool favorite) {
        star->setColor(favorite ? ccWHITE : ccColor3B { 70, 76, 100 });
        star->setOpacity(favorite ? 255 : 200);
    }

    CCNode* progressBar(CCSize const& size, int percent, ccColor3B color, bool animate, float delay) {
        auto node = CCNode::create();
        node->setContentSize(size);

        node->addChild(CCLayerColor::create({ 0, 0, 0, 190 }, size.width, size.height));
        float fill = size.width * std::clamp(percent, 0, 100) / 100.f;
        if (fill > 0.f) {
            auto bar = CCLayerColor::create({ color.r, color.g, color.b, 255 }, fill, size.height);
            node->addChild(bar);
            if (animate) {
                // CCLayerColor ignore son point d'ancrage pour l'echelle : on
                // part de x = 0 en le replacant.
                bar->ignoreAnchorPointForPosition(false);
                bar->setAnchorPoint({ 0.f, 0.f });
                bar->setPosition({ 0.f, 0.f });
                bar->setScaleX(0.f);
                bar->runAction(CCSequence::create(
                    CCDelayTime::create(delay),
                    CCEaseExponentialOut::create(CCScaleTo::create(0.6f, 1.f, 1.f)),
                    nullptr));
            }
        }
        return node;
    }

    CCMenuItemSpriteExtra* textButton(std::string const& text, CCSize const& size, ccColor3B color,
        std::function<void()> action, float scale) {
        auto node = CCNode::create();
        node->setContentSize(size);
        node->setAnchorPoint({ 0.5f, 0.5f });
        auto bg = panel(size, color, 235);
        bg->setPosition(size / 2.f);
        node->addChild(bg);
        auto lbl = label(text, "bigFont.fnt", scale, size.width - 10.f);
        lbl->setColor(textOn(color));
        lbl->setPosition({ size.width / 2.f, size.height / 2.f + 0.5f });
        node->addChild(lbl);
        return CCMenuItemExt::createSpriteExtra(node, [action = std::move(action)](auto*) {
            if (action) action();
        });
    }

    CCSprite* frameSprite(char const* frame, float size) {
        if (!CCSpriteFrameCache::get()->spriteFrameByName(frame)) return nullptr;
        auto spr = CCSprite::createWithSpriteFrameName(frame);
        if (spr) limitNodeSize(spr, { size, size }, 4.f, 0.05f);
        return spr;
    }

    ScrollLayer* addScrollList(CCNode* parent, float centerX, float width, float bottom, float top) {
        auto bg = panel({ width + 8.f, top - bottom + 8.f }, kPanel, 170);
        bg->setPosition({ centerX, (top + bottom) / 2.f });
        parent->addChild(bg);
        auto list = ScrollLayer::create({ width, top - bottom });
        list->setPosition({ centerX, (top + bottom) / 2.f });
        parent->addChild(list, 1);
        return list;
    }

    namespace {
        std::mt19937& effectRng() {
            static std::mt19937 s_rng { std::random_device {}() };
            return s_rng;
        }

        float random01() {
            return std::uniform_real_distribution<float>(0.f, 1.f)(effectRng());
        }

        constexpr int kBounceTag = 0x111b;
    }

    void popIn(CCNode* node, float delay) {
        float target = node->getScale();
        node->setScale(0.f);
        node->runAction(CCSequence::create(
            CCDelayTime::create(delay),
            CCEaseBackOut::create(CCScaleTo::create(0.32f, target)),
            nullptr));
    }

    void slideIn(CCNode* node, float delay, float distance) {
        auto pos = node->getPosition();
        node->setPosition(pos + CCPoint { distance, 0.f });
        node->runAction(CCSequence::create(
            CCDelayTime::create(delay),
            CCEaseExponentialOut::create(CCMoveTo::create(0.38f, pos)),
            nullptr));
    }

    void bounce(CCNode* node, float baseScale, float peak) {
        node->stopActionByTag(kBounceTag);
        auto action = CCSequence::create(
            CCEaseOut::create(CCScaleTo::create(0.08f, baseScale * peak), 2.f),
            CCEaseBounceOut::create(CCScaleTo::create(0.35f, baseScale)),
            nullptr);
        action->setTag(kBounceTag);
        node->runAction(action);
    }

    void countUp(CCLabelBMFont* lbl, double from, double to, std::function<std::string(double)> format, float duration, float delay) {
        constexpr int kSteps = 24;
        lbl->setString(format(from).c_str());
        auto actions = CCArray::create();
        actions->addObject(CCDelayTime::create(delay));
        for (int i = 1; i <= kSteps; i++) {
            double t = static_cast<double>(i) / kSteps;
            double value = from + (to - from) * (1.0 - std::pow(1.0 - t, 3.0));
            actions->addObject(CCDelayTime::create(duration / kSteps));
            actions->addObject(CallFuncExt::create([lbl, value, format] { lbl->setString(format(value).c_str()); }));
        }
        lbl->runAction(CCSequence::create(actions));
    }

    void burst(CCNode* parent, CCPoint pos, ccColor3B color, int count, float radius, float scale) {
        constexpr float kPi = 3.14159265f;
        for (int i = 0; i < count; i++) {
            auto star = CCSprite::createWithSpriteFrameName("GJ_starsIcon_001.png");
            if (!star) return;
            float angle = (static_cast<float>(i) + random01() * 0.7f) * 2.f * kPi / static_cast<float>(count);
            float dist = radius * (0.55f + 0.6f * random01());
            float time = 0.45f + 0.3f * random01();

            star->setPosition(pos);
            star->setColor(color);
            star->setScale(scale * (0.6f + 0.6f * random01()));
            star->setBlendFunc({ GL_SRC_ALPHA, GL_ONE });
            parent->addChild(star, 100);
            star->runAction(CCSequence::create(
                CCSpawn::create(
                    CCEaseExponentialOut::create(CCMoveBy::create(time, { std::cos(angle) * dist, std::sin(angle) * dist })),
                    CCRotateBy::create(time, (random01() - 0.5f) * 360.f),
                    CCSequence::create(CCDelayTime::create(time * 0.45f), CCFadeOut::create(time * 0.55f), nullptr),
                    nullptr),
                CCRemoveSelf::create(),
                nullptr));
        }
    }

    void playSound(char const* file) {
        if (!Mod::get()->getSettingValue<bool>("sounds")) return;
        FMODAudioEngine::sharedEngine()->playEffect(file);
    }

    void animateRows(ScrollLayer* list, size_t maxRows) {
        size_t index = 0;
        for (auto* node : CCArrayExt<CCNode*>(list->m_contentLayer->getChildren())) {
            if (index >= maxRows) break;
            slideIn(node, 0.025f * static_cast<float>(index));
            index++;
        }
    }

    Thumbnail* Thumbnail::create(int levelID, CCSize const& size) {
        auto ret = new Thumbnail();
        if (ret->init(levelID, size)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    bool Thumbnail::init(int levelID, CCSize const& size) {
        if (!CCNode::init()) return false;
        m_levelID = levelID;
        setContentSize(size);
        setAnchorPoint({ 0.5f, 0.5f });

        addChild(CCLayerColor::create({ 10, 14, 32, 255 }, size.width, size.height));

        // Reste visible tant que l'image n'est pas la (ou n'existe pas).
        if (auto icon = CCSprite::createWithSpriteFrameName("GJ_demonIcon_001.png")) {
            geode::cocos::limitNodeSize(icon, { size.width * 0.5f, size.height * 0.6f }, 1.f, 0.05f);
            icon->setOpacity(70);
            icon->setPosition(size / 2.f);
            addChild(icon);
        }

        m_sprite = CCSprite::create();
        m_sprite->setPosition(size / 2.f);
        m_sprite->setVisible(false);
        addChild(m_sprite, 1);
        return true;
    }

    void Thumbnail::load(bool priority) {
        if (m_requested) return;
        m_requested = true;
        if (m_levelID <= 0 || !Mod::get()->getSettingValue<bool>("show-thumbnails")) return;

        // Ref : la vignette peut etre retiree de l'ecran avant la reponse.
        Ref<Thumbnail> self = this;
        auto* cached = ThumbnailCache::get()->request(m_levelID, [self](CCTexture2D* tex) {
            self->apply(tex, true);
        }, priority);
        if (cached) apply(cached, false);
    }

    void Thumbnail::apply(CCTexture2D* texture, bool animate) {
        auto full = texture->getContentSize();
        auto size = getContentSize();
        if (full.width <= 0.f || full.height <= 0.f) return;

        float scale = std::max(size.width / full.width, size.height / full.height);
        CCSize crop { size.width / scale, size.height / scale };

        m_sprite->setTexture(texture);
        m_sprite->setTextureRect({
            (full.width - crop.width) / 2.f, (full.height - crop.height) / 2.f, crop.width, crop.height
        });
        m_sprite->setScale(scale);
        m_sprite->setVisible(true);
        if (animate && this->isRunning()) {
            m_sprite->setOpacity(0);
            m_sprite->runAction(CCFadeIn::create(0.15f));
        }
    }

}
