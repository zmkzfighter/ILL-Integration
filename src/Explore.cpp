#include "ExploreCommon.hpp"
#include <Geode/ui/TextInput.hpp>
#include <algorithm>
#include <cmath>
#include <ctime>
#include "Insights.hpp"
#include "Lang.hpp"
#include "UserData.hpp"

using namespace geode::prelude;
using namespace ill::ui;
using ill::T;

namespace ill::explore {

    CCNode* levelCard(LevelPtr const& level, CCSize const& size) {
        auto root = CCNode::create();
        root->setContentSize(size);
        root->setAnchorPoint({ 0.5f, 0.5f });
        auto bg = panel(size, kRow, 230);
        bg->setPosition(size / 2.f);
        root->addChild(bg);

        float thumbH = size.height - 8.f;
        float thumbW = thumbH * 16.f / 9.f;
        auto thumb = Thumbnail::create(level->levelID, { thumbW, thumbH });
        thumb->setPosition({ 4.f + thumbW / 2.f, size.height / 2.f });
        root->addChild(thumb);
        thumb->load(true);

        float left = thumbW + 12.f;
        float width = size.width - left - 8.f;
        auto rank = label(level->rank > 0 ? fmt::format("#{}", level->rank) : "#?", "bigFont.fnt", 0.42f, 60.f);
        rank->setColor(rankColor(level->rank));
        rank->setAnchorPoint({ 0.f, 0.5f });
        rank->setPosition({ left, size.height * 0.74f });
        root->addChild(rank);

        float rankW = rank->getScaledContentSize().width + 6.f;
        auto name = label(level->name, "bigFont.fnt", 0.42f, std::max(30.f, width - rankW));
        name->setAnchorPoint({ 0.f, 0.5f });
        name->setPosition({ left + rankW, size.height * 0.74f });
        root->addChild(name);

        auto creator = label(fmt::format(fmt::runtime(T("par {}", "by {}")), level->creditsString()), "chatFont.fnt", 0.55f, width);
        creator->setColor(kMuted);
        creator->setAnchorPoint({ 0.f, 0.5f });
        creator->setPosition({ left, size.height * 0.45f });
        root->addChild(creator);

        if (auto const* tier = ImpossibleLevelsAPI::get()->tierOf(level->rank)) {
            auto tag = pill(tier->name, tier->color, textOn(tier->color));
            tag->setPosition({ left, size.height * 0.18f });
            root->addChild(tag);
        }
        return root;
    }

    void showLevel(LevelList const& levels, size_t index, LevelDetailsPopup::Callbacks const& callbacks) {
        if (index >= levels.size()) return;
        if (auto popup = LevelDetailsPopup::create(levels, index, callbacks)) popup->show();
    }

    CCNode* statBox(CCSize const& size, std::string const& caption, ccColor3B color, CCLabelBMFont** value) {
        auto root = CCNode::create();
        root->setContentSize(size);
        root->setAnchorPoint({ 0.5f, 0.5f });
        auto bg = panel(size, kPanel, 220);
        bg->setPosition(size / 2.f);
        root->addChild(bg);

        auto number = label("0", "bigFont.fnt", 0.5f, size.width - 10.f);
        number->setColor(color);
        number->setPosition({ size.width / 2.f, size.height * 0.62f });
        root->addChild(number);
        if (value) *value = number;

        auto text = label(caption, "chatFont.fnt", 0.5f, size.width - 8.f);
        text->setColor(kMuted);
        text->setPosition({ size.width / 2.f, size.height * 0.24f });
        root->addChild(text);
        return root;
    }

    CCNode* sectionTitle(std::string const& text, float width) {
        auto root = CCNode::create();
        root->setContentSize({ width, 22.f });
        auto lbl = label(text, "goldFont.fnt", 0.5f, width - 12.f);
        lbl->setAnchorPoint({ 0.f, 0.5f });
        lbl->setPosition({ 6.f, 10.f });
        root->addChild(lbl);
        return root;
    }

    namespace {
        std::string timeUntilTomorrow() {
            auto left = 86400 - static_cast<int>(std::time(nullptr) % 86400);
            return fmt::format("{}h{:02}", left / 3600, (left % 3600) / 60);
        }

        // --- Hub

        struct TileSpec {
            char const* frame;
            std::string title;
            std::string subtitle;
            ccColor3B color;
            std::function<void()> action;
            bool badge = false;
        };

