// _CRT_SECURE_NO_WARNINGS est defini dans CMakeLists.txt (le PCH de Geode
// est force-inclut avant ce fichier, un #define ici serait sans effet).
#include "ImpossibleLevelsAPI.hpp"
#include "Lang.hpp"
#include "UserData.hpp"
#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>
#include <Geode/utils/web.hpp>
#include <arc/future/Future.hpp>
#include <algorithm>
#include <cctype>
#include <ctime>

using namespace geode::prelude;

namespace ill {

    namespace {
        std::string tryKeysStr(matjson::Value const& j, std::initializer_list<const char*> keys, std::string const& def = "") {
            for (auto* key : keys) {
                if (j.contains(key)) {
                    auto& v = j[key];
                    if (v.isString()) return v.asString().unwrapOr(def);
                    if (v.isNumber()) return std::to_string(v.asDouble().unwrapOr(0.0));
                    if (v.isBool())   return v.asBool().unwrapOr(false) ? "true" : "false";
                }
            }
            return def;
        }

        double tryKeysNum(matjson::Value const& j, std::initializer_list<const char*> keys, double def = 0.0) {
            for (auto* key : keys) {
                if (j.contains(key)) {
                    auto& v = j[key];
                    if (v.isNumber()) return v.asDouble().unwrapOr(def);
                    if (v.isString()) {
                        try { return std::stod(v.asString().unwrapOr("0")); } catch (...) {}
                    }
                }
            }
            return def;
        }

        bool tryKeysBool(matjson::Value const& j, std::initializer_list<const char*> keys, bool def = false) {
            for (auto* key : keys) {
                if (j.contains(key) && j[key].isBool()) return j[key].asBool().unwrapOr(def);
            }
            return def;
        }

        std::string lowered(std::string s) {
            std::transform(s.begin(), s.end(), s.begin(),
                           [](unsigned char c) { return std::tolower(c); });
            return s;
        }

