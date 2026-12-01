#include <Geode/Geode.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <Geode/binding/PlayerObject.hpp>
#include <Geode/modify/EndLevelLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <algorithm>
#include <cmath>
#include "ImpossibleLevelsAPI.hpp"
#include "Insights.hpp"
#include "Lang.hpp"
#include "LevelDetailsPopup.hpp"
#include "UIHelpers.hpp"
#include "UserData.hpp"

using namespace geode::prelude;
using namespace ill::ui;
using ill::T;

namespace {
    constexpr ccColor3B kGold { 255, 200, 60 };
    constexpr ccColor3B kPurple { 190, 120, 255 };
    constexpr ccColor3B kCyan { 80, 220, 255 };
    constexpr int kPulseTag = 0x1112;

    bool hudEnabled() {
        return Mod::get()->getSettingValue<bool>("hud-enabled");
    }

    // Repere vertical fin sur la barre de progression, avec une legende
    // minuscule au-dessus ou en dessous pour ne rien masquer du niveau.
    // La barre est collee au haut de l'ecran : toutes les legendes vont
    // dessous, celles des objectifs sur une deuxieme ligne.
    CCNode* makeMark(float barHeight, ccColor3B color, std::string const& caption, bool secondRow) {
        auto mark = CCNode::create();
        auto line = CCLayerColor::create({ color.r, color.g, color.b, 255 }, 1.5f, barHeight + 3.f);
        line->setPosition({ -0.75f, -(barHeight + 3.f) / 2.f });
        mark->addChild(line);

        auto text = label(caption, "bigFont.fnt", 0.2f);
        text->setColor(color);
        text->setOpacity(225);
        text->setPosition({ 0.f, -barHeight / 2.f - (secondRow ? 11.5f : 5.f) });
        text->setID("caption");
        mark->addChild(text);
        return mark;
    }
}

class $modify(ILLPlayLayer, PlayLayer) {
    struct Fields {
        ill::LevelPtr level;
        int best = 0;            // record perso au debut de la tentative
        int lastBest = -1;
        float peak = 0.f;        // plus loin atteint pendant la tentative
        int tickerValue = -1;
        bool passedBest = false;
        bool passedRecord = false;
        bool passedRoulette = false;
        bool passedDaily = false;
        bool deathShown = false;
        bool pulsing = false;
        bool fillTinted = false;
        ccColor3B fillColor { 255, 255, 255 };
        CCNode* bestMark = nullptr;
        CCNode* recordMark = nullptr;
        CCNode* rouletteMark = nullptr;
        CCNode* dailyMark = nullptr;
        CCLabelBMFont* ticker = nullptr;
        Ref<CCNode> banner;
    };

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        if (!level || level->m_levelID.value() <= 0) return true;