        CCNode* makeTile(TileSpec const& spec) {
            CCSize size { 86.f, 96.f };
            auto node = CCNode::create();
            node->setContentSize(size);
            node->setAnchorPoint({ 0.5f, 0.5f });

            auto bg = panel(size, kPanel, 235);
            bg->setPosition(size / 2.f);
            node->addChild(bg);
            auto strip = panel({ size.width - 14.f, 4.f }, spec.color);
            strip->setPosition({ size.width / 2.f, size.height - 7.f });
            node->addChild(strip);

            if (auto icon = frameSprite(spec.frame, 30.f)) {
                icon->setPosition({ size.width / 2.f, 60.f });
                node->addChild(icon);
            }
            auto title = label(spec.title, "bigFont.fnt", 0.3f, size.width - 8.f);
            title->setPosition({ size.width / 2.f, 31.f });
            node->addChild(title);
            auto subtitle = label(spec.subtitle, "chatFont.fnt", 0.5f, size.width - 10.f);
            subtitle->setColor(spec.color);
            subtitle->setPosition({ size.width / 2.f, 15.f });
            node->addChild(subtitle);

            if (spec.badge) {
                auto dot = panel({ 10.f, 10.f }, kRed);
                dot->setPosition({ size.width - 9.f, size.height - 9.f });
                node->addChild(dot, 2);
                dot->runAction(CCRepeatForever::create(CCSequence::create(
                    CCEaseSineInOut::create(CCScaleTo::create(0.5f, dot->getScale() * 1.3f)),
                    CCEaseSineInOut::create(CCScaleTo::create(0.5f, dot->getScale())),
                    nullptr)));
            }
            return node;
        }

        class HubPopup : public Popup {
            std::function<void()> m_changed;

        public:
            ILL_POPUP_CREATE(HubPopup)

            void onClose(CCObject* sender) override {
                auto changed = m_changed;
                Popup::onClose(sender);
                if (changed) changed();
            }

            bool init(Context const& ctx) {
                if (!Popup::init(400.f, 270.f, "GJ_square02.png")) return false;
                m_changed = ctx.changed;
                this->setID("ExplorePopup"_spr);
                this->setTitle(T("Explorer", "Explore"));

                auto const& daily = refreshDaily();
                auto todayLevel = dailyLevel();
                auto const& roulette = UserData::get()->roulette();
                auto profile = buildProfile();
                auto changes = trackedChanges().size();
                auto lists = UserData::get()->lists().size();

                std::vector<TileSpec> tiles {
                    { "GJ_timeIcon_001.png", T("Defi du jour", "Daily"),
                        daily.done ? std::string(T("Reussi !", "Done!")) : (todayLevel ? todayLevel->name : std::string("...")),
                        kCyan, [ctx] { openDaily(ctx); }, todayLevel && !daily.done },
                    { "GJ_trophyIcon_001.png", T("Objectifs", "Goals"), T("Pour toi", "For you"),
                        kYellow, [ctx] { openGoals(ctx); } },
                    { "GJ_demonIcon_001.png", "Roulette",
                        roulette.active() && roulette.listId <= 0 ? std::string(T("Palier termine", "Tier finished"))
                        : roulette.active() ? fmt::format(fmt::runtime(T("Manche {}", "Round {}")), roulette.round + 1)
                                          : fmt::format(fmt::runtime(T("Record : {}", "Best: {}")), roulette.best),
                        kPurple, [ctx] { openRoulette(ctx); } },
                    { "GJ_profileButton_001.png", T("Profil", "Profile"), fmt::format("~{:.0f} pts", profile.points),
                        kAccent, [ctx] { openProfile(ctx); } },
                    { "GJ_statsBtn_001.png", T("Comparer", "Compare"), T("Duel de records", "Record duel"),
                        kRed, [ctx] { openCompare(ctx); } },
                    { "GJ_starsIcon_001.png", T("Mes listes", "My lists"), fmt::format(fmt::runtime(lists > 1 ? T("{} listes", "{} lists") : T("{} liste", lists == 1 ? "{} list" : "{} lists")), lists),
                        kGreen, [ctx] { openLists(ctx); } },
                    { "GJ_sRecentIcon_001.png", T("Suivi", "Tracking"),
                        changes > 0 ? fmt::format(fmt::runtime(changes > 1 ? T("{} nouveautes", "{} updates") : T("{} nouveaute", "{} update")), changes) : std::string(T("Rien de neuf", "Nothing new")),
                        kGold, [ctx] { openWhatsNew(ctx); }, changes > 0 },
                    { "GJ_downloadsIcon_001.png", T("Hors ligne", "Offline"), T("Vignettes", "Thumbnails"),
                        kMuted, [] { openOffline(); } },
                };

                for (size_t i = 0; i < tiles.size(); i++) {
                    auto& spec = tiles[i];
                    auto button = CCMenuItemExt::createSpriteExtra(makeTile(spec), [action = spec.action](auto*) { action(); });
                    float x = (static_cast<float>(i % 4) - 1.5f) * 92.f;
                    float y = i < 4 ? 40.f : -62.f;
                    m_buttonMenu->addChildAtPosition(button, Anchor::Center, ccp(x, y - 8.f));
                    popIn(button, 0.03f * static_cast<float>(i));
                }
                return true;
            }
        };