        // Date ISO 8601 ou timestamp numerique -> epoch secondes.
        long long parseDateToEpoch(matjson::Value const& j, std::initializer_list<const char*> keys) {
            for (auto* key : keys) {
                if (!j.contains(key)) continue;
                auto& v = j[key];

                if (v.isNumber()) {
                    double num = v.asDouble().unwrapOr(0.0);
                    if (num > 1e12) num /= 1000.0;
                    return static_cast<long long>(num);
                }

                if (v.isString()) {
                    std::string s = v.asString().unwrapOr("");
                    if (s.size() < 10) continue;
                    struct tm tmVal{};
                    int y, mo, d, h = 0, mi = 0, se = 0;
                    if (sscanf(s.c_str(), "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &se) >= 3) {
                        tmVal.tm_year = y - 1900;
                        tmVal.tm_mon = mo - 1;
                        tmVal.tm_mday = d;
                        tmVal.tm_hour = h;
                        tmVal.tm_min = mi;
                        tmVal.tm_sec = se;
                        #if defined(_WIN32)
                        return static_cast<long long>(_mkgmtime(&tmVal));
                        #else
                        return static_cast<long long>(timegm(&tmVal));
                        #endif
                    }
                }
            }
            return 0;
        }

        ccColor3B parseColor(std::string const& hex) {
            unsigned int r = 255, g = 255, b = 255;
            sscanf(hex.c_str(), "#%02x%02x%02x", &r, &g, &b);
            return { static_cast<GLubyte>(r), static_cast<GLubyte>(g), static_cast<GLubyte>(b) };
        }

        std::vector<Tag> parseTags(matjson::Value const& array) {
            std::vector<Tag> out;
            for (auto const& entry : array) {
                Tag tag;
                tag.id          = static_cast<int>(tryKeysNum(entry, {"id"}, 0));
                tag.name        = tryKeysStr(entry, {"name"}, "");
                tag.description = tryKeysStr(entry, {"description"}, "");
                tag.inTitle     = tryKeysBool(entry, {"inTitle"}, false);
                tag.annotation  = tryKeysBool(entry, {"isAnnotation"}, false);
                tag.difficulty  = tryKeysBool(entry, {"isDifficulty"}, false);
                if (tag.id > 0 && !tag.name.empty()) out.push_back(std::move(tag));
            }
            return out;
        }

        // Les bornes de type "level" sont deja resolues en rangs par l'API.
        std::vector<Tier> parseTiers(matjson::Value const& array) {
            std::vector<Tier> out;
            for (auto const& entry : array) {
                if (!tryKeysBool(entry, {"visible"}, true)) continue;
                Tier tier;
                tier.name      = tryKeysStr(entry, {"name"}, "");
                // La SLL n'a qu'un palier sans nom, sur toute la liste.
                if (tier.name.find_first_not_of(" \t") == std::string::npos) continue;
                tier.firstRank = static_cast<int>(tryKeysNum(entry, {"startValue"}, 0));
                tier.lastRank  = static_cast<int>(tryKeysNum(entry, {"endValue"}, 0));
                tier.color     = parseColor(tryKeysStr(entry, {"color1"}, ""));
                tier.color2    = parseColor(tryKeysStr(entry, {"color2"}, ""));
                tier.textColor = parseColor(tryKeysStr(entry, {"textColor"}, ""));
                tier.gradient  = tryKeysStr(entry, {"colorType"}, "") == "gradient";
                tier.description = tryKeysStr(entry, {"description"}, "");
                if (!tier.name.empty() && tier.firstRank > 0 && tier.lastRank >= tier.firstRank) {
                    out.push_back(std::move(tier));
                }
            }
            std::sort(out.begin(), out.end(), [](auto const& a, auto const& b) { return a.firstRank < b.firstRank; });
            return out;
        }

        // Toutes les routes GET acceptent le choix de liste.
        std::string withList(std::string route, ListType type) {
            if (type != ListType::SLL) return route;
            return route + (route.find('?') == std::string::npos ? "?" : "&") + "listType=SLL";
        }

        ListData parseList(std::string const& body, ListType type) {
            ListData out;

            auto jsonRes = matjson::parse(body);
            if (!jsonRes) {
                out.error = T("Reponse invalide (pas du JSON)", "Invalid response (not JSON)");
                return out;
            }
            matjson::Value root = std::move(jsonRes).unwrap();

            matjson::Value const* arrPtr = nullptr;
            if (root.isArray()) {
                arrPtr = &root;
            } else if (root.isObject()) {
                for (auto* key : {"levels", "data", "results", "list", "items"}) {
                    if (root.contains(key) && root[key].isArray()) {
                        arrPtr = &root[key];
                        break;
                    }
                }
            }
            if (!arrPtr) {
                out.error = T("Format de reponse inattendu", "Unexpected response format");
                return out;
            }

            std::unordered_map<int, std::string> creators;
            if (root.isObject()) {
                if (root.contains("tags")  && root["tags"].isArray())  out.tags  = parseTags(root["tags"]);
                if (root.contains("tiers") && root["tiers"].isArray()) out.tiers = parseTiers(root["tiers"]);
                if (root.contains("creators") && root["creators"].isArray()) {
                    for (auto const& c : root["creators"]) {
                        auto id = static_cast<int>(tryKeysNum(c, {"id"}, 0));
                        auto name = tryKeysStr(c, {"name"}, "");
                        if (id > 0 && !name.empty()) creators.emplace(id, std::move(name));
                    }
                }
            }

            out.levels.reserve(arrPtr->size());
            for (auto const& entry : *arrPtr) {
                auto lvl = ImpossibleLevel::fromJson(entry);
                if (!lvl.visible) continue;
                lvl.list = type;
                // La recherche "@nom" trouve aussi les createurs non publieurs.
                for (int id : lvl.creatorIds) {
                    if (auto it = creators.find(id); it != creators.end()) {
                        lvl.creators.push_back(it->second);
                        lvl.creatorLower += "\n" + lowered(it->second);
                    }
                }
                out.levels.push_back(std::make_shared<ImpossibleLevel const>(std::move(lvl)));
            }
            if (out.levels.empty()) {
                out.error = T("La liste recue est vide", "The received list is empty");
                return out;
            }

            // Rang inconnu (0) a la fin.
            std::stable_sort(out.levels.begin(), out.levels.end(), [](auto const& a, auto const& b) {
                if ((a->rank == 0) != (b->rank == 0)) return b->rank == 0;
                return a->rank < b->rank;
            });
            return out;
        }

        struct Body {
            std::string text;
            std::string error;
        };

        arc::Future<Body> getBody(std::string url, uint64_t seconds) {
            Body out;
            auto req = web::WebRequest();
            req.userAgent("ImpossibleLevelsGeodeMod/1.1");
            req.acceptEncoding("gzip, deflate");
            // Sans limite, une connexion figee bloquerait la liste jusqu'au
            // redemarrage du jeu.
            req.timeout(asp::Duration::fromSecs(seconds));
            auto res = co_await req.get(url);
            if (res.ok()) {
                out.text = res.string().unwrapOr("");
            } else {
                out.error = res.code() > 0
                    ? fmt::format(fmt::runtime(T("Erreur HTTP {}", "HTTP error {}")), res.code())
                    : std::string(T("Pas de connexion au serveur", "No connection to the server"));
            }
            co_return out;
        }

        std::string arrayOrEmpty(std::string const& text) {
            auto json = matjson::parse(text);
            return json.isOk() && json.unwrap().isArray() ? text : "[]";
        }

        // Lecture et decodage (~3 Mo) restent hors du thread principal.
        // Parametres par valeur, la coroutine survit a l'appelant.
        arc::Future<ListData> readCacheTask(asp::fs::Path path, ListType type) {
            ListData out;
            auto body = file::readString(path);
            if (!body) {
                out.error = "Pas de cache";
                co_return out;
            }
            out = parseList(body.unwrap(), type);
            co_return out;
        }

        arc::Future<ListData> downloadTask(std::string base, asp::fs::Path path, ListType type) {
            ListData out;
            // La route detaillee ajoute records, tags et points a la liste ;
            // sans elle, la liste simple suffit a faire tourner le mod.
            auto levels = co_await getBody(base + withList("/levels/details?showHidden=false", type), 45);
            if (!levels.error.empty()) levels = co_await getBody(base + withList("/levels", type), 45);
            if (!levels.error.empty()) {
                out.error = levels.error;
                co_return out;
            }
            auto tags  = co_await getBody(base + withList("/tags", type), 15);
            auto tiers = co_await getBody(base + withList("/tiers", type), 15);
            auto creators = co_await getBody(base + withList("/creators?includeHidden=true", type), 20);

            std::string body = "{\"levels\":" + levels.text
                + ",\"tags\":" + arrayOrEmpty(tags.text)
                + ",\"tiers\":" + arrayOrEmpty(tiers.text)
                + ",\"creators\":" + arrayOrEmpty(creators.text) + "}";
            out = parseList(body, type);
            if (out.error.empty()) {
                out.timestamp = static_cast<long long>(std::time(nullptr));
                if (!file::writeStringSafe(path, body)) {
                    log::warn("[ImpossibleLevels] ecriture du cache impossible");
                }
            }
            co_return out;
        }

        std::string apiUrl(std::string const& route) {
            return Mod::get()->getSettingValue<std::string>("api-base-url") + route;
        }

        // Petites reponses, decodees sur le thread principal.
        template <class T>
        void fetchArray(
            std::string const& route,
            std::function<T(matjson::Value const&)> parse,
            std::function<void(std::vector<T>, std::string const&)> done
        ) {
            async::spawn(getBody(apiUrl(route), 20), [parse = std::move(parse), done = std::move(done)](Body body) {
                std::vector<T> out;
                if (!body.error.empty()) return done(std::move(out), body.error);
                auto json = matjson::parse(body.text);
                if (!json || !json.unwrap().isArray()) return done(std::move(out), ill::T("Reponse invalide", "Invalid response"));
                auto array = std::move(json).unwrap();
                for (auto const& entry : array) out.push_back(parse(entry));
                done(std::move(out), "");
            });
        }

        asp::fs::Path cachePath(ListType type) {
            return Mod::get()->getSaveDir() / (type == ListType::SLL ? "levels-cache-sll.json" : "levels-cache.json");
        }

        char const* cacheTimeKey(ListType type) {
            return type == ListType::SLL ? "cache-time-sll" : "cache-time";
        }

        int s_activeList = -1;         // -1 : pas encore lu
    }