        // Le cache disque peut ne pas etre lu encore : la reponse arrive
        // apres le chargement du niveau.
        WeakRef<ILLPlayLayer> weak = this;
        ill::ImpossibleLevelsAPI::ensureAllCached([weak, id = level->m_levelID.value()] {
            // Cache pret : rappel immediat, avant que la scene ait ajoute le
            // PlayLayer. On attend donc la frame suivante.
            queueInMainThread([weak, id] {
                if (auto self = weak.lock(); self && self->getParent()) self->setupILL(id);
            });
        });
        return true;
    }

    void setupILL(int levelID) {
        if (m_fields->level || m_isPlatformer) return;
        m_fields->level = ill::ImpossibleLevelsAPI::findByGameID(levelID);
        if (!m_fields->level) return;
        createHud();
        startAttempt(false);
    }

    // Niveau en ligne : GD ne cree la barre de progression que dans
    // setupHasCompleted, souvent apres setupILL.
    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();
        if (!m_fields->level || m_fields->bestMark) return;
        createHud();
        startAttempt(false);
    }

    void createHud() {
        if (m_fields->bestMark || !hudEnabled() || !m_progressBar) return;
        float height = m_progressBar->getContentSize().height;
        m_fields->bestMark = makeMark(height, kAccent, "PB", false);
        m_fields->recordMark = makeMark(height, kGold, "WR", false);
        m_fields->rouletteMark = makeMark(height, kPurple, "", true);
        m_fields->dailyMark = makeMark(height, kCyan, T("DEFI", "DAILY"), true);
        for (auto* mark : { m_fields->bestMark, m_fields->recordMark, m_fields->rouletteMark, m_fields->dailyMark }) {
            mark->setVisible(false);
            m_progressBar->addChild(mark, 5);
        }
    }

    CCPoint markPos(double percent) {
        float left = 0.f;
        float centerY = m_progressBar->getContentSize().height / 2.f;
        if (m_progressFill && m_progressFill->getParent() == m_progressBar) {
            auto anchor = m_progressFill->getAnchorPoint();
            auto size = m_progressFill->getScaledContentSize();
            left = m_progressFill->getPositionX() - anchor.x * size.width;
            centerY = m_progressFill->getPositionY() + (0.5f - anchor.y) * size.height;
        } else {
            left = (m_progressBar->getContentSize().width - m_progressWidth) / 2.f;
        }
        return { left + m_progressWidth * static_cast<float>(std::clamp(percent, 0.0, 100.0)) / 100.f, centerY };
    }

    void placeMark(CCNode* mark, bool show, double percent, bool animate) {
        if (!mark) return;
        if (!show) {
            mark->setVisible(false);
            return;
        }
        auto target = markPos(percent);
        if (animate && mark->isVisible()) {
            mark->runAction(CCEaseExponentialOut::create(CCMoveTo::create(0.6f, target)));
        } else {
            mark->setPosition(target);
        }
        mark->setVisible(true);
    }

    void startAttempt(bool animate) {
        auto level = m_fields->level;
        if (!level) return;

        int best = m_level ? m_level->m_normalPercent.value() : 0;
        bool improved = m_fields->lastBest >= 0 && best > m_fields->lastBest;
        m_fields->best = best;
        m_fields->lastBest = best;
        m_fields->peak = 0.f;
        m_fields->tickerValue = -1;
        m_fields->passedBest = m_fields->passedRecord = m_fields->passedRoulette = m_fields->passedDaily = false;
        m_fields->deathShown = false;
        if (m_fields->banner) {
            m_fields->banner->removeFromParent();
            m_fields->banner = nullptr;
        }

        if (m_fields->fillTinted && m_progressFill) {
            m_progressFill->stopAllActions();
            m_progressFill->setColor(m_fields->fillColor);
            m_fields->fillTinted = false;
        }
        if (m_fields->ticker) m_fields->ticker->setVisible(false);
        if (auto* mark = m_fields->recordMark) {
            mark->stopActionByTag(kPulseTag);
            mark->setScale(1.f);
            m_fields->pulsing = false;
        }
        if (!m_progressBar || !m_fields->bestMark) return;

        double record = level->recordPercent;
        placeMark(m_fields->bestMark, best > 0 && best < 100, best, animate && improved);
        if (animate && improved && best > 0 && best < 100) {
            burst(m_progressBar, markPos(best), kAccent, 8, 24.f, 0.22f);
            bounce(m_fields->bestMark, 1.f, 1.6f);
        }
        placeMark(m_fields->recordMark, record > 0.0, record, false);

        auto const& roulette = ill::UserData::get()->roulette();
        bool rouletteHere = roulette.active() && roulette.listId == level->listId;
        if (rouletteHere) {
            if (auto* caption = typeinfo_cast<CCLabelBMFont*>(m_fields->rouletteMark->getChildByID("caption"))) {
                caption->setString(fmt::format("{}%", roulette.target()).c_str());
            }
        }
        placeMark(m_fields->rouletteMark, rouletteHere, roulette.target(), false);

        auto const& daily = ill::refreshDaily();
        bool dailyHere = !daily.done && daily.listId == level->listId && daily.day == ill::today();
        placeMark(m_fields->dailyMark, dailyHere, daily.goal, false);
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        startAttempt(true);
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        if (!m_fields->level || m_isPlatformer) return;
        float percent = getCurrentPercent();
        if (percent <= m_fields->peak) return;
        m_fields->peak = percent;
        if (m_isPracticeMode || m_isTestMode) return;
        onProgress(percent);
    }

    void levelComplete() {
        if (m_fields->level && !m_isPracticeMode && !m_isTestMode && !m_isPlatformer) onProgress(100.f);
        PlayLayer::levelComplete();
    }

    void onProgress(float percent) {
        auto level = m_fields->level;
        bool show = hudEnabled() && m_progressBar;
        double record = level->recordPercent;

        if (!m_fields->passedBest && m_fields->best > 0 && percent > m_fields->best) {
            m_fields->passedBest = true;
            if (show && m_fields->bestMark) {
                burst(m_progressBar, markPos(m_fields->best), kAccent, 9, 26.f, 0.24f);
                bounce(m_fields->bestMark, 1.f, 1.7f);
            }
        }
        if (m_fields->passedBest && show) updateTicker(static_cast<int>(percent) - m_fields->best);

        if (!m_fields->passedRecord && record > 0.0) {
            if (percent > record) {
                m_fields->passedRecord = true;
                if (show) celebrateRecord(record);
            } else if (show && !m_fields->pulsing && percent >= record - 10.0 && m_fields->recordMark) {
                // Le repere du record mondial bat quand il est proche.
                m_fields->pulsing = true;
                auto pulse = CCRepeatForever::create(CCSequence::create(
                    CCEaseSineInOut::create(CCScaleTo::create(0.25f, 1.45f)),
                    CCEaseSineInOut::create(CCScaleTo::create(0.25f, 1.f)),
                    nullptr));
                pulse->setTag(kPulseTag);
                m_fields->recordMark->runAction(pulse);
            }
        }

        auto const& roulette = ill::UserData::get()->roulette();
        if (!m_fields->passedRoulette && roulette.active() && roulette.listId == level->listId && percent >= roulette.target()) {
            m_fields->passedRoulette = true;
            int target = roulette.target();
            if (ill::rouletteReport(level->listId, static_cast<int>(percent)) && show) {
                celebrateMark(m_fields->rouletteMark, target, kPurple);
                showBanner(fmt::format(fmt::runtime(T("Roulette : {}% atteint !", "Roulette: {}% reached!")), target), kPurple, "reward01.ogg");
            }
        }

        if (!m_fields->passedDaily) {
            auto const& daily = ill::UserData::get()->daily();
            if (!daily.done && daily.listId == level->listId && percent >= daily.goal) {
                m_fields->passedDaily = true;
                int goal = daily.goal;
                if (ill::reportDaily(level->listId, static_cast<int>(percent)) && show) {
                    celebrateMark(m_fields->dailyMark, goal, kCyan);
                    showBanner(T("Defi du jour reussi !", "Daily challenge done!"), kCyan, "achievement_01.ogg");
                }
            }
        }
    }

    void updateTicker(int gain) {
        if (gain <= 0 || gain == m_fields->tickerValue || !m_percentageLabel) return;
        m_fields->tickerValue = gain;
        if (!m_fields->ticker) {
            auto* parent = m_percentageLabel->getParent();
            if (!parent) return;
            m_fields->ticker = label("", "bigFont.fnt", 0.32f);
            m_fields->ticker->setColor(kAccent);
            m_fields->ticker->setAnchorPoint(m_percentageLabel->getAnchorPoint());
            parent->addChild(m_fields->ticker, m_percentageLabel->getZOrder());
        }
        auto* ticker = m_fields->ticker;
        ticker->setPosition(m_percentageLabel->getPosition() - CCPoint { 0.f, 13.f });
        ticker->setVisible(m_percentageLabel->isVisible());
        ticker->setString(fmt::format("PB +{}%", gain).c_str());
        bounce(ticker, 0.32f, 1.25f);
    }

    void celebrateMark(CCNode* mark, double percent, ccColor3B color) {
        if (!mark || !m_progressBar) return;
        burst(m_progressBar, markPos(percent), color, 12, 40.f, 0.3f);
        mark->runAction(CCSequence::create(
            CCEaseBackIn::create(CCScaleTo::create(0.25f, 0.f)),
            CCHide::create(),
            CCScaleTo::create(0.f, 1.f),
            nullptr));
    }

    void celebrateRecord(double record) {
        if (auto* mark = m_fields->recordMark) {
            mark->stopActionByTag(kPulseTag);
            mark->setScale(1.f);
            bounce(mark, 1.f, 2.f);
        }
        burst(m_progressBar, markPos(record), kGold, 18, 64.f, 0.38f);
        if (m_progressFill) {
            m_fields->fillColor = m_progressFill->getColor();
            m_fields->fillTinted = true;
            m_progressFill->runAction(CCSequence::create(
                CCTintTo::create(0.06f, 255, 255, 255),
                CCTintTo::create(0.5f, kGold.r, kGold.g, kGold.b),
                nullptr));
        }
        showBanner(T("RECORD MONDIAL DEPASSE !", "WORLD RECORD BEATEN!"), kGold, "highscoreGet02.ogg");
    }

    // Bandeau bref sous la barre de progression : petit, et jamais au
    // centre de l'ecran.
    void showBanner(std::string const& text, ccColor3B color, char const* sound, float hold = 1.6f) {
        if (m_fields->banner) m_fields->banner->removeFromParent();

        CCNode* parent = m_progressBar && m_progressBar->getParent() ? m_progressBar->getParent() : static_cast<CCNode*>(this);
        auto win = CCDirector::get()->getWinSize();
        CCPoint pos { win.width / 2.f, win.height - 30.f };
        if (m_progressBar && m_progressBar->isVisible()) {
            auto world = m_progressBar->convertToWorldSpace({ m_progressBar->getContentSize().width / 2.f, 0.f });
            pos = parent->convertToNodeSpace(world) - CCPoint { 0.f, 13.f };
        }

        auto banner = CCNode::create();
        banner->setPosition(pos);
        auto text_ = label(text, "bigFont.fnt", 0.38f, 260.f);
        text_->setColor(color);
        auto size = text_->getScaledContentSize();
        auto back = panel({ size.width + 16.f, size.height + 6.f }, { 0, 0, 0 }, 120);
        banner->addChild(back);
        banner->addChild(text_);
        parent->addChild(banner, 200);
        m_fields->banner = banner;

        banner->setScale(0.f);
        banner->runAction(CCSequence::create(
            CCEaseBackOut::create(CCScaleTo::create(0.25f, 1.f)),
            CCDelayTime::create(hold),
            CCEaseBackIn::create(CCScaleTo::create(0.2f, 0.f)),
            CCRemoveSelf::create(),
            nullptr));
        if (sound) playSound(sound);
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        PlayLayer::destroyPlayer(player, object);
        auto level = m_fields->level;
        if (!level || object == m_anticheatSpike || m_fields->deathShown) return;
        if (!player || !player->m_isDead || m_isPracticeMode || m_isTestMode || m_isPlatformer) return;
        if (!hudEnabled() || !Mod::get()->getSettingValue<bool>("hud-death-info")) return;
        m_fields->deathShown = true;

        double record = level->recordPercent;
        double gap = record - m_fields->peak;
        if (m_fields->passedRecord) {
            showBanner(T("Au-dela du record mondial !", "Past the world record!"), kGold, nullptr, 1.1f);
        } else if (record > 0.0 && gap > 0.0 && gap <= 20.0) {
            showBanner(fmt::format(fmt::runtime(T("Record mondial : il manquait {}", "World record: {} short")),
                ill::formatPercent(std::ceil(gap * 10.0) / 10.0)), kYellow, nullptr, 1.1f);
        } else if (m_fields->passedBest) {
            showBanner(fmt::format(fmt::runtime(T("Record perso : +{}%", "Personal best: +{}%")),
                static_cast<int>(m_fields->peak) - m_fields->best), kAccent, nullptr, 1.1f);
        }
    }
};

