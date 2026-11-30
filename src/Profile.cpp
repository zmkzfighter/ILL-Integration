#include "ExploreCommon.hpp"
#include <Geode/binding/GJAccountManager.hpp>
#include <Geode/binding/GJUserScore.hpp>
#include <Geode/binding/GameLevelManager.hpp>
#include <Geode/binding/UserListDelegate.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/ui/TextInput.hpp>
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include "Insights.hpp"
#include "Lang.hpp"
#include "ThumbnailCache.hpp"
#include "UserData.hpp"

using namespace geode::prelude;
using namespace ill::ui;
using ill::T;

namespace ill::explore {

    namespace {
        std::string points(double value) {
            return fmt::format("{:.0f}", value);
        }

        // --- Profil

        class ProfilePopup : public Popup {
        protected:
            CCLabelBMFont* m_place = nullptr;
            CCLabelBMFont* m_official = nullptr;

        public:
            ILL_POPUP_CREATE(ProfilePopup)

            bool init(Context const& ctx) {
                if (!Popup::init(400.f, 276.f, "GJ_square02.png")) return false;
                this->setID("ProfilePopup"_spr);
                auto name = UserData::get()->playerName();
                this->setTitle(name.empty() ? std::string(T("Profil", "Profile")) : name, "goldFont.fnt", 0.7f, 20.f);

                auto profile = buildProfile();

                CCSize box { 88.f, 40.f };
                struct Stat { std::string caption; ccColor3B color; double value; bool approx; };
                Stat stats[] = {
                    { T("points estimes", "estimated points"), kGold, profile.points, true },
                    { T("place estimee", "estimated place"), kAccent, 0.0, false },
                    { T("niveaux joues", "levels played"), kGreen, static_cast<double>(profile.started), false },
                    { T("au-dela du WR", "past the WR"), kYellow, static_cast<double>(profile.aboveRecord), false },
                };
                for (size_t i = 0; i < 4; i++) {
                    CCLabelBMFont* value = nullptr;
                    auto node = statBox(box, stats[i].caption, stats[i].color, &value);
                    m_mainLayer->addChildAtPosition(node, Anchor::Top, ccp((static_cast<float>(i) - 1.5f) * 94.f, -60.f));
                    popIn(node, 0.04f * static_cast<float>(i));
                    if (i == 1) {
                        m_place = value;
                        value->setString("...");
                        continue;
                    }
                    countUp(value, 0.0, stats[i].value, [approx = stats[i].approx](double v) {
                        return (approx ? "~" : "") + fmt::format("{:.0f}", v);
                    }, 0.8f, 0.15f);
                }

                m_official = label(T("Classement officiel : chargement...", "Official leaderboard: loading..."), "chatFont.fnt", 0.55f, 370.f);
                m_official->setColor(kMuted);
                m_mainLayer->addChildAtPosition(m_official, Anchor::Top, ccp(0.f, -91.f));

                WeakRef<ProfilePopup> weak = this;
                ImpossibleLevelsAPI::get()->fetchLeaderboard([weak, mine = profile.points, name](auto const& board, std::string const& error) {
                    auto self = weak.lock();
                    if (!self) return;
                    if (!error.empty() || board.empty()) {
                        self->m_place->setString("?");
                        self->m_official->setString(T("Classement officiel indisponible", "Official leaderboard unavailable"));
                        return;
                    }
                    int place = estimatePlace(board, mine);
                    countUp(self->m_place, static_cast<double>(board.size()), place, [](double v) {
                        return fmt::format("#{:.0f}", v);
                    }, 0.9f);
                    auto it = std::find_if(board.begin(), board.end(), [&](auto const& entry) { return entry.nameLower == name; });
                    if (it == board.end()) {
                        self->m_official->setString(T("Pas encore dans le classement officiel : envoie un record !",
                            "Not on the official leaderboard yet: submit a record!"));
                    } else {
                        self->m_official->setString(fmt::format(fmt::runtime(T("Classement officiel : #{} avec {} points", "Official leaderboard: #{} with {} points")),
                            it->place, points(it->points)).c_str());
                        self->m_official->setColor(kGold);
                    }
                });

                auto list = addScrollList(m_mainLayer, 200.f, 372.f, 14.f, 276.f - 104.f);
                std::vector<CCNode*> nodes;
                float width = 372.f;

                if (!profile.tags.empty()) {
                    nodes.push_back(sectionTitle(T("Tes tags preferes", "Your favorite tags"), width));
                    auto row = CCNode::create();
                    row->setContentSize({ width, 18.f });
                    float x = 8.f;
                    for (auto const& [tagId, count] : profile.tags) {
                        auto const* tag = ImpossibleLevelsAPI::get()->tag(tagId);
                        if (!tag) continue;
                        auto chip = pill(fmt::format("{} {}", tag->name, count), kRow);
                        if (x + chip->getContentSize().width > width - 8.f) break;
                        chip->setPosition({ x, 9.f });
                        row->addChild(chip);
                        x += chip->getContentSize().width + 5.f;
                    }
                    nodes.push_back(row);
                }

                if (!profile.tiers.empty()) {
                    nodes.push_back(sectionTitle(T("Avancement par palier", "Progress by tier"), width));
                    float delay = 0.2f;
                    for (auto const& tier : profile.tiers) {
                        auto row = CCNode::create();
                        row->setContentSize({ width, 22.f });
                        auto tierName = label(tier.tier.name, "bigFont.fnt", 0.3f, 110.f);
                        tierName->setColor(tier.tier.color);
                        tierName->setAnchorPoint({ 0.f, 0.5f });
                        tierName->setPosition({ 8.f, 11.f });
                        row->addChild(tierName);

                        int percent = tier.total > 0 ? tier.started * 100 / tier.total : 0;
                        auto bar = progressBar({ 150.f, 6.f }, percent, tier.tier.color, true, delay);
                        bar->setPosition({ 124.f, 8.f });
                        row->addChild(bar);
                        delay += 0.05f;

                        auto info = label(fmt::format(fmt::runtime(T("{}/{} joues, record {}%", "{}/{} played, best {}%")),
                            tier.started, tier.total, tier.best), "chatFont.fnt", 0.5f, 90.f);
                        info->setColor(kMuted);
                        info->setAnchorPoint({ 1.f, 0.5f });
                        info->setPosition({ width - 8.f, 11.f });
                        row->addChild(info);
                        nodes.push_back(row);
                    }
                }

                if (!profile.top.empty()) {
                    nodes.push_back(sectionTitle(T("Tes plus gros apports", "Your biggest contributions"), width));
                    auto levels = std::make_shared<LevelList>();
                    for (auto const& [level, value] : profile.top) {
                        size_t index = levels->size();
                        levels->push_back(level);
                        RowSpec spec;
                        spec.lead = level->rank > 0 ? fmt::format("#{}", level->rank) : std::string("#?");
                        spec.leadColor = rankColor(level->rank);
                        spec.title = level->name;
                        spec.subtitle = fmt::format(fmt::runtime(T("Ton meilleur : {}%", "Your best: {}%")),
                            UserData::get()->progress(level->levelID).percent);
                        spec.value = "~" + points(value) + " pts";
                        spec.valueColor = kGold;
                        nodes.push_back(listRow({ width, 32.f }, spec, [levels, index, ctx] { showLevel(*levels, index, ctx.callbacks); }));
                    }
                }

                auto note = label(T("Estimations faites a partir de ta sauvegarde, comme si chaque meilleur pourcentage etait un record valide.",
                    "Estimates from your save, as if each best percentage were a verified record."), "chatFont.fnt", 0.45f, width - 16.f);
                note->setColor(kMuted);
                auto holder = CCNode::create();
                holder->setContentSize({ width, 20.f });
                note->setPosition({ width / 2.f, 10.f });
                holder->addChild(note);
                nodes.push_back(holder);

                if (profile.started == 0) {
                    fillListMessage(list, T("Joue un niveau de la liste pour remplir ton profil !", "Play a level from the list to fill your profile!"));
                } else {
                    fillList(list, nodes);
                    animateRows(list, 6);
                }
                return true;
            }
        };

