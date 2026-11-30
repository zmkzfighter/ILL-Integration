#include "Lang.hpp"
#include "UIHelpers.hpp"
#include <Geode/binding/ButtonSprite.hpp>
#include <Geode/loader/Dirs.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>
#include <Geode/utils/web.hpp>
#include <arc/future/Future.hpp>
#include <asp/fs/fs.hpp>
#include <functional>
#include <string>
#include <vector>

using namespace geode::prelude;
using namespace ill::ui;
using ill::T;

// Le mod n'est pas sur l'index Geode : la derniere release GitHub fait foi.
namespace ill::updater {

    namespace {
        constexpr char const* kLatestUrl = "https://api.github.com/repos/zmkzfighter/ILL-Integration/releases/latest";

        enum class State { Idle, Checking, CheckFailed, UpToDate, Available, Installing, InstallFailed, Installed };

        State s_state = State::Idle;
        std::string s_latest;
        std::string s_assetUrl;
        std::string s_error;
        std::vector<std::function<void()>> s_waiters;

        struct Latest {
            std::string version;
            std::string assetUrl;
            std::string error;
        };

        std::string withoutV(std::string text) {
            if (!text.empty() && (text[0] == 'v' || text[0] == 'V')) text.erase(0, 1);
            return text;
        }

        std::string current() {
            return withoutV(Mod::get()->getVersion().toNonVString());
        }

        arc::Future<Latest> fetchLatest() {
            Latest out;
            auto req = web::WebRequest();
            req.userAgent("ImpossibleLevelsGeodeMod/1.2");
            req.header("Accept", "application/vnd.github+json");
            req.timeout(asp::Duration::fromSecs(15));
            auto res = co_await req.get(kLatestUrl);
            if (!res.ok()) {
                out.error = res.code() > 0 ? fmt::format("HTTP {}", res.code())
                                           : std::string(T("Pas de connexion", "No connection"));
                co_return out;
            }
            auto json = res.json();
            if (!json) {
                out.error = T("Reponse illisible", "Unreadable response");
                co_return out;
            }
            auto const& root = json.unwrap();
            if (root.contains("tag_name")) out.version = withoutV(root["tag_name"].asString().unwrapOr(""));
            if (root.contains("assets") && root["assets"].isArray()) {
                for (auto const& asset : root["assets"]) {
                    auto name = asset.contains("name") ? asset["name"].asString().unwrapOr("") : std::string();
                    if (!name.ends_with(".geode") || !asset.contains("browser_download_url")) continue;
                    out.assetUrl = asset["browser_download_url"].asString().unwrapOr("");
                    break;
                }
            }
            if (out.version.empty() || out.assetUrl.empty()) out.error = T("Release sans fichier .geode", "Release without a .geode file");
            co_return out;
        }

        // Parametres par valeur : la coroutine survit a l'appelant.
        arc::Future<std::string> downloadTask(std::string url, asp::fs::Path target) {
            auto req = web::WebRequest();
            req.userAgent("ImpossibleLevelsGeodeMod/1.2");
            req.timeout(asp::Duration::fromSecs(180));
            auto res = co_await req.get(url);
            if (!res.ok()) {
                co_return res.code() > 0 ? fmt::format("HTTP {}", res.code())
                                         : std::string(T("Pas de connexion", "No connection"));
            }
            auto data = std::move(res).data();
            // Un .geode est un zip : une page d'erreur ne doit pas remplacer le mod.
            if (data.size() < 1024 || data[0] != 'P' || data[1] != 'K') co_return std::string(T("Fichier invalide", "Invalid file"));
            auto written = file::writeBinarySafe(target, data);
            if (!written) co_return written.unwrapErr();
            co_return std::string();
        }

        void flushWaiters() {
            if (s_waiters.empty()) return;
            // Toujours a la frame suivante : l'appelant peut etre encore dans son init.
            queueInMainThread([waiters = std::move(s_waiters)] {
                for (auto const& waiter : waiters) waiter();
            });
            s_waiters.clear();
        }

