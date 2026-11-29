// _CRT_SECURE_NO_WARNINGS est defini dans CMakeLists.txt (le PCH de Geode
// est force-inclut avant ce fichier, un #define ici serait sans effet).
#include "ImpossibleLevelsAPI.hpp"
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

        struct ParsedList {
            LevelList levels;
            std::string error;
            long long timestamp = 0;
        };

        ParsedList parseList(std::string const& body) {
            ParsedList out;

            auto jsonRes = matjson::parse(body);
            if (!jsonRes) {
                out.error = "Reponse invalide (pas du JSON)";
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
                out.error = "Format de reponse inattendu";
                return out;
            }

            out.levels.reserve(arrPtr->size());
            for (auto const& entry : *arrPtr) {
                auto lvl = ImpossibleLevel::fromJson(entry);
                if (!lvl.visible) continue;
                out.levels.push_back(std::make_shared<ImpossibleLevel const>(std::move(lvl)));
            }
            if (out.levels.empty()) {
                out.error = "La liste recue est vide";
                return out;
            }

            // Rang inconnu (0) a la fin.
            std::stable_sort(out.levels.begin(), out.levels.end(), [](auto const& a, auto const& b) {
                if ((a->rank == 0) != (b->rank == 0)) return b->rank == 0;
                return a->rank < b->rank;
            });
            return out;
        }

        // La reponse fait ~1,9 Mo : lecture et parsing restent hors du thread
        // principal. Parametres par valeur, la coroutine survit a l'appelant.
        arc::Future<ParsedList> readCacheTask(asp::fs::Path path) {
            ParsedList out;
            auto body = file::readString(path);
            if (!body) {
                out.error = "Pas de cache";
                co_return out;
            }
            out = parseList(body.unwrap());
            co_return out;
        }

        arc::Future<ParsedList> downloadTask(std::string url, asp::fs::Path path) {
            ParsedList out;
            auto req = web::WebRequest();
            req.userAgent("ImpossibleLevelsGeodeMod/1.1");
            auto res = co_await req.get(url);

            if (!res.ok()) {
                out.error = res.code() > 0
                    ? fmt::format("Erreur HTTP {}", res.code())
                    : std::string("Pas de connexion au serveur");
                co_return out;
            }

            auto body = res.string().unwrapOr("");
            out = parseList(body);
            if (out.error.empty()) {
                out.timestamp = static_cast<long long>(std::time(nullptr));
                if (!file::writeStringSafe(path, body)) {
                    log::warn("[ImpossibleLevels] ecriture du cache impossible");
                }
            }
            co_return out;
        }

        asp::fs::Path cachePath() {
            return Mod::get()->getSaveDir() / "levels-cache.json";
        }
    }

    ImpossibleLevelsAPI* ImpossibleLevelsAPI::get() {
        static auto* s_instance = new ImpossibleLevelsAPI();
        return s_instance;
    }

    void ImpossibleLevelsAPI::openWebsite(std::string const& path) {
        geode::utils::web::openLinkInBrowser("https://impossiblelevels.com" + path);
    }

    ImpossibleLevel ImpossibleLevel::fromJson(matjson::Value const& j) {
        ImpossibleLevel lvl;

        lvl.listId  = static_cast<int>(tryKeysNum(j, {"id"}, 0));
        lvl.rank    = static_cast<int>(tryKeysNum(j, {"rank"}, 0));

        // `levelId` est une chaine, parfois "N/A" -> 0.
        lvl.levelID = static_cast<int>(tryKeysNum(j, {"levelId"}, 0));

        lvl.name    = tryKeysStr(j, {"name"}, "Inconnu");
        lvl.creator = tryKeysStr(j, {"uploader"}, "Inconnu");
        if (lvl.creator.empty() || lvl.creator == "N/A") lvl.creator = "Inconnu";
        lvl.nameLower    = lowered(lvl.name);
        lvl.creatorLower = lowered(lvl.creator);

        lvl.fps           = tryKeysNum(j, {"fps"}, 0.0);
        lvl.lengthSeconds = tryKeysNum(j, {"levelLength"}, 0.0);
        lvl.rating        = tryKeysNum(j, {"rating"}, 0.0);
        lvl.versions      = tryKeysStr(j, {"versionPossible"}, "");
        lvl.videoUrl      = tryKeysStr(j, {"showcaseLink"}, "");

        lvl.cleared = !tryKeysBool(j, {"uncleared"}, false);
        lvl.visible = tryKeysBool(j, {"visible"}, true);

        lvl.publishedTimestamp = parseDateToEpoch(j, {"datePublished"});
        lvl.addedTimestamp     = parseDateToEpoch(j, {"dateAdded"});

        return lvl;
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
        if (days == 0) return "aujourd'hui";
        if (days == 1) return "hier";
        return fmt::format("il y a {} j", days);
    }

    int Filters::activeCount() const {
        return (minRank > 0 || maxRank > 0 ? 1 : 0)
             + (fps > 0 ? 1 : 0)
             + (clearState != ClearState::Any ? 1 : 0)
             + (length != LengthRange::Any ? 1 : 0)
             + (playableOnly ? 1 : 0)
             + (hideCompleted ? 1 : 0);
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

    void ImpossibleLevelsAPI::readDiskCache() {
        m_diskTried = true;
        async::spawn(readCacheTask(cachePath()), [this](ParsedList list) {
            if (list.error.empty()) {
                m_levels = std::move(list.levels);
                m_lastFetchTime = Mod::get()->getSavedValue<int64_t>("cache-time", 0);
                if (isFresh()) {
                    m_isFetching = false;
                    notify({ true, false, "" });
                    return;
                }
                notify({ true, true, "" });
            }
            download();
        });
    }

    void ImpossibleLevelsAPI::download() {
        auto url = Mod::get()->getSettingValue<std::string>("api-base-url") + "/levels";
        async::spawn(downloadTask(std::move(url), cachePath()), [this](ParsedList list) {
            m_isFetching = false;
            if (!list.error.empty()) {
                log::warn("[ImpossibleLevels] echec du chargement : {}", list.error);
                notify({ false, false, list.error });
                return;
            }
            m_levels = std::move(list.levels);
            m_lastFetchTime = list.timestamp;
            Mod::get()->setSavedValue<int64_t>("cache-time", list.timestamp);
            log::info("[ImpossibleLevels] {} niveaux charges", m_levels.size());
            notify({ true, false, "" });
        });
    }

    char const* sortModeName(SortMode mode) {
        switch (mode) {
            case SortMode::NameAZ:      return "Nom A-Z";
            case SortMode::NameZA:      return "Nom Z-A";
            case SortMode::RecentFirst: return "Ajout recent";
            case SortMode::OldestFirst: return "Ajout ancien";
            case SortMode::LengthDesc:  return "Duree";
            case SortMode::RatingDesc:  return "Note";
            default:                    return "Rang";
        }
    }

    char const* clearStateName(ClearState state) {
        switch (state) {
            case ClearState::NeverBeaten: return "Jamais battu";
            case ClearState::Beaten:      return "Deja battu";
            default:                      return "Tous";
        }
    }

    char const* lengthRangeName(LengthRange range) {
        switch (range) {
            case LengthRange::Under30s: return "< 30 s";
            case LengthRange::Under1m:  return "30 s - 1 min";
            case LengthRange::Under2m:  return "1 - 2 min";
            case LengthRange::Over2m:   return "> 2 min";
            default:                    return "Toutes";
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
        SortMode sort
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
            if (!query.matches(lvl)) continue;

            // En dernier : ces tests interrogent la sauvegarde du jeu.
            if (category == ListCategory::Favorites && !user->isFavorite(lvl.listId)) continue;
            if (category == ListCategory::Progress && !user->progress(lvl.levelID).started()) continue;
            if (filters.hideCompleted && user->progress(lvl.levelID).completed) continue;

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
            default:
                break;
        }
        return out;
    }

}