    char const* listName(ListType type) {
        return type == ListType::SLL ? "Silent Levels List" : "Impossible Levels List";
    }

    char const* listShortName(ListType type) {
        return type == ListType::SLL ? "SLL" : "ILL";
    }

    ImpossibleLevelsAPI* ImpossibleLevelsAPI::get() {
        return get(active());
    }

    ImpossibleLevelsAPI* ImpossibleLevelsAPI::get(ListType type) {
        static auto* s_ill = new ImpossibleLevelsAPI(ListType::ILL);
        static auto* s_sll = new ImpossibleLevelsAPI(ListType::SLL);
        return type == ListType::SLL ? s_sll : s_ill;
    }

    ListType ImpossibleLevelsAPI::active() {
        if (s_activeList < 0) {
            s_activeList = Mod::get()->getSavedValue<std::string>("list-type", "ill") == "sll" ? 1 : 0;
        }
        return s_activeList == 1 ? ListType::SLL : ListType::ILL;
    }

    void ImpossibleLevelsAPI::setActive(ListType type) {
        s_activeList = type == ListType::SLL ? 1 : 0;
        Mod::get()->setSavedValue<std::string>("list-type", type == ListType::SLL ? "sll" : "ill");
    }

    LevelPtr ImpossibleLevelsAPI::findByGameID(int levelID) {
        auto first = active();
        if (auto level = get(first)->byGameID(levelID)) return level;
        return get(first == ListType::ILL ? ListType::SLL : ListType::ILL)->byGameID(levelID);
    }

    void ImpossibleLevelsAPI::ensureAllCached(std::function<void()> callback) {
        get(ListType::ILL)->ensureCached([callback = std::move(callback)] {
            get(ListType::SLL)->ensureCached(callback);
        });
    }

    std::string ImpossibleLevelsAPI::route(std::string const& path) const {
        return withList(path, m_type);
    }

    void ImpossibleLevelsAPI::openWebsite(std::string const& path) const {
        std::string prefix = m_type == ListType::SLL ? "/silent" : "";
        geode::utils::web::openLinkInBrowser("https://impossiblelevels.com" + prefix + path);
    }