        // --- Defi du jour

        class DailyPopup : public Popup {
        public:
            ILL_POPUP_CREATE(DailyPopup)

            bool init(Context const& ctx) {
                if (!Popup::init(320.f, 244.f, "GJ_square02.png")) return false;
                this->setID("DailyPopup"_spr);
                this->setTitle(T("Defi du jour", "Daily challenge"));

                auto const& state = refreshDaily();
                auto level = dailyLevel();
                if (!level) {
                    auto msg = label(T("La liste n'est pas encore chargee.", "The list is not loaded yet."), "bigFont.fnt", 0.36f, 280.f);
                    msg->setColor(kMuted);
                    m_mainLayer->addChildAtPosition(msg, Anchor::Center);
                    return true;
                }

                auto card = levelCard(level, { 292.f, 60.f });
                m_mainLayer->addChildAtPosition(card, Anchor::Top, ccp(0.f, -72.f));

                auto goal = label(fmt::format(fmt::runtime(T("Objectif : {}% depuis 0 %", "Goal: {}% from 0%")), state.goal),
                    "bigFont.fnt", 0.42f, 280.f);
                goal->setColor(kCyan);
                m_mainLayer->addChildAtPosition(goal, Anchor::Top, ccp(0.f, -118.f));

                int best = level->levelID > 0 ? UserData::get()->progress(level->levelID).percent : 0;
                auto bar = progressBar({ 240.f, 8.f }, best, kAccent, true, 0.25f);
                auto marker = CCLayerColor::create({ kCyan.r, kCyan.g, kCyan.b, 255 }, 2.f, 14.f);
                marker->setPosition({ 240.f * state.goal / 100.f - 1.f, -3.f });
                bar->addChild(marker, 2);
                m_mainLayer->addChildAtPosition(bar, Anchor::Top, ccp(-120.f, -142.f));

                auto bestLbl = label(fmt::format(fmt::runtime(T("Ton meilleur : {}%", "Your best: {}%")), best), "chatFont.fnt", 0.6f);
                bestLbl->setColor(kMuted);
                m_mainLayer->addChildAtPosition(bestLbl, Anchor::Top, ccp(0.f, -154.f));

                auto streak = label("", "goldFont.fnt", 0.6f);
                m_mainLayer->addChildAtPosition(streak, Anchor::Top, ccp(0.f, -174.f));
                countUp(streak, 0.0, state.streak, [](double v) {
                    return fmt::format(fmt::runtime(T("Serie : {} j", "Streak: {} d")), static_cast<int>(std::lround(v)));
                }, 0.6f, 0.2f);

                auto status = label(state.done
                        ? fmt::format(fmt::runtime(T("Reussi ! Prochain defi dans {}", "Done! Next challenge in {}")), timeUntilTomorrow())
                        : fmt::format(fmt::runtime(T("Nouveau defi dans {}", "New challenge in {}")), timeUntilTomorrow()),
                    "chatFont.fnt", 0.6f, 280.f);
                status->setColor(state.done ? kGreen : kMuted);
                m_mainLayer->addChildAtPosition(status, Anchor::Top, ccp(0.f, -192.f));
                if (state.done) {
                    popIn(status, 0.3f);
                    burst(m_mainLayer, status->getPosition(), kGreen, 10, 50.f, 0.3f);
                }

                LevelList levels { level };
                if (ctx.callbacks.play && level->levelID > 0) {
                    m_buttonMenu->addChildAtPosition(textButton(T("Jouer", "Play"), { 90.f, 24.f }, kGreen,
                        [play = ctx.callbacks.play, level] { play(level); }), Anchor::Bottom, ccp(-50.f, 22.f));
                }
                m_buttonMenu->addChildAtPosition(textButton(T("Fiche", "Details"), { 90.f, 24.f }, kAccent,
                    [levels, ctx] { showLevel(levels, 0, ctx.callbacks); }),
                    Anchor::Bottom, ccp(ctx.callbacks.play ? 50.f : 0.f, 22.f));
                return true;
            }
        };