        void check(std::function<void()> done = {}, bool force = false) {
            if (done) s_waiters.push_back(std::move(done));
            if (s_state == State::Checking) return;
            bool settled = s_state != State::Idle && s_state != State::CheckFailed;
            bool installing = s_state == State::Installing || s_state == State::Installed;
            if ((settled && !force) || installing) {
                flushWaiters();
                return;
            }
            s_state = State::Checking;
            async::spawn(fetchLatest(), [](Latest latest) {
                if (!latest.error.empty()) {
                    s_state = State::CheckFailed;
                    s_error = latest.error;
                } else {
                    s_latest = latest.version;
                    s_assetUrl = latest.assetUrl;
                    auto remote = VersionInfo::parse(latest.version);
                    bool newer = remote && remote.unwrap() > Mod::get()->getVersion();
                    s_state = newer ? State::Available : State::UpToDate;
                }
                flushWaiters();
            });
        }

        void askRestart() {
            createQuickPopup(T("Mise a jour installee", "Update installed"),
                fmt::format(fmt::runtime(T("La version <cg>{}</c> est installee.\nRedemarre Geometry Dash pour l'activer.",
                    "Version <cg>{}</c> is installed.\nRestart Geometry Dash to apply it.")), s_latest),
                T("Plus tard", "Later"), T("Redemarrer", "Restart"),
                [](FLAlertLayer*, bool restart) {
                    if (restart) geode::utils::game::restart(true);
                });
        }

        void install() {
            if (s_state != State::Available && s_state != State::InstallFailed) return;
            s_state = State::Installing;
            auto* mod = Mod::get();
            // On remplace le fichier charge, meme s'il a ete renomme.
            asp::fs::Path target = mod->getPackagePath();
            if (!asp::fs::exists(target)) target = dirs::getModsDir() / (std::string(mod->getID()) + ".geode");
            async::spawn(downloadTask(s_assetUrl, target), [](std::string error) {
                if (!error.empty()) {
                    s_state = State::InstallFailed;
                    s_error = error;
                    return;
                }
                s_state = State::Installed;
                askRestart();
            });
        }

        void openInfo() {
            geode::openInfoPopup(Mod::get());
        }

        // --- Bandeau sur le menu principal

        class UpdateBanner : public CCNode {
        protected:
            CCLabelBMFont* m_title = nullptr;
            CCLabelBMFont* m_detail = nullptr;
            CCMenuItemSpriteExtra* m_install = nullptr;
            CCMenuItemSpriteExtra* m_restart = nullptr;
            State m_shown = State::Idle;

            static constexpr float kW = 304.f;
            static constexpr float kH = 46.f;

            bool init() override {
                if (!CCNode::init()) return false;
                this->setID("update-banner"_spr);
                this->setContentSize({ kW, kH });
                this->setAnchorPoint({ 0.5f, 1.f });

                auto ring = panel({ kW + 2.f, kH + 2.f }, kAccent, 255);
                ring->setPosition({ kW / 2.f, kH / 2.f });
                this->addChild(ring, -2);
                auto bg = panel({ kW, kH }, kPanel, 250);
                bg->setPosition({ kW / 2.f, kH / 2.f });
                this->addChild(bg, -1);

                if (auto icon = CCSprite::create("ill-logo.png"_spr)) {
                    limitNodeSize(icon, { 30.f, 30.f }, 1.f, 0.05f);
                    icon->setPosition({ 22.f, kH / 2.f });
                    this->addChild(icon);
                }

                m_title = label("", "bigFont.fnt", 0.34f);
                m_title->setAnchorPoint({ 0.f, 0.5f });
                m_title->setPosition({ 42.f, kH * 0.66f });
                this->addChild(m_title);
                m_detail = label("", "chatFont.fnt", 0.48f);
                m_detail->setColor(kMuted);
                m_detail->setAnchorPoint({ 0.f, 0.5f });
                m_detail->setPosition({ 42.f, kH * 0.3f });
                this->addChild(m_detail);

                auto menu = CCMenu::create();
                menu->setPosition({ 0.f, 0.f });
                menu->setContentSize({ kW, kH });
                this->addChild(menu);

                auto info = textButton(T("Infos", "Info"), { 44.f, 20.f }, kRow, [] { openInfo(); });
                info->setPosition({ kW - 104.f, kH / 2.f });
                menu->addChild(info);
                m_install = textButton(T("Installer", "Install"), { 66.f, 20.f }, kGreen, [] { install(); });
                m_install->setPosition({ kW - 44.f, kH / 2.f });
                menu->addChild(m_install);
                m_restart = textButton(T("Redemarrer", "Restart"), { 66.f, 20.f }, kAccent, [] { askRestart(); });
                m_restart->setPosition(m_install->getPosition());
                menu->addChild(m_restart);

                if (auto cross = frameSprite("GJ_deleteIcon_001.png", 14.f)) {
                    auto close = CCMenuItemExt::createSpriteExtra(cross, [this](auto*) { dismiss(); });
                    close->setPosition({ kW - 2.f, kH - 2.f });
                    menu->addChild(close);
                }

                refresh();
                this->schedule(schedule_selector(UpdateBanner::tick), 0.2f);
                return true;
            }