    ImpossibleLevel ImpossibleLevel::fromJson(matjson::Value const& entry) {
        ImpossibleLevel lvl;
        bool detailed = entry.contains("level") && entry["level"].isObject();
        auto const& j = detailed ? entry["level"] : entry;

        lvl.listId  = static_cast<int>(tryKeysNum(j, {"id"}, 0));
        lvl.rank    = static_cast<int>(tryKeysNum(j, {"rank"}, 0));

        // `levelId` est une chaine, parfois "N/A" -> 0.
        lvl.levelID = static_cast<int>(tryKeysNum(j, {"levelId"}, 0));

        lvl.name    = tryKeysStr(j, {"name"}, T("Inconnu", "Unknown"));
        lvl.creator = tryKeysStr(j, {"uploader"}, T("Inconnu", "Unknown"));
        if (lvl.creator.empty() || lvl.creator == "N/A") lvl.creator = T("Inconnu", "Unknown");
        lvl.nameLower    = lowered(lvl.name);
        lvl.creatorLower = lowered(lvl.creator);

        lvl.fps           = tryKeysNum(j, {"fps"}, 0.0);
        lvl.lengthSeconds = tryKeysNum(j, {"levelLength"}, 0.0);
        lvl.rating        = tryKeysNum(j, {"rating"}, 0.0);
        lvl.versions      = tryKeysStr(j, {"versionPossible"}, "");
        lvl.videoUrl      = tryKeysStr(j, {"showcaseLink"}, "");

        // Comme le fond des lignes du site : l'image ou la video envoyee.
        // BannerCache tire une image des videos ; un GIF n'est pas decodable.
        auto banner = tryKeysStr(j, {"bannerUrl"}, "");
        if (!banner.empty() && !lowered(banner).ends_with(".gif")) {
            lvl.bannerUrl = banner.starts_with("http") ? banner : "https://static.impossiblelevels.com/" + banner;
        }

        lvl.cleared = !tryKeysBool(j, {"uncleared"}, false);
        lvl.visible = tryKeysBool(j, {"visible"}, true);

        lvl.publishedTimestamp = parseDateToEpoch(j, {"datePublished"});
        lvl.addedTimestamp     = parseDateToEpoch(j, {"dateAdded"});

        lvl.points  = tryKeysNum(j, {"levelPoints"}, 0.0);
        lvl.songUrl = tryKeysStr(j, {"nongUrl"}, "");
        if (!lvl.songUrl.starts_with("http")) lvl.songUrl.clear();
        lvl.songName = tryKeysStr(j, {"songName"}, "");
        lvl.noNG     = tryKeysBool(j, {"isNoNG"}, false);
        lvl.versionPublished = tryKeysStr(j, {"versionPublished"}, "");
        lvl.wrMinimum        = tryKeysNum(j, {"wrMinimum"}, 0.0);
        lvl.stableRank       = tryKeysNum(j, {"stableRank"}, 0.0);
        lvl.pointsMultiplier = tryKeysNum(j, {"pointsMultiplier"}, 1.0);
        lvl.pointsAdditive   = tryKeysNum(j, {"pointsAdditive"}, 0.0);
        lvl.customTop1       = static_cast<int>(tryKeysNum(j, {"customTop1LevelId"}, 0));
        int selectedWr       = static_cast<int>(tryKeysNum(j, {"selectedWrRecordId"}, 0));

        if (entry.contains("creatorIds") && entry["creatorIds"].isArray()) {
            for (auto const& id : entry["creatorIds"]) {
                if (id.isNumber()) lvl.creatorIds.push_back(static_cast<int>(id.asInt().unwrapOr(0)));
            }
        }

        if (entry.contains("tagIds") && entry["tagIds"].isArray()) {
            for (auto const& id : entry["tagIds"]) {
                if (id.isNumber()) lvl.tags.push_back(static_cast<int>(id.asInt().unwrapOr(0)));
            }
        }
        if (entry.contains("records") && entry["records"].isArray()) {
            for (auto const& r : entry["records"]) {
                Record record;
                record.player = tryKeysStr(r, {"player"}, "");
                if (record.player.empty()) continue;
                record.playerLower = lowered(record.player);
                record.videoUrl  = tryKeysStr(r, {"videoUrl"}, "");
                record.start     = tryKeysNum(r, {"startDistance"}, 0.0);
                record.end       = tryKeysNum(r, {"endDistance"}, 0.0);
                record.points    = tryKeysNum(r, {"points"}, 0.0);
                record.fps       = tryKeysNum(r, {"physicsRate"}, 0.0);
                record.cbs       = tryKeysBool(r, {"usedCbs"}, false);
                record.timestamp = parseDateToEpoch(r, {"dateAchieved"});
                record.addedTimestamp = parseDateToEpoch(r, {"createdAt"});
                record.id           = static_cast<int>(tryKeysNum(r, {"id"}, 0));
                record.rankSnapshot = static_cast<int>(tryKeysNum(r, {"rankSnapshot"}, 0));
                record.levelPointsSnapshot = tryKeysNum(r, {"levelPointsSnapshot"}, 0.0);
                record.profileSlug  = tryKeysStr(r, {"playerProfileSlug"}, "");
                if (double v = tryKeysNum(r, {"gameVersion"}, 0.0); v > 0.0) record.gameVersion = fmt::format("{:g}", v);
                record.selectedWr   = selectedWr > 0 && record.id == selectedWr;
                if (record.fromZero()) lvl.recordPercent = std::max(lvl.recordPercent, record.end);
                lvl.records.push_back(std::move(record));
            }
            std::stable_sort(lvl.records.begin(), lvl.records.end(), [](auto const& a, auto const& b) {
                if (a.fromZero() != b.fromZero()) return a.fromZero();
                return a.length() > b.length();
            });
            // Le WR choisi par la liste passe devant, comme sur le site.
            auto wr = std::find_if(lvl.records.begin(), lvl.records.end(), [](auto const& r) { return r.selectedWr; });
            if (wr != lvl.records.end()) {
                std::rotate(lvl.records.begin(), wr, wr + 1);
                if (lvl.records.front().fromZero()) lvl.recordPercent = lvl.records.front().end;
            }
        }

        return lvl;
    }

    bool ImpossibleLevel::hasTag(int id) const {
        return std::find(tags.begin(), tags.end(), id) != tags.end();
    }

    std::string ImpossibleLevel::creditsString() const {
        if (creators.empty()) return creator;
        std::string all;
        for (auto const& name : creators) all += (all.empty() ? "" : ", ") + name;
        if (all.size() <= 80 || creators.size() <= 2) return all;
        return fmt::format(fmt::runtime(T("{}, {} et {} autres", "{}, {} and {} more")),
                           creators[0], creators[1], creators.size() - 2);
    }

    Record const* ImpossibleLevel::siteWr() const {
        if (records.empty()) return nullptr;
        // Choisi par la liste, sinon le passage qui va le plus loin.
        if (records[0].selectedWr) return &records[0];
        auto const* wr = &records[0];
        for (auto const& record : records) {
            if (record.end > wr->end || (record.end == wr->end && record.length() > wr->length())) wr = &record;
        }
        return wr;
    }

    std::string Record::runString() const {
        if (fromZero()) return formatPercent(end);
        return fmt::format("{:g}-{:g}%", start, end);
    }

    std::string formatPercent(double value) {
        return fmt::format("{:g}%", value);
    }

    std::string formatDate(long long timestamp) {
        if (timestamp <= 0) return "";
        std::time_t t = static_cast<std::time_t>(timestamp);
        auto* tm = std::gmtime(&t);
        if (!tm) return "";
        return fmt::format("{:02d}/{:02d}/{}", tm->tm_mday, tm->tm_mon + 1, tm->tm_year + 1900);
    }

    std::string ImpossibleLevel::lengthString() const {
        if (lengthSeconds <= 0.0) return "";
        int total = static_cast<int>(lengthSeconds + 0.5);
        return fmt::format("{}:{:02d}", total / 60, total % 60);
    }