        // --- Objectifs

        class GoalsPopup : public Popup {
        public:
            ILL_POPUP_CREATE(GoalsPopup)

            bool init(Context const& ctx) {
                if (!Popup::init(400.f, 270.f, "GJ_square02.png")) return false;
                this->setID("GoalsPopup"_spr);
                this->setTitle(T("Objectifs suggeres", "Suggested goals"));

                auto hint = label(T("D'apres ta sauvegarde : records mondiaux proches, niveaux commences, ton style.",
                    "From your save: world records within reach, levels you started, your style."), "chatFont.fnt", 0.55f, 370.f);
                hint->setColor(kMuted);
                m_mainLayer->addChildAtPosition(hint, Anchor::Top, ccp(0.f, -40.f));

                auto list = addScrollList(m_mainLayer, 200.f, 372.f, 16.f, 270.f - 54.f);
                auto goals = suggestGoals(40);
                if (goals.empty()) {
                    fillListMessage(list, T("Rien a proposer pour l'instant :\njoue quelques niveaux de la liste !",
                        "Nothing to suggest yet:\nplay a few levels from the list!"));
                    return true;
                }

                auto levels = std::make_shared<LevelList>();
                for (auto const& goal : goals) levels->push_back(goal.level);

                std::vector<CCNode*> nodes;
                for (size_t i = 0; i < goals.size(); i++) {
                    auto const& goal = goals[i];
                    RowSpec spec;
                    spec.lead = goal.level->rank > 0 ? fmt::format("#{}", goal.level->rank) : std::string("#?");
                    spec.leadColor = rankColor(goal.level->rank);
                    spec.title = goal.level->name;
                    spec.subtitle = goal.reason;
                    if (goal.gain >= 1.0) spec.value = fmt::format("+{:.0f} pts", goal.gain);
                    spec.valueColor = goal.color;
                    nodes.push_back(listRow({ 372.f, 34.f }, spec, [levels, i, ctx] { showLevel(*levels, i, ctx.callbacks); }));
                }
                fillList(list, nodes);
                animateRows(list);
                return true;
            }
        };

        // --- Roulette

        class RoulettePopup : public Popup {
        protected:
            Context m_ctx;
            CCNode* m_content = nullptr;

        public:
            ILL_POPUP_CREATE(RoulettePopup)

            bool init(Context const& ctx) {
                if (!Popup::init(340.f, 262.f, "GJ_square02.png")) return false;
                m_ctx = ctx;
                this->setID("RoulettePopup"_spr);
                this->setTitle("Roulette");
                rebuild();
                return true;
            }

