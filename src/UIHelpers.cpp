#include "UIHelpers.hpp"
#include "ThumbnailCache.hpp"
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
        bool small = std::min(size.width, size.height) < 30.f;
        float scale = small ? std::min(0.5f, size.height / 34.f) : 0.3f;
        auto spr = CCScale9Sprite::create(small ? "square02b_small.png" : "square02b_001.png");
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

    void Thumbnail::load() {
        if (m_requested) return;
        m_requested = true;
        if (m_levelID <= 0 || !Mod::get()->getSettingValue<bool>("show-thumbnails")) return;

        // Ref : la vignette peut etre retiree de l'ecran avant la reponse.
        Ref<Thumbnail> self = this;
        auto* cached = ThumbnailCache::get()->request(m_levelID, [self](CCTexture2D* tex) {
            self->apply(tex, true);
        });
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