    std::string ImpossibleLevel::addedString() const {
        if (addedTimestamp <= 0) return "";
        auto days = (static_cast<long long>(std::time(nullptr)) - addedTimestamp) / 86400;
        if (days < 0 || days > 60) return "";
        if (days == 0) return T("aujourd'hui", "today");
        if (days == 1) return T("hier", "yesterday");
        return fmt::format(fmt::runtime(T("il y a {} j", "{}d ago")), days);
    }

    int Filters::activeCount() const {
        return (minRank > 0 || maxRank > 0 ? 1 : 0)
             + (fps > 0 ? 1 : 0)
             + (clearState != ClearState::Any ? 1 : 0)
             + (length != LengthRange::Any ? 1 : 0)
             + (playableOnly ? 1 : 0)
             + (progress != 0 ? 1 : 0)
             + (records != RecordState::Any ? 1 : 0)
             + (tags.empty() && excludedTags.empty() ? 0 : 1);
    }

    bool ImpossibleLevelsAPI::isFresh() const {
        auto cacheMinutes = Mod::get()->getSettingValue<int64_t>("cache-minutes");
        auto now = static_cast<long long>(std::time(nullptr));
        return !m_levels.empty() && cacheMinutes > 0 && (now - m_lastFetchTime) < cacheMinutes * 60;
    }

    void ImpossibleLevelsAPI::notify(Result const& result) {
        // Copie : un callback peut relancer fetchLevels().
        auto waiters = m_waiters;
        if (!result.pending) m_waiters.clear();
        for (auto& cb : waiters) {
            if (cb) cb(result);
        }
    }

    void ImpossibleLevelsAPI::fetchLevels(bool force, Callback callback) {
        if (!force && isFresh()) {
            callback({ true, false, "" });
            return;
        }

        if (!m_levels.empty()) callback({ true, true, "" });
        m_waiters.push_back(std::move(callback));

        if (m_isFetching) return;
        m_isFetching = true;

        if (m_levels.empty() && !m_diskTried) readDiskCache();
        else download();
    }

    void ImpossibleLevelsAPI::adopt(ListData&& data) {
        m_levels = std::move(data.levels);
        m_tags = std::move(data.tags);
        m_tiers = std::move(data.tiers);
        m_lastFetchTime = data.timestamp;

        m_byGameID.clear();
        m_byListID.clear();
        for (auto const& lvl : m_levels) {
            m_byListID.emplace(lvl->listId, lvl);
            // Doublon : le mieux classe l'emporte, la liste est triee.
            if (lvl->levelID > 0) m_byGameID.emplace(lvl->levelID, lvl);
        }
    }

    void ImpossibleLevelsAPI::ensureCached(std::function<void()> callback) {
        if (!m_levels.empty() || (m_diskTried && !m_isFetching)) return callback();
        m_cacheWaiters.push_back(std::move(callback));
        if (m_isFetching) return;
        m_isFetching = true;
        readDiskCache();
    }

    void ImpossibleLevelsAPI::readDiskCache() {
        m_diskTried = true;
        async::spawn(readCacheTask(cachePath(m_type), m_type), [this](ListData list) {
            bool loaded = list.error.empty();
            if (loaded) {
                list.timestamp = Mod::get()->getSavedValue<int64_t>(cacheTimeKey(m_type), 0);
                adopt(std::move(list));
            }

            auto cacheWaiters = std::move(m_cacheWaiters);
            m_cacheWaiters.clear();
            for (auto& cb : cacheWaiters) cb();

            if (m_waiters.empty()) {
                m_isFetching = false;
                return;
            }
            if (loaded && isFresh()) {
                m_isFetching = false;
                notify({ true, false, "" });
                return;
            }
            if (loaded) notify({ true, true, "" });
            download();
        });
    }

    void ImpossibleLevelsAPI::download() {
        async::spawn(downloadTask(apiUrl(""), cachePath(m_type), m_type), [this](ListData list) {
            m_isFetching = false;
            // Attentes posees pendant le telechargement (pas de cache disque).
            auto flushCacheWaiters = [this] {
                auto cacheWaiters = std::move(m_cacheWaiters);
                m_cacheWaiters.clear();
                for (auto& cb : cacheWaiters) cb();
            };
            if (!list.error.empty()) {
                log::warn("[ImpossibleLevels] echec du chargement : {}", list.error);
                flushCacheWaiters();
                notify({ false, false, list.error });
                return;
            }
            auto timestamp = list.timestamp;
            adopt(std::move(list));
            Mod::get()->setSavedValue<int64_t>(cacheTimeKey(m_type), timestamp);
            log::info("[ImpossibleLevels] {} niveaux charges", m_levels.size());
            flushCacheWaiters();
            notify({ true, false, "" });
        });
    }

    void ImpossibleLevelsAPI::fetchLeaderboard(DataCallback<LeaderboardEntry> callback) {
        auto now = static_cast<long long>(std::time(nullptr));
        if (!m_leaderboard.empty() && now - m_leaderboardTime < 600) return callback(m_leaderboard, "");

        fetchArray<LeaderboardEntry>(route("/records/leaderboard?includeRecords=false"),
            [](matjson::Value const& j) {
                LeaderboardEntry entry;
                entry.name      = tryKeysStr(j, {"playerName"}, T("Inconnu", "Unknown"));
                entry.nameLower = lowered(entry.name);
                entry.points    = tryKeysNum(j, {"totalPoints"}, 0.0);
                entry.records   = static_cast<int>(tryKeysNum(j, {"recordCount"}, 0));
                entry.profileSlug = tryKeysStr(j, {"profileSlug"}, "");
                return entry;
            },
            [this, now, callback](std::vector<LeaderboardEntry> data, std::string const& error) {
                if (!error.empty()) return callback(m_leaderboard, m_leaderboard.empty() ? error : "");
                std::stable_sort(data.begin(), data.end(), [](auto const& a, auto const& b) { return a.points > b.points; });
                for (size_t i = 0; i < data.size(); i++) data[i].place = static_cast<int>(i) + 1;
                m_leaderboard = std::move(data);
                m_leaderboardTime = now;
                callback(m_leaderboard, "");
            });
    }