            void rebuild() {
                if (m_content) m_content->removeFromParent();
                m_content = CCNode::create();
                m_content->setContentSize(m_size);
                m_mainLayer->addChild(m_content);
                auto menu = CCMenu::create();
                menu->setPosition({ 0.f, 0.f });
                menu->setContentSize(m_size);
                m_content->addChild(menu, 2);

                auto const& state = UserData::get()->roulette();
                float w = m_size.width;
                float h = m_size.height;

                if (!state.active()) {
                    auto intro = label(T("Un niveau au hasard : atteins 1 % depuis 0,\npuis 2 % sur le suivant, et ainsi de suite.",
                        "A random level: reach 1% from 0,\nthen 2% on the next one, and so on."), "chatFont.fnt", 0.6f, w - 30.f);
                    intro->setAlignment(kCCTextAlignmentCenter);
                    intro->setPosition({ w / 2.f, h - 52.f });
                    m_content->addChild(intro);

                    auto best = label(fmt::format(fmt::runtime(T("Meilleure partie : {}", "Best run: {}")), state.best), "goldFont.fnt", 0.5f);
                    best->setPosition({ w / 2.f, h - 78.f });
                    m_content->addChild(best);

                    auto list = addScrollList(m_content, w / 2.f, w - 40.f, 18.f, h - 94.f);
                    std::vector<CCNode*> nodes;
                    WeakRef<RoulettePopup> weak = this;
                    auto addRow = [&](std::string const& name, std::string const& range, ccColor3B color, int first, int last) {
                        RowSpec spec;
                        spec.lead = "?";
                        spec.leadColor = color;
                        spec.title = name;
                        spec.subtitle = range;
                        spec.value = T("Jouer", "Play");
                        spec.valueColor = kPurple;
                        nodes.push_back(listRow({ w - 40.f, 32.f }, spec, [weak, first, last] {
                            if (!rouletteStart(first, last)) {
                                Notification::create(T("Aucun niveau jouable dans ce palier", "No playable level in this tier"),
                                    NotificationIcon::Warning)->show();
                                return;
                            }
                            playSound("unlockPath.ogg");
                            if (auto self = weak.lock()) self->rebuild();
                        }));
                    };
                    addRow(T("Toute la liste", "Whole list"), T("Tous les niveaux jouables", "Every playable level"), kPurple, 1, 1000000);
                    for (auto const& tier : ImpossibleLevelsAPI::get()->tiers()) {
                        addRow(tier.name, fmt::format("#{} - #{}", tier.firstRank, tier.lastRank), tier.color, tier.firstRank, tier.lastRank);
                    }
                    fillList(list, nodes);
                    animateRows(list);
                    return;
                }

                if (state.listId <= 0) {
                    auto done = label(T("Palier termine !", "Tier finished!"), "goldFont.fnt", 0.8f);
                    done->setPosition({ w / 2.f, h / 2.f + 30.f });
                    m_content->addChild(done);
                    popIn(done);
                    burst(m_content, done->getPosition(), kGold, 16, 70.f, 0.4f);
                    auto score = label(fmt::format(fmt::runtime(T("Score : {}", "Score: {}")), state.round), "bigFont.fnt", 0.5f);
                    score->setPosition({ w / 2.f, h / 2.f });
                    m_content->addChild(score);
                    WeakRef<RoulettePopup> weak = this;
                    auto again = textButton(T("Nouvelle partie", "New run"), { 130.f, 26.f }, kPurple, [weak] {
                        rouletteStop();
                        if (auto self = weak.lock()) self->rebuild();
                    });
                    again->setPosition({ w / 2.f, 40.f });
                    menu->addChild(again);
                    return;
                }

                auto level = rouletteLevel();
                if (!level) {
                    // Niveau retire de la liste depuis le tirage : sans bouton,
                    // la partie resterait bloquee.
                    bool loaded = !ImpossibleLevelsAPI::get()->cached().empty();
                    auto msg = label(loaded ? T("Ce niveau n'est plus dans la liste.", "This level is no longer on the list.")
                                            : T("La liste n'est pas encore chargee.", "The list is not loaded yet."),
                        "bigFont.fnt", 0.36f, w - 30.f);
                    msg->setColor(kMuted);
                    msg->setPosition({ w / 2.f, h / 2.f });
                    m_content->addChild(msg);
                    if (loaded) {
                        WeakRef<RoulettePopup> weak = this;
                        auto again = textButton(T("Nouvelle partie", "New run"), { 130.f, 26.f }, kPurple, [weak] {
                            rouletteStop();
                            if (auto self = weak.lock()) self->rebuild();
                        });
                        again->setPosition({ w / 2.f, 40.f });
                        menu->addChild(again);
                    }
                    return;
                }

                auto round = label(fmt::format(fmt::runtime(T("Manche {}", "Round {}")), state.round + 1), "goldFont.fnt", 0.75f);
                round->setPosition({ w / 2.f, h - 50.f });
                m_content->addChild(round);
                popIn(round);

                auto card = levelCard(level, { w - 36.f, 58.f });
                card->setPosition({ w / 2.f, h - 98.f });
                m_content->addChild(card);

                auto target = label(fmt::format(fmt::runtime(T("Atteins {}% depuis 0 %", "Reach {}% from 0%")), state.target()),
                    "bigFont.fnt", 0.45f);
                target->setColor(kPurple);
                target->setPosition({ w / 2.f, h - 144.f });
                m_content->addChild(target);

                auto score = label("", "bigFont.fnt", 0.34f);
                score->setPosition({ w / 2.f, h - 166.f });
                m_content->addChild(score);
                countUp(score, 0.0, state.round, [best = state.best](double v) {
                    return fmt::format(fmt::runtime(T("Score : {}   Record : {}", "Score: {}   Best: {}")), static_cast<int>(std::lround(v)), best);
                }, 0.5f, 0.15f);

                auto hint = label(T("Valide tout seul en jeu, en mode normal depuis 0 %.", "Checked in game, in normal mode from 0%."),
                    "chatFont.fnt", 0.5f, w - 30.f);
                hint->setColor(kMuted);
                hint->setPosition({ w / 2.f, h - 184.f });
                m_content->addChild(hint);

                LevelList levels { level };
                float x = w / 2.f - 100.f;
                if (m_ctx.callbacks.play) {
                    auto play = textButton(T("Jouer", "Play"), { 90.f, 24.f }, kGreen, [play = m_ctx.callbacks.play, level] { play(level); });
                    play->setPosition({ x, 34.f });
                    menu->addChild(play);
                }
                auto details = textButton(T("Fiche", "Details"), { 90.f, 24.f }, kAccent, [levels, ctx = m_ctx] { showLevel(levels, 0, ctx.callbacks); });
                details->setPosition({ w / 2.f, 34.f });
                menu->addChild(details);

                WeakRef<RoulettePopup> weak = this;
                auto quit = textButton(T("Abandonner", "Give up"), { 90.f, 24.f }, kRed, [weak] {
                    createQuickPopup(T("Abandonner ?", "Give up?"),
                        T("La partie en cours sera perdue. Ton record reste.", "The current run will be lost. Your best stays."),
                        T("Annuler", "Cancel"), T("Abandonner", "Give up"),
                        [self = weak.lock()](FLAlertLayer*, bool confirm) {
                            if (!confirm) return;
                            rouletteStop();
                            if (self) self->rebuild();
                        });
                });
                quit->setPosition({ w / 2.f + 100.f, 34.f });
                menu->addChild(quit);
            }
        };