        // --- Comparer

        struct Score {
            double value = 0.0;
            std::string text;
        };

        // Meilleur passage par niveau (listId). Nom vide : ta sauvegarde.
        std::unordered_map<int, Score> scoresOf(std::string const& player) {
            std::unordered_map<int, Score> out;
            auto* api = ImpossibleLevelsAPI::get();
            if (player.empty()) {
                for (auto const& level : api->cached()) {
                    if (level->levelID <= 0) continue;
                    int best = UserData::get()->progress(level->levelID).percent;
                    if (best > 0) out[level->listId] = { static_cast<double>(best), fmt::format("{}%", best) };
                }
                return out;
            }
            for (auto const& item : api->recordsOf(player)) {
                auto const& record = *item.record;
                double value = record.fromZero() ? record.end : record.length();
                auto& slot = out[item.level->listId];
                if (value > slot.value) slot = { value, record.runString() };
            }
            return out;
        }

        class ComparePopup : public Popup, public UserListDelegate {
        protected:
            Context m_ctx;
            TextInput* m_left = nullptr;
            TextInput* m_right = nullptr;
            CCLabelBMFont* m_summary = nullptr;
            ScrollLayer* m_list = nullptr;
            bool m_duelShown = false;
            bool m_friendsRequested = false;

        public:
            ILL_POPUP_CREATE(ComparePopup)