    void ImpossibleLevelsAPI::fetchRankHistory(int listId, DataCallback<RankChange> callback) {
        if (auto it = m_history.find(listId); it != m_history.end()) return callback(it->second, "");

        fetchArray<RankChange>(route(fmt::format("/levels/{}/rank-history?limit=50", listId)),
            [](matjson::Value const& j) {
                RankChange change;
                change.oldRank   = static_cast<int>(tryKeysNum(j, {"oldRank"}, 0));
                change.newRank   = static_cast<int>(tryKeysNum(j, {"newRank"}, 0));
                change.timestamp = parseDateToEpoch(j, {"changedAt"});
                change.oldRating = tryKeysNum(j, {"oldRating"}, 0.0);
                change.newRating = tryKeysNum(j, {"newRating"}, 0.0);
                change.source    = tryKeysStr(j, {"source"}, "");
                change.movedBy   = tryKeysStr(j, {"movedByName"}, "");
                change.movedByRole = tryKeysStr(j, {"movedByRole"}, "");
                // Masque cote site : jamais affiche.
                if (tryKeysBool(j, {"hidden"}, false)) change.oldRank = change.newRank = -1;
                return change;
            },
            [this, listId, callback](std::vector<RankChange> data, std::string const& error) {
                if (!error.empty()) return callback({}, error);
                std::erase_if(data, [](auto const& change) {
                    return change.oldRank < 0
                        || (change.oldRank == change.newRank && change.oldRating == change.newRating);
                });
                std::stable_sort(data.begin(), data.end(), [](auto const& a, auto const& b) { return a.timestamp > b.timestamp; });
                auto& stored = m_history[listId] = std::move(data);
                callback(stored, "");
            });
    }

    void ImpossibleLevelsAPI::fetchFormerTops(DataCallback<FormerTop> callback) {
        if (!m_formerTops.empty()) return callback(m_formerTops, "");

        fetchArray<FormerTop>(route("/levels/historical-top1"),
            [](matjson::Value const& j) {
                FormerTop top;
                top.listId    = static_cast<int>(tryKeysNum(j, {"database_id"}, 0));
                top.levelID   = static_cast<int>(tryKeysNum(j, {"level_id"}, 0));
                top.name      = tryKeysStr(j, {"level_name"}, T("Inconnu", "Unknown"));
                top.timestamp = parseDateToEpoch(j, {"date_active"});
                return top;
            },
            [this, callback](std::vector<FormerTop> data, std::string const& error) {
                if (!error.empty()) return callback({}, error);
                std::stable_sort(data.begin(), data.end(), [](auto const& a, auto const& b) { return a.timestamp > b.timestamp; });
                m_formerTops = std::move(data);
                callback(m_formerTops, "");
            });
    }

    void ImpossibleLevelsAPI::fetchNameStyles(std::function<void()> callback) {
        if (m_stylesState == 2) return callback();
        m_styleWaiters.push_back(std::move(callback));
        if (m_stylesState == 1) return;
        m_stylesState = 1;

        using Style = std::pair<std::string, std::vector<cocos2d::ccColor3B>>;
        fetchArray<Style>("/ProfileStyles",
            [](matjson::Value const& j) {
                Style out { tryKeysStr(j, {"profileSlug"}, ""), {} };
                if (!j.contains("style") || !j["style"].isObject()) return out;
                auto const& style = j["style"];
                auto kind = tryKeysStr(style, {"nameStyle"}, "");
                if (kind == "color") {
                    out.second.push_back(parseColor(tryKeysStr(style, {"nameColor"}, "")));
                } else if (kind == "gradient" && style.contains("nameGradient") && style["nameGradient"].isArray()) {
                    for (auto const& c : style["nameGradient"]) {
                        if (c.isString()) out.second.push_back(parseColor(c.asString().unwrapOr("")));
                    }
                } else if (kind == "rainbow") {
                    out.second = { { 255, 70, 70 }, { 255, 170, 40 }, { 250, 235, 60 }, { 80, 220, 100 }, { 60, 170, 255 }, { 170, 90, 255 } };
                }
                return out;
            },
            [this](std::vector<Style> data, std::string const&) {
                for (auto& [slug, colors] : data) {
                    if (!slug.empty() && !colors.empty()) m_nameStyles[slug] = std::move(colors);
                }
                m_stylesState = 2;
                auto waiters = std::move(m_styleWaiters);
                m_styleWaiters.clear();
                for (auto& cb : waiters) {
                    if (cb) cb();
                }
            });
    }

    std::vector<cocos2d::ccColor3B> ImpossibleLevelsAPI::nameColors(std::string const& profileSlug) const {
        auto it = m_nameStyles.find(profileSlug);
        if (it == m_nameStyles.end()) return {};
        return it->second;
    }

    std::string ImpossibleLevelsAPI::profileSlug(std::string const& player) const {
        auto lower = lowered(player);
        for (auto const& entry : m_leaderboard) {
            if (entry.nameLower == lower && !entry.profileSlug.empty()) return entry.profileSlug;
        }
        for (auto const& level : m_levels) {
            for (auto const& record : level->records) {
                if (record.playerLower == lower && !record.profileSlug.empty()) return record.profileSlug;
            }
        }
        return "";
    }