        // --- Suivi

        class WhatsNewPopup : public Popup {
        public:
            ILL_POPUP_CREATE(WhatsNewPopup)

            bool init(Context const& ctx) {
                if (!Popup::init(400.f, 270.f, "GJ_square02.png")) return false;
                this->setID("WhatsNewPopup"_spr);
                this->setTitle(T("Quoi de neuf ?", "What's new?"));

                // Lus une fois : la prochaine visite repart de maintenant.
                auto changes = trackedChanges();
                acknowledgeChanges();

                auto list = addScrollList(m_mainLayer, 200.f, 372.f, 16.f, 270.f - 46.f);
                if (changes.empty()) {
                    fillListMessage(list, T("Rien de nouveau sur tes niveaux suivis.\nLes favoris et tes listes sont suivis automatiquement.",
                        "Nothing new on your tracked levels.\nFavorites and your lists are tracked automatically."));
                    return true;
                }

                auto levels = std::make_shared<LevelList>();
                std::vector<CCNode*> nodes;
                for (auto const& change : changes) {
                    size_t index = levels->size();
                    levels->push_back(change.level);
                    RowSpec spec;
                    spec.lead = change.level->rank > 0 ? fmt::format("#{}", change.level->rank) : std::string("#?");
                    spec.leadColor = change.color;
                    spec.title = change.level->name;
                    spec.subtitle = change.text;
                    nodes.push_back(listRow({ 372.f, 34.f }, spec, [levels, index, ctx] { showLevel(*levels, index, ctx.callbacks); }));
                }
                fillList(list, nodes);
                animateRows(list);
                return true;
            }
        };

        // --- Listes perso

        class ListsPopup : public Popup {
        protected:
            Context m_ctx;
            ScrollLayer* m_list = nullptr;
            TextInput* m_input = nullptr;
            bool m_deleting = false;

        public:
            ILL_POPUP_CREATE(ListsPopup)

            void onClose(CCObject* sender) override {
                auto changed = m_ctx.changed;
                Popup::onClose(sender);
                if (changed) changed();
            }