// Bouton du rang dans le menu pause : la fiche s'ouvre sans quitter le niveau.
class $modify(ILLPauseLayer, PauseLayer) {
    static void onModify(auto& self) {
        (void)self.setHookPriorityPost("PauseLayer::customSetup", Priority::Late);
    }

    void customSetup() {
        PauseLayer::customSetup();
        if (!Mod::get()->getSettingValue<bool>("pause-button")) return;
        auto* play = PlayLayer::get();
        if (!play || !play->m_level) return;
        auto level = ill::ImpossibleLevelsAPI::findByGameID(play->m_level->m_levelID.value());
        auto menu = typeinfo_cast<CCMenu*>(this->getChildByID("right-button-menu"));
        if (!level || !menu) return;

        auto node = CCNode::create();
        node->setContentSize({ 40.f, 42.f });
        node->setAnchorPoint({ 0.5f, 0.5f });
        if (level->list == ill::ListType::SLL) {
            auto tag = label("SLL", "bigFont.fnt", 0.48f, 34.f);
            tag->setColor({ 189, 67, 254 });
            tag->setPosition({ 20.f, 26.f });
            node->addChild(tag);
        } else if (auto logo = CCSprite::create("ill-logo.png"_spr)) {
            limitNodeSize(logo, { 30.f, 30.f }, 1.f, 0.02f);
            logo->setPosition({ 20.f, 26.f });
            node->addChild(logo);
        }
        auto rank = label(level->rank > 0 ? fmt::format("#{}", level->rank) : ill::listShortName(level->list), "bigFont.fnt", 0.34f, 40.f);
        rank->setColor(rankColor(level->rank));
        rank->setPosition({ 20.f, 6.f });
        node->addChild(rank, 1);

        auto button = CCMenuItemExt::createSpriteExtra(node, [level](auto*) {
            if (auto popup = LevelDetailsPopup::create({ level }, 0, {})) popup->show();
        });
        button->setID("rank-button"_spr);
        menu->addChild(button);
        menu->updateLayout();
    }
};