            void tick(float) {
                refresh();
            }

            void setTexts(std::string const& title, std::string const& detail) {
                m_title->setString(title.c_str());
                m_title->limitLabelWidth(kW - 162.f, 0.34f, 0.1f);
                m_detail->setString(detail.c_str());
                m_detail->limitLabelWidth(kW - 162.f, 0.48f, 0.1f);
            }

            void refresh() {
                if (s_state == m_shown) return;
                m_shown = s_state;
                m_install->setVisible(s_state == State::Available || s_state == State::InstallFailed);
                m_restart->setVisible(s_state == State::Installed);
                switch (s_state) {
                    case State::Installing:
                        setTexts(T("Installation...", "Installing..."),
                            fmt::format(fmt::runtime(T("Telechargement de la {}", "Downloading {}")), s_latest));
                        break;
                    case State::Installed:
                        setTexts(fmt::format(fmt::runtime(T("Version {} installee", "Version {} installed")), s_latest),
                            T("Redemarre le jeu pour l'activer", "Restart the game to apply it"));
                        break;
                    case State::InstallFailed:
                        setTexts(T("Echec de l'installation", "Install failed"), s_error);
                        break;
                    default:
                        setTexts(fmt::format(fmt::runtime(T("Mise a jour {} dispo", "Update {} available")), s_latest),
                            fmt::format(fmt::runtime(T("ILL-Integration - tu as la {}", "ILL-Integration - you have {}")), current()));
                        break;
                }
            }

        public:
            static UpdateBanner* create() {
                auto ret = new UpdateBanner();
                if (ret->init()) {
                    ret->autorelease();
                    return ret;
                }
                delete ret;
                return nullptr;
            }

            void dismiss() {
                this->unscheduleAllSelectors();
                this->stopAllActions();
                this->runAction(CCSequence::create(
                    CCEaseIn::create(CCMoveBy::create(0.2f, { 0.f, 80.f }), 2.f),
                    CCRemoveSelf::create(),
                    nullptr));
            }
        };

        void showBanner(CCNode* parent) {
            // Une fois par session : fermer le bandeau suffit a le faire taire.
            static bool s_shown = false;
            if (s_shown || s_state != State::Available) return;
            auto banner = UpdateBanner::create();
            if (!banner) return;
            s_shown = true;
            auto win = CCDirector::get()->getWinSize();
            banner->setPosition({ win.width / 2.f, win.height + 60.f });
            parent->addChild(banner, 1000);
            banner->runAction(CCEaseBackOut::create(CCMoveTo::create(0.45f, { win.width / 2.f, win.height - 6.f })));
        }

        // --- Bouton dans les reglages Geode du mod