            ~ComparePopup() override {
                releaseDelegate();
            }

            void releaseDelegate() {
                auto* glm = GameLevelManager::sharedState();
                if (glm->m_userListDelegate == this) glm->m_userListDelegate = nullptr;
            }

            void setSummary(std::string const& text, ccColor3B color) {
                m_summary->setString(text.c_str());
                m_summary->limitLabelWidth(370.f, 0.4f, 0.1f);
                m_summary->setColor(color);
            }

            // Amis GD : la liste deja chargee par le jeu, sinon une requete.
            void showFriends() {
                m_duelShown = false;
                setSummary(T("Laisse le champ de gauche vide pour utiliser ta sauvegarde",
                    "Leave the left field empty to use your save"), kMuted);
                if (GJAccountManager::sharedState()->m_accountID <= 0) {
                    fillListMessage(m_list, T("Entre un pseudo a droite.\nConnecte-toi a ton compte GD pour voir tes amis ici.",
                        "Enter a name on the right.\nLog in to your GD account to see your friends here."));
                    return;
                }
                auto* glm = GameLevelManager::sharedState();
                if (auto stored = glm->getStoredUserList(UserListType::Friends)) {
                    fillFriends(stored);
                    return;
                }
                fillListMessage(m_list, T("Chargement de tes amis...", "Loading your friends..."));
                if (m_friendsRequested) return;
                m_friendsRequested = true;
                glm->m_userListDelegate = this;
                glm->getUserList(UserListType::Friends);
            }

            void getUserListFinished(CCArray* scores, UserListType type) override {
                if (type != UserListType::Friends) return;
                releaseDelegate();
                m_friendsRequested = false;
                if (!m_duelShown) fillFriends(scores);
            }

            void getUserListFailed(UserListType type, GJErrorCode) override {
                if (type != UserListType::Friends) return;
                releaseDelegate();
                m_friendsRequested = false;
                if (!m_duelShown) {
                    fillListMessage(m_list, T("Aucun ami trouve, ou pas de connexion.\nEntre un pseudo a droite.",
                        "No friends found, or offline.\nEnter a name on the right."));
                }
            }

            void fillFriends(CCArray* scores) {
                struct Friend {
                    std::string name;
                    size_t records;
                };
                std::vector<Friend> friends;
                auto* api = ImpossibleLevelsAPI::get();
                for (auto* score : CCArrayExt<GJUserScore*>(scores)) {
                    auto name = std::string(score->m_userName);
                    if (!name.empty()) friends.push_back({ name, api->recordsOf(name).size() });
                }
                if (friends.empty()) {
                    fillListMessage(m_list, T("Ta liste d'amis GD est vide.\nEntre un pseudo a droite.",
                        "Your GD friends list is empty.\nEnter a name on the right."));
                    return;
                }
                // Ceux qui ont des records sur la liste d'abord.
                std::sort(friends.begin(), friends.end(), [](Friend const& a, Friend const& b) {
                    if (a.records != b.records) return a.records > b.records;
                    return string::toLower(a.name) < string::toLower(b.name);
                });

                WeakRef<ComparePopup> weak = this;
                std::vector<CCNode*> nodes;
                for (auto const& item : friends) {
                    if (nodes.size() >= 100) break;
                    RowSpec spec;
                    spec.title = item.name;
                    spec.subtitle = item.records == 0 ? std::string(T("Aucun record sur la liste", "No record on the list"))
                        : fmt::format(fmt::runtime(item.records > 1 ? T("{} records sur la liste", "{} records on the list")
                            : T("{} record sur la liste", "{} record on the list")), item.records);
                    spec.value = T("Duel", "Duel");
                    spec.valueColor = item.records > 0 ? kGreen : kMuted;
                    nodes.push_back(listRow({ 372.f, 32.f }, spec, [weak, name = item.name] {
                        // Differe : compare() remplace la liste, donc cette ligne.
                        queueInMainThread([weak, name] {
                            if (auto self = weak.lock()) {
                                self->m_right->setString(name);
                                self->compare();
                            }
                        });
                    }));
                }
                fillList(m_list, nodes);
                animateRows(m_list);
                setSummary(T("Tes amis : touches-en un pour le duel", "Your friends: tap one to duel"), kMuted);
            }

