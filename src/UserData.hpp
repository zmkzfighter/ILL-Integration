#pragma once

#include <cstddef>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ill {

    struct Progress {
        int percent = 0;
        int practice = 0;
        int attempts = 0;
        bool completed = false;

        bool started() const { return completed || percent > 0 || practice > 0 || attempts > 0; }
    };

    struct PersonalList {
        std::string name;
        std::vector<int> levels;   // listId, dans l'ordre d'ajout
    };

    // Etat d'un niveau suivi lors de la derniere visite, pour signaler ce
    // qui a change depuis.
    struct Snapshot {
        int rank = 0;
        double record = 0.0;
        int records = 0;
        bool cleared = false;
    };

    // Roulette : un niveau au hasard, il faut atteindre 1 %, puis 2 % sur le
    // suivant, etc.
    struct RouletteState {
        int firstRank = 0;     // palier joue ; lastRank == 0 : pas de partie
        int lastRank = 0;
        int round = 0;         // niveaux valides
        int listId = 0;        // niveau en cours
        int best = 0;          // meilleure partie, tous paliers confondus
        std::vector<int> played;

        bool active() const { return lastRank > 0; }
        int target() const { return round < 100 ? round + 1 : 100; }
    };

    struct DailyState {
        int day = 0;           // jours depuis 1970 (UTC)
        int listId = 0;
        int goal = 0;          // pourcentage a atteindre depuis 0
        int startBest = 0;     // record perso au tirage
        bool done = false;
        int streak = 0;
        int lastDone = 0;      // dernier jour reussi
    };

    // Donnees propres au joueur : favoris, listes, notes, suivi, roulette et
    // defi du jour (enregistres par le mod) et progression (lue dans la
    // sauvegarde de Geometry Dash).
    class UserData {
    protected:
        std::unordered_set<int> m_favorites;
        std::vector<PersonalList> m_lists;
        std::unordered_map<int, std::string> m_notes;
        std::unordered_map<int, Snapshot> m_snapshots;
        RouletteState m_roulette;
        DailyState m_daily;

        UserData();
        void loadLists();
        void loadNotes();
        void loadSnapshots();

    public:
        static UserData* get();

        bool isFavorite(int listId) const { return m_favorites.contains(listId); }
        bool toggleFavorite(int listId);   // renvoie le nouvel etat
        std::unordered_set<int> const& favorites() const { return m_favorites; }

        Progress progress(int levelID) const;

        // Nom cherche dans le classement, en minuscules : reglage du mod,
        // sinon compte Geometry Dash. Vide si aucun.
        std::string playerName() const;

        std::vector<PersonalList> const& lists() const { return m_lists; }
        bool inList(size_t index, int listId) const;
        bool toggleInList(size_t index, int listId);   // renvoie le nouvel etat
        void addList(std::string name);
        void removeList(size_t index);
        bool isTracked(int listId) const;              // favori ou dans une liste
        void saveLists();

        std::string note(int listId) const;
        void setNote(int listId, std::string text);

        Snapshot const* snapshot(int listId) const;
        void setSnapshot(int listId, Snapshot const& snapshot);
        void saveSnapshots();

        RouletteState& roulette() { return m_roulette; }
        void saveRoulette();

        DailyState& daily() { return m_daily; }
        void saveDaily();
    };

}