// Fin de niveau : bandeau au-dessus du panneau quand le niveau est dans la liste.
class $modify(ILLEndLevelLayer, EndLevelLayer) {
    void customSetup() {
        EndLevelLayer::customSetup();
        auto* play = m_playLayer;
        if (!play || !play->m_level || play->m_isPracticeMode || play->m_isTestMode || !hudEnabled()) return;
        auto level = ill::ImpossibleLevelsAPI::findByGameID(play->m_level->m_levelID.value());
        if (!level || !m_mainLayer) return;

        auto win = CCDirector::get()->getWinSize();
        auto banner = CCNode::create();
        banner->setPosition({ win.width / 2.f, win.height - 20.f });

        auto title = label(level->rank > 0
                ? fmt::format(fmt::runtime(T("{} #{} battu !", "{} #{} beaten!")), ill::listName(level->list), level->rank)
                : fmt::format(fmt::runtime(T("Niveau {} battu !", "{} level beaten!")), ill::listShortName(level->list)),
            "goldFont.fnt", 0.6f, 330.f);
        title->setPositionY(4.f);
        banner->addChild(title);
        auto sub = label(level->cleared
            ? T("Un passage de plus pour l'histoire de la liste", "One more clear for the history of the list")
            : T("La liste le compte encore comme jamais battu : envoie ton passage !", "The list still counts it as unbeaten: submit your run!"),
            "bigFont.fnt", 0.3f, 330.f);
        sub->setColor(level->cleared ? kMuted : kGold);
        sub->setPositionY(-12.f);
        banner->addChild(sub);
        m_mainLayer->addChild(banner, 50);

        popIn(banner, 0.7f);
        banner->runAction(CCSequence::create(
            CCDelayTime::create(0.8f),
            CallFuncExt::create([banner] {
                burst(banner, { 0.f, 0.f }, kGold, 20, 90.f, 0.45f);
                playSound("achievement_01.ogg");
            }),
            nullptr));
    }
};
