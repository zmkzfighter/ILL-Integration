#pragma once

#include <Geode/loader/EventExport.hpp>
#include <Geode/Result.hpp>
#include <string>

#define MY_MOD_ID "zmkzfighter.ill-integration"

// API pour les autres mods. Aucune dependance obligatoire : sans ILL-Integration,
// chaque fonction renvoie une erreur. A appeler depuis le thread principal.
namespace ill_integration {

    // Rang du niveau dans l'Impossible Levels List. Erreur si le niveau n'y est
    // pas, ou si la liste n'a pas encore ete lue.
    GEODE_EVENT_EXPORT(geode::Result<int>, getRank, (int levelID), (levelID));

    // Ouvre la fiche du niveau par-dessus la scene courante.
    GEODE_EVENT_EXPORT(geode::Result<>, openLevel, (int levelID), (levelID));

    // Ouvre la liste. `search` accepte un nom, un ID, "#rang" ou "@createur".
    GEODE_EVENT_EXPORT(geode::Result<>, openList, (std::string search), (search));

}

#undef MY_MOD_ID