    FormerTop ImpossibleLevelsAPI::topThen(ImpossibleLevel const& level) const {
        if (level.customTop1 > 0) {
            if (auto top = byListID(level.customTop1)) return { top->listId, top->levelID, top->name, 0 };
            return {};
        }
        if (level.publishedTimestamp <= 0) return {};
        // m_formerTops va du plus recent au plus ancien.
        for (auto const& top : m_formerTops) {
            if (top.timestamp <= level.publishedTimestamp && top.listId != level.listId) return top;
        }
        return {};
    }

    std::string ImpossibleLevelsAPI::titleTags(ImpossibleLevel const& level) const {
        std::string out;
        for (int id : level.tags) {
            if (auto* t = tag(id); t && t->inTitle) out += " [" + t->name + "]";
        }
        return out;
    }

    char const* ImpossibleLevelsAPI::fpsUnit(ImpossibleLevel const& level) const {
        // Le site parle de TPS pour les niveaux 2.2 (physique a pas fixe).
        for (int id : level.tags) {
            if (auto* t = tag(id); t && t->name == "2.2") return "TPS";
        }
        return "FPS";
    }

    Tag const* ImpossibleLevelsAPI::tag(int id) const {
        for (auto const& tag : m_tags) if (tag.id == id) return &tag;
        return nullptr;
    }

    Tier const* ImpossibleLevelsAPI::tierOf(int rank) const {
        for (auto const& tier : m_tiers) {
            if (rank >= tier.firstRank && rank <= tier.lastRank) return &tier;
        }
        return nullptr;
    }

    LevelPtr ImpossibleLevelsAPI::byGameID(int levelID) const {
        auto it = m_byGameID.find(levelID);
        return it != m_byGameID.end() ? it->second : nullptr;
    }

    LevelPtr ImpossibleLevelsAPI::byListID(int listId) const {
        auto it = m_byListID.find(listId);
        return it != m_byListID.end() ? it->second : nullptr;
    }

    std::vector<ImpossibleLevelsAPI::PlayerRecord> ImpossibleLevelsAPI::recordsOf(std::string const& player) const {
        auto wanted = lowered(player);
        std::vector<PlayerRecord> out;
        for (auto const& lvl : m_levels) {
            for (auto const& record : lvl->records) {
                if (record.playerLower == wanted) out.push_back({ lvl, &record });
            }
        }
        std::stable_sort(out.begin(), out.end(), [](auto const& a, auto const& b) { return a.record->points > b.record->points; });
        return out;
    }

    std::vector<ImpossibleLevelsAPI::PlayerRecord> ImpossibleLevelsAPI::latestRecords(size_t count) const {
        std::vector<PlayerRecord> out;
        for (auto const& lvl : m_levels) {
            for (auto const& record : lvl->records) out.push_back({ lvl, &record });
        }
        std::stable_sort(out.begin(), out.end(), [](auto const& a, auto const& b) {
            return a.record->addedTimestamp > b.record->addedTimestamp;
        });
        if (out.size() > count) out.resize(count);
        return out;
    }

    char const* sortModeName(SortMode mode) {
        switch (mode) {
            case SortMode::NameAZ:      return T("Nom A-Z", "Name A-Z");
            case SortMode::NameZA:      return T("Nom Z-A", "Name Z-A");
            case SortMode::RecentFirst: return T("Ajout recent", "Newest");
            case SortMode::OldestFirst: return T("Ajout ancien", "Oldest");
            case SortMode::LengthDesc:  return T("Duree", "Length");
            case SortMode::RatingDesc:  return T("Note", "Rating");
            case SortMode::PointsDesc:  return "Points";
            case SortMode::RecordDesc:  return "Record";
            default:                    return T("Rang", "Rank");
        }
    }

    char const* clearStateName(ClearState state) {
        switch (state) {
            case ClearState::NeverBeaten: return T("Jamais battu", "Never beaten");
            case ClearState::Beaten:      return T("Deja battu", "Beaten");
            default:                      return T("Tous", "All");
        }
    }

    char const* recordStateName(RecordState state) {
        switch (state) {
            case RecordState::With:    return T("Avec record", "With record");
            case RecordState::Without: return T("Sans record", "No record");
            default:                   return T("Tous", "All");
        }
    }

    char const* lengthRangeName(LengthRange range) {
        switch (range) {
            case LengthRange::Under30s: return "< 30 s";
            case LengthRange::Under1m:  return "30 s - 1 min";
            case LengthRange::Under2m:  return "1 - 2 min";
            case LengthRange::Over2m:   return "> 2 min";
            default:                    return T("Toutes", "All");
        }
    }

    namespace {
        // "#12" -> rang exact ; "@nom" -> createur ; nombre -> rang, ID ou
        // nom ; sinon chaque mot doit se trouver dans le nom ou le createur.
        struct SearchQuery {
            std::vector<std::string> words;
            std::string creator;
            int exactRank = 0;
            int number = 0;

            explicit SearchQuery(std::string const& raw) {
                auto text = lowered(raw);
                auto first = text.find_first_not_of(' ');
                if (first == std::string::npos) return;
                text = text.substr(first, text.find_last_not_of(' ') - first + 1);

                auto toNumber = [](std::string const& s) {
                    if (s.empty() || s.size() > 9) return 0;
                    if (!std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c); })) return 0;
                    return std::stoi(s);
                };

                if (text[0] == '#' && toNumber(text.substr(1)) > 0) {
                    exactRank = toNumber(text.substr(1));
                    return;
                }
                if (text[0] == '@' && text.size() > 1) {
                    creator = text.substr(1);
                    return;
                }
                number = toNumber(text);