            bool init(Context const& ctx) {
                if (!Popup::init(340.f, 262.f, "GJ_square02.png")) return false;
                m_ctx = ctx;
                this->setID("ListsPopup"_spr);
                this->setTitle(T("Mes listes", "My lists"));

                m_list = addScrollList(m_mainLayer, 170.f, 300.f, 58.f, 262.f - 46.f);

                m_input = TextInput::create(150.f, T("Nouvelle liste", "New list"));
                m_input->setMaxCharCount(24);
                m_input->setCommonFilter(CommonFilter::Any);
                m_mainLayer->addChildAtPosition(m_input, Anchor::BottomLeft, ccp(100.f, 30.f));

                m_buttonMenu->addChildAtPosition(textButton(T("Creer", "Create"), { 60.f, 24.f }, kGreen, [this] {
                    auto name = std::string(string::trim(m_input->getString()));
                    if (name.empty()) return;
                    UserData::get()->addList(name);
                    m_input->setString("");
                    playSound("gold01.ogg");
                    rebuild(true);
                }), Anchor::BottomLeft, ccp(214.f, 30.f));

                m_buttonMenu->addChildAtPosition(textButton(T("Gerer", "Manage"), { 60.f, 24.f }, kPanel, [this] {
                    m_deleting = !m_deleting;
                    rebuild(true);
                }), Anchor::BottomLeft, ccp(286.f, 30.f));

                rebuild(true);
                return true;
            }

            void rebuild(bool animate) {
                auto* user = UserData::get();
                std::vector<CCNode*> nodes;
                WeakRef<ListsPopup> weak = this;

                if (!m_deleting) {
                    RowSpec fav;
                    fav.lead = std::to_string(user->favorites().size());
                    fav.leadColor = kYellow;
                    fav.title = T("Favoris", "Favorites");
                    fav.subtitle = T("Les etoiles de la liste", "Starred levels");
                    nodes.push_back(listRow({ 300.f, 32.f }, fav, [weak] {
                        if (auto self = weak.lock()) self->openList(-1);
                    }));
                }
                auto const& lists = user->lists();
                for (size_t i = 0; i < lists.size(); i++) {
                    RowSpec spec;
                    spec.lead = std::to_string(lists[i].levels.size());
                    spec.leadColor = kGreen;
                    spec.title = lists[i].name;
                    if (m_deleting) {
                        spec.value = T("Supprimer", "Delete");
                        spec.valueColor = kRed;
                        spec.background = { 86, 34, 46 };
                    }
                    nodes.push_back(listRow({ 300.f, 32.f }, spec, [weak, i] {
                        auto self = weak.lock();
                        if (!self) return;
                        if (self->m_deleting) self->confirmDelete(i);
                        else self->openList(static_cast<int>(i));
                    }));
                }
                if (nodes.empty()) {
                    fillListMessage(m_list, T("Aucune liste", "No list"));
                    return;
                }
                fillList(m_list, nodes);
                if (animate) animateRows(m_list);
            }

            void confirmDelete(size_t index) {
                auto const& lists = UserData::get()->lists();
                if (index >= lists.size()) return;
                Ref<ListsPopup> self = this;
                createQuickPopup(T("Supprimer la liste ?", "Delete the list?"),
                    fmt::format(fmt::runtime(T("<cy>{}</c> sera supprimee. Les niveaux restent dans la liste ILL.",
                        "<cy>{}</c> will be deleted. The levels stay on the ILL.")), lists[index].name),
                    T("Annuler", "Cancel"), T("Supprimer", "Delete"),
                    [self, index](FLAlertLayer*, bool confirm) {
                        if (!confirm) return;
                        UserData::get()->removeList(index);
                        if (self->m_ctx.listRemoved) self->m_ctx.listRemoved(index);
                        self->rebuild(false);
                    });
            }

            void openList(int index) {
                if (m_ctx.showList) {
                    auto show = m_ctx.showList;
                    closePopups();
                    show(index);
                    return;
                }
                // Hors de l'ecran de la liste : on parcourt les fiches.
                auto* api = ImpossibleLevelsAPI::get();
                auto* user = UserData::get();
                LevelList levels;
                if (index < 0) {
                    for (int id : user->favorites()) if (auto lvl = api->byListID(id)) levels.push_back(lvl);
                } else if (static_cast<size_t>(index) < user->lists().size()) {
                    for (int id : user->lists()[index].levels) if (auto lvl = api->byListID(id)) levels.push_back(lvl);
                }
                std::sort(levels.begin(), levels.end(), [](auto const& a, auto const& b) { return a->rank < b->rank; });
                if (levels.empty()) {
                    Notification::create(T("Cette liste est vide", "This list is empty"), NotificationIcon::Info)->show();
                    return;
                }
                showLevel(levels, 0, m_ctx.callbacks);
            }
        };

