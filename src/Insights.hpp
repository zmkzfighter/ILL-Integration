#pragma once

#include "ImpossibleLevelsAPI.hpp"
#include "UserData.hpp"
#include <string>
#include <utility>
#include <vector>

namespace ill {

    // Points qu'apporterait un passage de `percent` % depuis 0, d'apres la
    // courbe de la liste (ecart median < 1 % avec les records publies).
    double estimatePoints(ImpossibleLevel const& level, double percent);

    int today();   // jours depuis 1970, UTC

    // Defi du jour : le meme niveau pour tous les joueurs, objectif propre a
    // chacun. Change l'etat enregistre au changement de jour.
    DailyState const& refreshDaily();
    LevelPtr dailyLevel();
    // Valide le defi si `percent` (depuis 0) l'atteint ; true la premiere fois.
    bool reportDaily(int listId, int percent);

    LevelPtr rouletteLevel();
    bool rouletteStart(int firstRank, int lastRank);   // false : aucun niveau jouable
    bool rouletteReport(int listId, int percent);      // true : cible atteinte
    void rouletteStop();

    struct Goal {
        LevelPtr level;
        std::string reason;
        cocos2d::ccColor3B color { 255, 255, 255 };
        double gain = 0.0;     // points estimes pour 5 % de plus
        double score = 0.0;
    };
    std::vector<Goal> suggestGoals(size_t count);

    struct TierProgress {
        Tier tier;
        int total = 0;
        int started = 0;
        int completed = 0;
        int best = 0;
    };

    struct Profile {
        double points = 0.0;
        int started = 0;
        int completed = 0;
        int aboveRecord = 0;   // ton meilleur depasse le record depuis 0
        int bestRank = 0;      // niveau le mieux classe ou tu as progresse
        std::vector<std::pair<int, int>> tags;   // (tag, niveaux joues), du plus joue au moins joue
        std::vector<TierProgress> tiers;
        std::vector<std::pair<LevelPtr, double>> top;   // plus gros apports en points
    };
    Profile buildProfile();

    // Place qu'occuperait ce total dans le classement (1 = premier).
    int estimatePlace(std::vector<LeaderboardEntry> const& board, double points);

    struct Change {
        LevelPtr level;
        std::string text;
        cocos2d::ccColor3B color { 255, 255, 255 };
    };
    // Ce qui a change sur les niveaux suivis (favoris et listes) depuis la
    // derniere visite. Un niveau jamais vu est enregistre sans etre signale.
    std::vector<Change> trackedChanges();
    void acknowledgeChanges();

    // Resume pret a coller sur Discord.
    std::string shareText(ImpossibleLevel const& level);

}
