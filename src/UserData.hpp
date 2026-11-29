#pragma once

#include <cstddef>
#include <string>
#include <unordered_set>

namespace ill {

    struct Progress {
        int percent = 0;
        int practice = 0;
        int attempts = 0;
        bool completed = false;

        bool started() const { return completed || percent > 0 || practice > 0 || attempts > 0; }
    };

    // Donnees propres au joueur : favoris (enregistres par le mod) et
    // progression (lue dans la sauvegarde de Geometry Dash).
    class UserData {
    protected:
        std::unordered_set<int> m_favorites;

        UserData();

    public:
        static UserData* get();

        bool isFavorite(int listId) const { return m_favorites.contains(listId); }
        bool toggleFavorite(int listId);   // renvoie le nouvel etat

        Progress progress(int levelID) const;

        // Nom cherche dans le classement, en minuscules : reglage du mod,
        // sinon compte Geometry Dash. Vide si aucun.
        std::string playerName() const;
    };

}