            bool init(Context const& ctx) {
                if (!Popup::init(400.f, 276.f, "GJ_square02.png")) return false;
                m_ctx = ctx;
                this->setID("ComparePopup"_spr);
                this->setTitle(T("Comparer", "Compare"));

                m_left = TextInput::create(130.f, T("Toi (sauvegarde)", "You (save)"));
                m_left->setCommonFilter(CommonFilter::Any);
                m_mainLayer->addChildAtPosition(m_left, Anchor::Top, ccp(-118.f, -48.f));
                auto versus = label("VS", "goldFont.fnt", 0.6f);
                m_mainLayer->addChildAtPosition(versus, Anchor::Top, ccp(-36.f, -48.f));
                m_right = TextInput::create(130.f, T("Joueur", "Player"));
                m_right->setCommonFilter(CommonFilter::Any);
                m_mainLayer->addChildAtPosition(m_right, Anchor::Top, ccp(46.f, -48.f));

                CCNode* friendsIcon = frameSprite("accountBtn_friends_001.png", 26.f);
                if (!friendsIcon) friendsIcon = label(T("Amis", "Friends"), "bigFont.fnt", 0.3f, 30.f);
                auto friendsBtn = CCMenuItemExt::createSpriteExtra(friendsIcon, [this](auto*) {
                    m_left->unfocus();
                    m_right->unfocus();
                    showFriends();
                });
                friendsBtn->setID("friends-button"_spr);
                m_buttonMenu->addChildAtPosition(friendsBtn, Anchor::Top, ccp(134.f, -48.f));

                m_buttonMenu->addChildAtPosition(textButton("OK", { 34.f, 24.f }, kAccent, [this] { compare(); }),
                    Anchor::Top, ccp(172.f, -48.f));

                m_summary = label("", "bigFont.fnt", 0.4f, 370.f);
                m_mainLayer->addChildAtPosition(m_summary, Anchor::Top, ccp(0.f, -76.f));

                m_list = addScrollList(m_mainLayer, 200.f, 372.f, 14.f, 276.f - 90.f);
                showFriends();
                return true;
            }

