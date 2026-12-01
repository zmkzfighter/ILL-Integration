#define GEODE_DEFINE_EVENT_EXPORTS
#include "../include/ill-integration.hpp"

#include <Geode/Geode.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/binding/LevelCell.hpp>
#include <Geode/modify/LevelCell.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include "ImpossibleLevelsLayer.hpp"
#include "UIHelpers.hpp"

using namespace geode::prelude;
using namespace ill::ui;
using ill::ImpossibleLevelsAPI;

namespace {
    bool inMenus() {
        return !PlayLayer::get() && !LevelEditorLayer::get();
    }

    Result<ill::LevelPtr> find(int levelID) {
        if (auto level = ImpossibleLevelsAPI::findByGameID(levelID)) return Ok(level);
        return Err("Level is not on the list, or the list is not loaded yet");
    }

    Result<> showLevel(int levelID) {
        GEODE_UNWRAP_INTO(auto level, find(levelID));
        auto popup = LevelDetailsPopup::create({ level }, 0, ImpossibleLevelsLayer::externalCallbacks());
        if (!popup) return Err("Unable to open the level");
        popup->show();
        return Ok();
    }
}

Result<int> ill_integration::getRank(int levelID) {
    // Lit le cache disque au premier appel ; l'appel suivant aboutira.
    // Rang ILL quelle que soit la liste affichee : contrat de l'API publique.
    auto* api = ImpossibleLevelsAPI::get(ill::ListType::ILL);
    api->ensureCached([] {});
    auto level = api->byGameID(levelID);
    if (!level) return Err("Level is not on the list, or the list is not loaded yet");
    return Ok(level->rank);
}

Result<> ill_integration::openLevel(int levelID) {
    ImpossibleLevelsAPI::ensureAllCached([] {});
    return showLevel(levelID);
}

Result<> ill_integration::openList(std::string search) {
    if (!inMenus()) return Err("Only available in menus");
    ImpossibleLevelsLayer::open(search);
    return Ok();
}

// Bouton avec le rang ILL sur la page des niveaux presents dans la liste.
class $modify(ILLInfoLayer, LevelInfoLayer) {
    // Apres node-ids et les mods qui remplissent le meme menu.
    static void onModify(auto& self) {
        (void)self.setHookPriorityPost("LevelInfoLayer::init", Priority::Late);
    }

    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) return false;
        if (!level || !Mod::get()->getSettingValue<bool>("show-level-button")) return true;

        Ref<ILLInfoLayer> self = this;
        ImpossibleLevelsAPI::ensureAllCached([self, id = level->m_levelID.value()] {
            self->addRankButton(id);
        });
        return true;
    }

    void addRankButton(int levelID) {
        auto level = ImpossibleLevelsAPI::findByGameID(levelID);
        auto menu = typeinfo_cast<CCMenu*>(this->getChildByID("left-side-menu"));
        if (!level || !menu) return;

        auto node = CCNode::create();
        node->setContentSize({ 40.f, 44.f });
        node->setAnchorPoint({ 0.5f, 0.5f });
        // Le logo est celui de l'ILL : la SLL a son sigle a la place.
        if (level->list == ill::ListType::SLL) {
            auto tag = label("SLL", "bigFont.fnt", 0.5f, 36.f);
            tag->setColor({ 189, 67, 254 });
            tag->setPosition({ 20.f, 27.f });
            node->addChild(tag);
        } else if (auto logo = CCSprite::create("ill-logo.png"_spr)) {
            limitNodeSize(logo, { 32.f, 32.f }, 1.f, 0.02f);
            logo->setPosition({ 20.f, 27.f });
            node->addChild(logo);
        }
        auto rank = label(level->rank > 0 ? fmt::format("#{}", level->rank) : ill::listShortName(level->list), "bigFont.fnt", 0.36f, 40.f);
        rank->setColor(rankColor(level->rank));
        rank->setPosition({ 20.f, 6.f });
        node->addChild(rank, 1);

        auto button = CCMenuItemExt::createSpriteExtra(node, [levelID](auto*) { (void)showLevel(levelID); });
        button->setID("rank-button"_spr);
        menu->addChild(button);
        menu->updateLayout();
    }
};

// Rang ILL a cote du nom dans les listes de niveaux du jeu.
class $modify(ILLGameLevelCell, LevelCell) {
    static void onModify(auto& self) {
        (void)self.setHookPriorityPost("LevelCell::loadFromLevel", Priority::Late);
    }

    void loadFromLevel(GJGameLevel* level) {
        LevelCell::loadFromLevel(level);
        if (!level || level->m_levelID.value() <= 0) return;
        if (!Mod::get()->getSettingValue<bool>("level-cell-badge")) return;

        WeakRef<ILLGameLevelCell> weak = this;
        ImpossibleLevelsAPI::ensureAllCached([weak, id = level->m_levelID.value()] {
            if (auto self = weak.lock()) self->addRankBadge(id);
        });
    }

    void addRankBadge(int levelID) {
        auto level = ImpossibleLevelsAPI::findByGameID(levelID);
        if (!level || !m_mainLayer || !m_level || m_level->m_levelID.value() != levelID) return;
        if (auto old = m_mainLayer->getChildByID("rank-badge"_spr)) old->removeFromParent();

        auto list = ill::listShortName(level->list);
        auto badge = pill(level->rank > 0 ? fmt::format("{} #{}", list, level->rank) : std::string(list), kPillDark, rankColor(level->rank));
        badge->setID("rank-badge"_spr);
        badge->setScale(m_compactView ? 0.7f : 0.85f);
        const float width = badge->getContentSize().width * badge->getScale();

        CCPoint pos { m_compactView ? 50.f : 60.f, m_height - (m_compactView ? 12.f : 16.f) };
        if (auto name = m_mainLayer->getChildByID("level-name")) {
            auto box = name->boundingBox();
            pos = CCPoint { box.getMaxX() + 5.f, box.getMidY() };
        }
        pos.x = std::min(pos.x, m_width - 90.f - width);
        badge->setPosition(pos);
        m_mainLayer->addChild(badge, 5);
    }
};

$on_mod(Loaded) {
    listenForKeybindSettingPresses("open-list-keybind", [](Keybind const&, bool down, bool repeat, double) {
        if (down && !repeat && inMenus()) ImpossibleLevelsLayer::open();
    });
}
