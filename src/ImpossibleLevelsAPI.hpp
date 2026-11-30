#pragma once

#include <Geode/Geode.hpp>
#include <matjson.hpp>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace ill {

    enum class ListCategory { All, Recent, Favorites, Progress, COUNT };

    enum class SortMode {
        Rank,
        NameAZ,
        NameZA,
        RecentFirst,
        OldestFirst,
        LengthDesc,
        RatingDesc,
        PointsDesc,
        RecordDesc,
        COUNT
    };

    enum class ClearState { Any, NeverBeaten, Beaten, COUNT };
    enum class RecordState { Any, With, Without, COUNT };
    enum class LengthRange { Any, Under30s, Under1m, Under2m, Over2m, COUNT };

    // Progression du joueur (sauvegarde du jeu), cumulable ; 0 = tous.
    inline constexpr int kProgressNotPlayed = 1;
    inline constexpr int kProgressStarted = 2;
    inline constexpr int kProgressCompleted = 4;
    inline constexpr int kProgressAll = 7;

    char const* sortModeName(SortMode mode);
    char const* clearStateName(ClearState state);
    char const* lengthRangeName(LengthRange range);
    char const* recordStateName(RecordState state);

    std::string formatPercent(double value);          // "0.75%", "43%"
    std::string formatDate(long long timestamp);      // "13/07/2026", vide si inconnue

    // Un passage valide par impossiblelevels.com, de `start` a `end` %.
    struct Record {
        std::string player;
        std::string playerLower;
        std::string videoUrl;
        double start = 0.0;
        double end = 0.0;
        double points = 0.0;
        double fps = 0.0;
        bool cbs = false;
        long long timestamp = 0;       // jour du passage, souvent inconnu
        long long addedTimestamp = 0;  // validation par la liste

        double length() const { return end - start; }
        bool fromZero() const { return start <= 0.0; }
        std::string runString() const;
    };

    struct Tag {
        int id = 0;
        std::string name;
        std::string description;
    };

    struct Tier {
        std::string name;
        int firstRank = 0;
        int lastRank = 0;
        cocos2d::ccColor3B color { 255, 255, 255 };
    };

    struct LeaderboardEntry {
        std::string name;
        std::string nameLower;
        double points = 0.0;
        int records = 0;
        int place = 0;
    };

    struct RankChange {
        int oldRank = 0;
        int newRank = 0;
        long long timestamp = 0;
    };

    struct FormerTop {
        int listId = 0;
        int levelID = 0;
        std::string name;
        long long timestamp = 0;
    };

    struct ImpossibleLevel {
        int listId = 0;                // `id` cote API, croit a chaque ajout
        int rank = 0;                  // 0 = inconnu
        int levelID = 0;               // 0 si l'API renvoie "N/A"
        std::string name = "Inconnu";
        std::string creator = "Inconnu";
        std::string nameLower;
        std::string creatorLower;
        std::string versions;          // `versionPossible`, souvent vide
        double fps = 0.0;
        double lengthSeconds = 0.0;
        double rating = 0.0;           // peut etre negative
        std::string videoUrl;
        std::string bannerUrl;         // image complete (URL absolue), vide si video ou absente
        long long publishedTimestamp = 0;  // sortie du niveau sur GD
        long long addedTimestamp = 0;      // ajout a la liste, 0 si inconnu
        bool cleared = false;
        bool visible = true;
        double points = 0.0;
        double recordPercent = 0.0;    // meilleur passage depuis 0 %
        std::string songUrl;
        std::vector<int> tags;
        std::vector<Record> records;   // du plus long au plus court

        bool hasTag(int id) const;

        static ImpossibleLevel fromJson(matjson::Value const& j);

        std::string lengthString() const;   // "1:38", vide si inconnu
        std::string addedString() const;    // "il y a 3 j", vide si inconnu ou ancien
    };

    // Partages : une cellule ou un popup garde son niveau valide meme si la
    // liste est rafraichie entre-temps.
    using LevelPtr = std::shared_ptr<ImpossibleLevel const>;
    using LevelList = std::vector<LevelPtr>;

    // Contenu d'un telechargement complet, deja decode.
    struct ListData {
        LevelList levels;
        std::vector<Tag> tags;
        std::vector<Tier> tiers;
        std::string error;
        long long timestamp = 0;
    };

    struct Filters {
        int minRank = 0;
        int maxRank = 0;
        int fps = 0;                   // 0 = tous
        ClearState clearState = ClearState::Any;
        LengthRange length = LengthRange::Any;
        bool playableOnly = false;
        int progress = 0;              // masque kProgress*
        RecordState records = RecordState::Any;
        std::vector<int> tags;         // tous exiges

        int activeCount() const;
        bool operator==(Filters const&) const = default;
    };

    class ImpossibleLevelsAPI {
    public:
        struct Result {
            bool success = false;
            bool pending = false;      // une version plus recente va suivre
            std::string error;
        };
        using Callback = std::function<void(Result const&)>;

    protected:
        LevelList m_levels;
        std::vector<Tag> m_tags;
        std::vector<Tier> m_tiers;
        std::unordered_map<int, LevelPtr> m_byGameID;
        std::unordered_map<int, LevelPtr> m_byListID;
        std::vector<LeaderboardEntry> m_leaderboard;
        long long m_leaderboardTime = 0;
        std::unordered_map<int, std::vector<RankChange>> m_history;
        std::vector<FormerTop> m_formerTops;
        std::vector<std::function<void()>> m_cacheWaiters;
        long long m_lastFetchTime = 0;
        bool m_diskTried = false;
        bool m_isFetching = false;
        std::vector<Callback> m_waiters;

        void readDiskCache();
        void download();
        void notify(Result const& result);
        void adopt(ListData&& data);
        bool isFresh() const;

    public:
        static ImpossibleLevelsAPI* get();

        // `callback` arrive sur le thread principal, une ou deux fois : le
        // cache d'abord (`pending`), puis la reponse du reseau.
        void fetchLevels(bool force, Callback callback);

        // Cache disque seulement : `callback` arrive une fois la lecture finie,
        // aucune requete reseau n'est lancee.
        void ensureCached(std::function<void()> callback);

        template <class T>
        using DataCallback = std::function<void(std::vector<T> const& data, std::string const& error)>;

        // Reponse immediate si la donnee est deja en memoire.
        void fetchLeaderboard(DataCallback<LeaderboardEntry> callback);
        void fetchRankHistory(int listId, DataCallback<RankChange> callback);
        void fetchFormerTops(DataCallback<FormerTop> callback);

        std::vector<Tag> const& tags() const { return m_tags; }
        std::vector<Tier> const& tiers() const { return m_tiers; }
        Tag const* tag(int id) const;
        Tier const* tierOf(int rank) const;
        LevelPtr byGameID(int levelID) const;
        LevelPtr byListID(int listId) const;

        struct PlayerRecord {
            LevelPtr level;
            Record const* record;      // valide tant que `level` est garde
        };
        std::vector<PlayerRecord> recordsOf(std::string const& player) const;
        std::vector<PlayerRecord> latestRecords(size_t count) const;

        LevelList filter(
            ListCategory category,
            std::string const& searchQuery,
            Filters const& filters,
            SortMode sort,
            int personalList = -1   // onglet Favoris : liste perso au lieu des favoris
        ) const;

        LevelList const& cached() const { return m_levels; }

        static void openWebsite(std::string const& path = "");
    };

}