            void compare() {
                auto leftName = string::toLower(string::trim(m_left->getString()));
                auto rightName = string::toLower(string::trim(m_right->getString()));
                m_left->unfocus();
                m_right->unfocus();
                if (rightName.empty()) {
                    showFriends();
                    return;
                }
                m_duelShown = true;
                auto a = scoresOf(leftName);
                auto b = scoresOf(rightName);
                std::string aName = leftName.empty() ? std::string(T("Toi", "You")) : leftName;

                auto* api = ImpossibleLevelsAPI::get();
                LevelList levels;
                for (auto const& [id, score] : a) if (auto lvl = api->byListID(id)) levels.push_back(lvl);
                for (auto const& [id, score] : b) {
                    if (!a.contains(id)) if (auto lvl = api->byListID(id)) levels.push_back(lvl);
                }
                std::sort(levels.begin(), levels.end(), [](auto const& x, auto const& y) { return x->rank < y->rank; });
                if (levels.empty()) {
                    m_summary->setString("");
                    fillListMessage(m_list, T("Aucun record trouve pour ces joueurs", "No record found for these players"));
                    return;
                }

                int winsA = 0, winsB = 0;
                std::vector<CCNode*> nodes;
                auto shared = std::make_shared<LevelList>();
                for (auto const& level : levels) {
                    auto sa = a.contains(level->listId) ? a[level->listId] : Score {};
                    auto sb = b.contains(level->listId) ? b[level->listId] : Score {};
                    if (sa.value > sb.value) winsA++;
                    else if (sb.value > sa.value) winsB++;
                    if (nodes.size() >= 100) continue;

                    size_t index = shared->size();
                    shared->push_back(level);
                    RowSpec spec;
                    spec.lead = level->rank > 0 ? fmt::format("#{}", level->rank) : std::string("#?");
                    spec.leadColor = rankColor(level->rank);
                    spec.title = level->name;
                    spec.subtitle = fmt::format("{} : {}   -   {} : {}", aName, sa.text.empty() ? "-" : sa.text,
                        rightName, sb.text.empty() ? "-" : sb.text);
                    if (sa.value != sb.value) {
                        spec.value = sa.value > sb.value ? aName : rightName;
                        spec.valueColor = sa.value > sb.value ? kGreen : kRed;
                    } else {
                        spec.value = T("Egalite", "Tie");
                        spec.valueColor = kMuted;
                    }
                    nodes.push_back(listRow({ 372.f, 32.f }, spec, [shared, index, ctx = m_ctx] { showLevel(*shared, index, ctx.callbacks); }));
                }
                fillList(m_list, nodes);
                animateRows(m_list);

                m_summary->setString(fmt::format("{}  {} - {}  {}", aName, winsA, winsB, rightName).c_str());
                m_summary->limitLabelWidth(370.f, 0.4f, 0.1f);
                m_summary->setColor(winsA > winsB ? kGreen : winsA < winsB ? kRed : ccWHITE);
                bounce(m_summary, m_summary->getScale(), 1.2f);
                if (winsA != winsB) burst(m_mainLayer, m_summary->getPosition(), winsA > winsB ? kGreen : kRed, 10, 60.f, 0.3f);
            }
        };

        // --- Hors ligne

        class OfflinePopup : public Popup {
        protected:
            CCLabelBMFont* m_usage = nullptr;
            CCLabelBMFont* m_progressText = nullptr;
            CCLayerColor* m_progressFill = nullptr;
            bool m_busy = false;

        public:
            ILL_POPUP_CREATE(OfflinePopup)

            bool init() {
                if (!Popup::init(320.f, 224.f, "GJ_square02.png")) return false;
                this->setID("OfflinePopup"_spr);
                this->setTitle(T("Hors ligne", "Offline"));

                auto info = label(T("Les vignettes vues sont gardees sur le disque.\nPrecharge celles de tes favoris et de tes listes\npour les avoir sans connexion.",
                    "Thumbnails you see are kept on disk.\nPreload your favorites and lists\nto have them offline."), "chatFont.fnt", 0.55f, 290.f);
                info->setAlignment(kCCTextAlignmentCenter);
                m_mainLayer->addChildAtPosition(info, Anchor::Top, ccp(0.f, -62.f));

                m_usage = label("...", "bigFont.fnt", 0.34f, 290.f);
                m_usage->setColor(kMuted);
                m_mainLayer->addChildAtPosition(m_usage, Anchor::Top, ccp(0.f, -100.f));

                auto track = CCLayerColor::create({ 0, 0, 0, 190 }, 240.f, 8.f);
                m_mainLayer->addChildAtPosition(track, Anchor::Top, ccp(-120.f, -126.f));
                m_progressFill = CCLayerColor::create({ kGreen.r, kGreen.g, kGreen.b, 255 }, 240.f, 8.f);
                m_progressFill->ignoreAnchorPointForPosition(false);
                m_progressFill->setAnchorPoint({ 0.f, 0.f });
                m_progressFill->setScaleX(0.f);
                m_mainLayer->addChildAtPosition(m_progressFill, Anchor::Top, ccp(-120.f, -126.f));
                m_progressText = label("", "chatFont.fnt", 0.5f);
                m_mainLayer->addChildAtPosition(m_progressText, Anchor::Top, ccp(0.f, -140.f));

                bool enabled = Mod::get()->getSettingValue<bool>("thumbnail-disk-cache");
                if (!enabled) {
                    m_progressText->setString(T("Reglage \"Vignettes hors ligne\" desactive", "\"Offline thumbnails\" setting is off"));
                    m_progressText->setColor(kYellow);
                }

                m_buttonMenu->addChildAtPosition(textButton(T("Precharger", "Preload"), { 110.f, 26.f }, kGreen, [this] { preload(); }),
                    Anchor::Bottom, ccp(-62.f, 26.f));
                m_buttonMenu->addChildAtPosition(textButton(T("Vider", "Clear"), { 90.f, 26.f }, kRed, [this] { clear(); }),
                    Anchor::Bottom, ccp(66.f, 26.f));
                refreshUsage();
                return true;
            }