                size_t pos = 0;
                while (pos < text.size()) {
                    auto end = text.find(' ', pos);
                    if (end == std::string::npos) end = text.size();
                    if (end > pos) words.push_back(text.substr(pos, end - pos));
                    pos = end + 1;
                }
            }

            bool matches(ImpossibleLevel const& lvl) const {
                if (exactRank > 0) return lvl.rank == exactRank;
                if (!creator.empty()) return lvl.creatorLower.find(creator) != std::string::npos;
                if (number > 0 && (lvl.levelID == number || lvl.rank == number)) return true;
                for (auto const& word : words) {
                    if (lvl.nameLower.find(word) == std::string::npos
                        && lvl.creatorLower.find(word) == std::string::npos) return false;
                }
                return true;
            }
        };

        bool matchesLength(LengthRange range, double seconds) {
            if (range == LengthRange::Any) return true;
            if (seconds <= 0.0) return false;
            switch (range) {
                case LengthRange::Under30s: return seconds < 30.0;
                case LengthRange::Under1m:  return seconds >= 30.0 && seconds < 60.0;
                case LengthRange::Under2m:  return seconds >= 60.0 && seconds < 120.0;
                default:                    return seconds >= 120.0;
            }
        }

        bool addedAfter(LevelPtr const& a, LevelPtr const& b) {
            if (a->addedTimestamp != b->addedTimestamp) return a->addedTimestamp > b->addedTimestamp;
            return a->listId > b->listId;
        }
    }

    LevelList ImpossibleLevelsAPI::filter(
        ListCategory category,
        std::string const& searchQuery,
        Filters const& filters,
        SortMode sort,
        int personalList
    ) const {
        auto* user = UserData::get();
        SearchQuery query(searchQuery);

        LevelList recent;
        if (category == ListCategory::Recent) {
            auto wanted = std::max<int64_t>(1, Mod::get()->getSettingValue<int64_t>("recent-count"));
            auto count = std::min(static_cast<size_t>(wanted), m_levels.size());
            recent = m_levels;
            std::partial_sort(recent.begin(), recent.begin() + count, recent.end(), addedAfter);
            recent.resize(count);
            if (sort == SortMode::Rank) {
                std::sort(recent.begin(), recent.end(), [](auto const& a, auto const& b) { return a->rank < b->rank; });
            }
        }

        LevelList out;
        for (auto const& ptr : category == ListCategory::Recent ? recent : m_levels) {
            auto const& lvl = *ptr;

            if (filters.minRank > 0 && lvl.rank > 0 && lvl.rank < filters.minRank) continue;
            if (filters.maxRank > 0 && (lvl.rank == 0 || lvl.rank > filters.maxRank)) continue;
            if (filters.fps > 0 && static_cast<int>(lvl.fps + 0.5) != filters.fps) continue;
            if (filters.clearState == ClearState::NeverBeaten && lvl.cleared) continue;
            if (filters.clearState == ClearState::Beaten && !lvl.cleared) continue;
            if (!matchesLength(filters.length, lvl.lengthSeconds)) continue;
            if (filters.playableOnly && lvl.levelID <= 0) continue;
            if (filters.records == RecordState::With && lvl.records.empty()) continue;
            if (filters.records == RecordState::Without && !lvl.records.empty()) continue;
            if (!std::all_of(filters.tags.begin(), filters.tags.end(), [&](int id) { return lvl.hasTag(id); })) continue;
            if (std::any_of(filters.excludedTags.begin(), filters.excludedTags.end(), [&](int id) { return lvl.hasTag(id); })) continue;
            if (!query.matches(lvl)) continue;

            // En dernier : ces tests interrogent la sauvegarde du jeu.
            if (category == ListCategory::Favorites) {
                bool kept = personalList >= 0
                    ? user->inList(static_cast<size_t>(personalList), lvl.listId)
                    : user->isFavorite(lvl.listId);
                if (!kept) continue;
            }
            if (category == ListCategory::Progress && !user->progress(lvl.levelID).started()) continue;
            if (filters.progress != 0) {
                auto mine = user->progress(lvl.levelID);
                int bit = mine.completed ? kProgressCompleted
                    : mine.started() ? kProgressStarted : kProgressNotPlayed;
                if ((filters.progress & bit) == 0) continue;
            }

            out.push_back(ptr);
        }

        // Tri stable : a valeur egale, l'ordre du classement est conserve.
        auto by = [&out](auto&& less) { std::stable_sort(out.begin(), out.end(), less); };
        switch (sort) {
            case SortMode::NameAZ:
                by([](auto const& a, auto const& b) { return a->nameLower < b->nameLower; });
                break;
            case SortMode::NameZA:
                by([](auto const& a, auto const& b) { return a->nameLower > b->nameLower; });
                break;
            case SortMode::RecentFirst:
                by(addedAfter);
                break;
            case SortMode::OldestFirst:
                by([](auto const& a, auto const& b) { return addedAfter(b, a); });
                break;
            case SortMode::LengthDesc:
                by([](auto const& a, auto const& b) { return a->lengthSeconds > b->lengthSeconds; });
                break;
            case SortMode::RatingDesc:
                by([](auto const& a, auto const& b) { return a->rating > b->rating; });
                break;
            case SortMode::PointsDesc:
                by([](auto const& a, auto const& b) { return a->points > b->points; });
                break;
            case SortMode::RecordDesc:
                by([](auto const& a, auto const& b) { return a->recordPercent > b->recordPercent; });
                break;
            default:
                break;
        }
        return out;
    }

}