        // --- Listes et note d'un niveau

        class LevelListsPopup : public Popup {
        protected:
            LevelPtr m_level;
            std::function<void()> m_changed;
            ScrollLayer* m_list = nullptr;
            TextInput* m_note = nullptr;

        public:
            ILL_POPUP_CREATE(LevelListsPopup)

            bool init(LevelPtr const& level, std::function<void()> changed) {
                if (!Popup::init(300.f, 252.f, "GJ_square02.png")) return false;
                m_level = level;
                m_changed = std::move(changed);
                this->setID("LevelListsPopup"_spr);
                this->setTitle(T("Mes listes", "My lists"));

                auto name = label(level->name, "bigFont.fnt", 0.36f, 260.f);
                name->setColor(rankColor(level->rank));
                m_mainLayer->addChildAtPosition(name, Anchor::Top, ccp(0.f, -40.f));

                m_list = addScrollList(m_mainLayer, 150.f, 260.f, 74.f, 252.f - 54.f);

                m_note = TextInput::create(260.f, T("Note perso (visible dans la fiche)", "Personal note (shown on the level page)"), "chatFont.fnt");
                m_note->setMaxCharCount(120);
                m_note->setCommonFilter(CommonFilter::Any);
                m_note->setString(UserData::get()->note(level->listId));
                m_mainLayer->addChildAtPosition(m_note, Anchor::Bottom, ccp(0.f, 40.f));

                auto hint = label(T("Enregistree a la fermeture", "Saved when closing"), "chatFont.fnt", 0.45f);
                hint->setColor(kMuted);
                m_mainLayer->addChildAtPosition(hint, Anchor::Bottom, ccp(0.f, 18.f));

                rebuild(true);
                return true;
            }

            void rebuild(bool animate) {
                auto* user = UserData::get();
                auto const& lists = user->lists();
                std::vector<CCNode*> nodes;
                WeakRef<LevelListsPopup> weak = this;
                for (size_t i = 0; i < lists.size(); i++) {
                    bool inside = user->inList(i, m_level->listId);
                    RowSpec spec;
                    spec.title = lists[i].name;
                    spec.value = inside ? T("Dedans", "Added") : T("Ajouter", "Add");
                    spec.valueColor = inside ? kGreen : kMuted;
                    spec.background = inside ? kRowDone : kRow;
                    nodes.push_back(listRow({ 260.f, 30.f }, spec, [weak, i] {
                        auto self = weak.lock();
                        if (!self) return;
                        bool added = UserData::get()->toggleInList(i, self->m_level->listId);
                        if (added) playSound("gold02.ogg");
                        self->rebuild(false);
                    }));
                }
                if (nodes.empty()) {
                    fillListMessage(m_list, T("Cree une liste depuis l'Explorer", "Create a list from Explore"));
                    return;
                }
                fillList(m_list, nodes);
                if (animate) animateRows(m_list);
            }

            void onClose(CCObject* sender) override {
                UserData::get()->setNote(m_level->listId, std::string(string::trim(m_note->getString())));
                auto changed = m_changed;
                Popup::onClose(sender);
                if (changed) changed();
            }
        };
    }

    void openHub(Context const& ctx) {
        if (auto popup = HubPopup::create(ctx)) popup->show();
    }

    void openDaily(Context const& ctx) {
        if (auto popup = DailyPopup::create(ctx)) popup->show();
    }

    void openGoals(Context const& ctx) {
        if (auto popup = GoalsPopup::create(ctx)) popup->show();
    }

    void openRoulette(Context const& ctx) {
        if (auto popup = RoulettePopup::create(ctx)) popup->show();
    }

    void openWhatsNew(Context const& ctx) {
        if (auto popup = WhatsNewPopup::create(ctx)) popup->show();
    }

    void openLists(Context const& ctx) {
        if (auto popup = ListsPopup::create(ctx)) popup->show();
    }

    void openListsFor(LevelPtr const& level, std::function<void()> changed) {
        if (!level) return;
        if (auto popup = LevelListsPopup::create(level, std::move(changed))) popup->show();
    }

}
