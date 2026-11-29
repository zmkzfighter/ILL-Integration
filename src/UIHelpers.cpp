#include "UIHelpers.hpp"
#include "ThumbnailCache.hpp"
#include <Geode/ui/Button.hpp>
#include <algorithm>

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

    CCNode* pill(std::string const& text, ccColor3B bg, ccColor3B textColor) {
        auto lbl = label(text, "bigFont.fnt", 0.24f);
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

    ccColor3B textOn(ccColor3B background) {
        int luminance = (background.r * 299 + background.g * 587 + background.b * 114) / 1000;
        return luminance > 150 ? ccColor3B { 16, 20, 34 } : ccColor3B { 255, 255, 255 };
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

    CCNode* progressBar(CCSize const& size, int percent, ccColor3B color) {
        auto node = CCNode::create();
        node->setContentSize(size);

        node->addChild(CCLayerColor::create({ 0, 0, 0, 190 }, size.width, size.height));
        float fill = size.width * std::clamp(percent, 0, 100) / 100.f;
        if (fill > 0.f) {
            node->addChild(CCLayerColor::create({ color.r, color.g, color.b, 255 }, fill, size.height));
        }
        return node;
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
