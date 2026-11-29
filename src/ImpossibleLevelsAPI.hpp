#pragma once

#include <Geode/Geode.hpp>
#include <matjson.hpp>
#include <functional>
#include <memory>
#include <string>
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
        COUNT
    };

    enum class ClearState { Any, NeverBeaten, Beaten, COUNT };
    enum class LengthRange { Any, Under30s, Under1m, Under2m, Over2m, COUNT };

    char const* sortModeName(SortMode mode);
    char const* clearStateName(ClearState state);
    char const* lengthRangeName(LengthRange range);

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
        long long publishedTimestamp = 0;  // sortie du niveau sur GD
        long long addedTimestamp = 0;      // ajout a la liste, 0 si inconnu
        bool cleared = false;
        bool visible = true;

        static ImpossibleLevel fromJson(matjson::Value const& j);

        std::string lengthString() const;   // "1:38", vide si inconnu
        std::string addedString() const;    // "il y a 3 j", vide si inconnu ou ancien
    };

    // Partages : une cellule ou un popup garde son niveau valide meme si la
    // liste est rafraichie entre-temps.
    using LevelPtr = std::shared_ptr<ImpossibleLevel const>;
    using LevelList = std::vector<LevelPtr>;

    struct Filters {
        int minRank = 0;
        int maxRank = 0;
        int fps = 0;                   // 0 = tous
        ClearState clearState = ClearState::Any;
        LengthRange length = LengthRange::Any;
        bool playableOnly = false;
        bool hideCompleted = false;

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
        long long m_lastFetchTime = 0;
        bool m_diskTried = false;
        bool m_isFetching = false;
        std::vector<Callback> m_waiters;

        void readDiskCache();
        void download();
        void notify(Result const& result);
        bool isFresh() const;

    public:
        static ImpossibleLevelsAPI* get();

        // `callback` arrive sur le thread principal, une ou deux fois : le
        // cache d'abord (`pending`), puis la reponse du reseau.
        void fetchLevels(bool force, Callback callback);

        LevelList filter(
            ListCategory category,
            std::string const& searchQuery,
            Filters const& filters,
            SortMode sort
        ) const;

        LevelList const& cached() const { return m_levels; }

        static void openWebsite(std::string const& path = "");
    };

}
