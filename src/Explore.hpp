#pragma once

#include <functional>
#include "LevelDetailsPopup.hpp"

// Fenetres de l'Explorer : defi du jour, objectifs, roulette, profil,
// comparaison, listes perso, suivi et hors-ligne.
namespace ill::explore {

    struct Context {
        LevelDetailsPopup::Callbacks callbacks;
        // Affiche une liste perso dans l'ecran principal (-1 : favoris).
        // Absent hors de l'ecran de la liste.
        std::function<void(int)> showList;
        // Appele a la fermeture du hub et des listes : listes, defi ou suivi
        // ont pu changer.
        std::function<void()> changed;
        // Une liste perso a ete supprimee : les index suivants reculent.
        std::function<void(size_t)> listRemoved;
    };

    void openHub(Context const& ctx);
    void openDaily(Context const& ctx);
    void openGoals(Context const& ctx);
    void openRoulette(Context const& ctx);
    void openWhatsNew(Context const& ctx);
    void openLists(Context const& ctx);
    void openProfile(Context const& ctx);
    void openCompare(Context const& ctx);
    void openOffline();

    // Listes perso et note d'un niveau. `changed` est appele a la fermeture.
    void openListsFor(LevelPtr const& level, std::function<void()> changed);

}