            void refreshUsage() {
                WeakRef<OfflinePopup> weak = this;
                ThumbnailCache::get()->diskUsage([weak](size_t files, uint64_t bytes) {
                    auto self = weak.lock();
                    if (!self) return;
                    self->m_usage->setString(fmt::format(fmt::runtime(T("{} vignettes sur le disque ({:.1f} Mo)", "{} thumbnails on disk ({:.1f} MB)")),
                        files, static_cast<double>(bytes) / 1048576.0).c_str());
                });
            }

            void preload() {
                if (m_busy) return;
                if (!Mod::get()->getSettingValue<bool>("thumbnail-disk-cache")) {
                    openSettingsPopup(Mod::get());
                    return;
                }
                auto* user = UserData::get();
                auto* api = ImpossibleLevelsAPI::get();
                std::vector<int> ids;
                auto add = [&](int listId) {
                    if (auto lvl = api->byListID(listId); lvl && lvl->levelID > 0) ids.push_back(lvl->levelID);
                };
                for (int id : user->favorites()) add(id);
                for (auto const& list : user->lists()) for (int id : list.levels) add(id);
                if (auto daily = dailyLevel(); daily && daily->levelID > 0) ids.push_back(daily->levelID);
                std::sort(ids.begin(), ids.end());
                ids.erase(std::unique(ids.begin(), ids.end()), ids.end());

                if (ids.empty()) {
                    m_progressText->setString(T("Aucun favori ni niveau dans tes listes", "No favorite or level in your lists"));
                    m_progressText->setColor(kYellow);
                    return;
                }
                m_busy = true;
                m_progressText->setColor(ccWHITE);
                WeakRef<OfflinePopup> weak = this;
                ThumbnailCache::get()->prefetch(std::move(ids), [weak](size_t done, size_t total) {
                    auto self = weak.lock();
                    if (!self) return;
                    float ratio = total > 0 ? static_cast<float>(done) / static_cast<float>(total) : 1.f;
                    self->m_progressFill->stopAllActions();
                    self->m_progressFill->runAction(CCEaseExponentialOut::create(CCScaleTo::create(0.25f, ratio, 1.f)));
                    self->m_progressText->setString(fmt::format("{} / {}", done, total).c_str());
                    if (done >= total) {
                        self->m_busy = false;
                        self->m_progressText->setString(T("Pret pour le hors-ligne !", "Ready for offline!"));
                        self->m_progressText->setColor(kGreen);
                        bounce(self->m_progressText, self->m_progressText->getScale(), 1.3f);
                        burst(self->m_mainLayer, self->m_progressText->getPosition(), kGreen, 10, 50.f, 0.3f);
                        self->refreshUsage();
                    }
                });
            }

            void clear() {
                if (m_busy) return;
                WeakRef<OfflinePopup> weak = this;
                createQuickPopup(T("Vider le cache ?", "Clear the cache?"),
                    T("Les vignettes seront retelechargees quand tu les reverras.", "Thumbnails will be downloaded again when you see them."),
                    T("Annuler", "Cancel"), T("Vider", "Clear"),
                    [weak](FLAlertLayer*, bool confirm) {
                        if (!confirm) return;
                        ThumbnailCache::get()->clearDisk([weak] {
                            auto self = weak.lock();
                            if (!self) return;
                            self->m_progressFill->setScaleX(0.f);
                            self->m_progressText->setString("");
                            self->refreshUsage();
                        });
                    });
            }
        };
    }

    void openProfile(Context const& ctx) {
        if (auto popup = ProfilePopup::create(ctx)) popup->show();
    }

    void openCompare(Context const& ctx) {
        if (auto popup = ComparePopup::create(ctx)) popup->show();
    }

    void openOffline() {
        if (auto popup = OfflinePopup::create()) popup->show();
    }

}