        class UpdateSetting : public SettingV3 {
        public:
            static Result<std::shared_ptr<SettingV3>> parse(std::string key, std::string modID, matjson::Value const& json) {
                auto res = std::make_shared<UpdateSetting>();
                auto root = checkJson(json, "UpdateSetting");
                res->init(key, modID, root);
                res->parseNameAndDescription(root);
                root.checkUnknownKeys();
                return root.ok(std::static_pointer_cast<SettingV3>(res));
            }

            bool load(matjson::Value const&) override { return true; }
            bool save(matjson::Value&) const override { return true; }
            bool isDefaultValue() const override { return true; }
            void reset() override {}
            SettingNodeV3* createNode(float width) override;
        };

        class UpdateSettingNode : public SettingNodeV3 {
        protected:
            ButtonSprite* m_sprite = nullptr;
            CCMenuItemSpriteExtra* m_button = nullptr;
            State m_shown = State::Idle;
            bool m_first = true;

            bool init(std::shared_ptr<UpdateSetting> setting, float width) {
                if (!SettingNodeV3::init(setting, width)) return false;
                m_sprite = ButtonSprite::create(T("Verifier", "Check"), "goldFont.fnt", "GJ_button_01.png", 0.8f);
                m_sprite->setScale(0.55f);
                m_button = CCMenuItemSpriteExtra::create(m_sprite, this, menu_selector(UpdateSettingNode::onButton));
                this->getButtonMenu()->addChildAtPosition(m_button, Anchor::Center);
                this->getButtonMenu()->setContentWidth(120.f);

                check();
                refresh();
                this->schedule(schedule_selector(UpdateSettingNode::tick), 0.2f);
                this->updateState(nullptr);
                return true;
            }

            void tick(float) {
                refresh();
            }

            void refresh() {
                if (!m_first && s_state == m_shown) return;
                m_first = false;
                m_shown = s_state;
                std::string text;
                switch (s_state) {
                    case State::Checking: text = "..."; break;
                    case State::UpToDate: text = fmt::format(fmt::runtime(T("A jour ({})", "Up to date ({})")), current()); break;
                    case State::Available: text = fmt::format(fmt::runtime(T("Installer {}", "Install {}")), s_latest); break;
                    case State::Installing: text = T("Installation...", "Installing..."); break;
                    case State::Installed: text = T("Redemarrer", "Restart"); break;
                    case State::InstallFailed: text = T("Reessayer", "Retry"); break;
                    default: text = T("Verifier", "Check"); break;
                }
                m_sprite->setString(text.c_str());
                // L'item garde sinon la taille du sprite non reduit.
                m_button->setContentSize(m_sprite->getScaledContentSize());
                m_sprite->setPosition(m_button->getContentSize() / 2.f);
                this->getButtonMenu()->updateLayout();
            }

            void onButton(CCObject*) {
                switch (s_state) {
                    case State::Available:
                    case State::InstallFailed: install(); break;
                    case State::Installed: askRestart(); break;
                    case State::Checking:
                    case State::Installing: break;
                    default: check({}, true); break;
                }
            }

            void onCommit() override {}
            void onResetToDefault() override {}

        public:
            static UpdateSettingNode* create(std::shared_ptr<UpdateSetting> setting, float width) {
                auto ret = new UpdateSettingNode();
                if (ret->init(std::move(setting), width)) {
                    ret->autorelease();
                    return ret;
                }
                delete ret;
                return nullptr;
            }

            bool hasUncommittedChanges() const override { return false; }
            bool hasNonDefaultValue() const override { return false; }
        };

        SettingNodeV3* UpdateSetting::createNode(float width) {
            return UpdateSettingNode::create(std::static_pointer_cast<UpdateSetting>(shared_from_this()), width);
        }
    }
}

$execute {
    (void)Mod::get()->registerCustomSettingType("update-button", &ill::updater::UpdateSetting::parse);
}

class $modify(ILLUpdateMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        if (!Mod::get()->getSettingValue<bool>("update-check")) return true;
        WeakRef<MenuLayer> weak = this;
        ill::updater::check([weak] {
            if (auto self = weak.lock(); self && self->getParent()) ill::updater::showBanner(self);
        });
        return true;
    }
};
