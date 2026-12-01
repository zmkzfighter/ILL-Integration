# ILL-Integration — mod Geode

[![Build Geode Mod](https://github.com/zmkzfighter/ILL-Integration/actions/workflows/build.yml/badge.svg)](https://github.com/zmkzfighter/ILL-Integration/actions/workflows/build.yml)

Mod pour Geometry Dash (via [Geode](https://geode-sdk.org)) qui ajoute un
écran permettant de parcourir et charger directement les niveaux de
**[impossiblelevels.com](https://impossiblelevels.com/)** : l'Impossible Levels
List (ILL) et la Silent Levels List (SLL).

## Ce qui est inclus

- **Bouton dans l'écran "Rechercher un niveau"** (`LevelSearchLayer`), ajouté
  à la colonne de boutons de droite (`other-filter-menu`), dont le layout le
  place sans recouvrir les autres boutons.
- **Écran complet** avec :
  - **ILL ou SLL** : toucher le titre passe d'une liste à l'autre (choix
    gardé). Filtres et recherche repartent de zéro, chaque liste a son cache.
  - Onglets **Tous / Nouveautés / Favoris / Ma progression**.
  - **Recherche** par nom, créateur, ID, `#rang` ou `@créateur` (tous les
    créateurs d'un niveau, pas seulement celui qui l'a publié).
  - **Filtres** : rang, monde (jamais battu / déjà battu par quelqu'un),
    jouables, FPS, durée, avec / sans record, tags exigés **ou exclus**, ta progression (pas joués /
    en cours / réussis, cumulables) — avec le nombre de niveaux en direct.
  - **Paliers** de la liste : en-têtes colorés, avancement personnel par
    palier, accès direct. Le palier actif s'affiche en haut à gauche, la
    croix ou « Toute la liste » le retire. Dégradés et descriptions des
    paliers du site (bouton **i**).
  - **Communauté** : classement des joueurs (avec ta place), derniers records,
    anciens numéros 1, page de chaque joueur. Pseudos aux couleurs choisies
    sur le site et lien vers le **profil** impossiblelevels.com.
  - **Tri** en un clic, **aller à une page**, **niveau au hasard**.
  - Bandeau des trois **derniers ajouts** en haut de l'onglet "Tous".
  - Chaque ligne reprend celle du site : **bannière du niveau en fond**
    (image, ou image tirée de la vidéo, gardée sur le disque ; réglage "Image du
    niveau en fond"), créateurs, **WR et son joueur**, tags (difficulté en or,
    autres en bleu), TPS/FPS, durée et points, plus vignette, pourcentage
    personnel, **favori** et **Jouer**.
    Toucher la ligne ouvre la **fiche du niveau** : toutes les données du
    site (créateurs, WR choisi et record minimum, points et bonus, note, rang
    exact, palier, « publié en », « possible en », Top 1 à sa sortie, NoNG,
    tags par catégorie avec leurs descriptions, liens vers le site et
    GDBrowser), records détaillés (version de GD, points, rang du niveau à la
    validation) et leurs vidéos, historique du rang et de la note (type de
    changement, auteur), flèches pour passer au suivant.
  - Annonce des nouveaux niveaux depuis ta dernière visite.
  - Onglet, tri et filtres mémorisés ; position conservée au retour d'un niveau.
  - Clavier : flèches pour changer de page ou de fiche, F5 pour actualiser.
- **En jeu** (1.2), sans rien poser au milieu de l'écran :
  - Repères sur la barre de progression : record perso (PB), record mondial
    (WR), objectif du défi du jour et de la roulette.
  - Record perso battu : étoiles, compteur « PB +N% » sous le pourcentage.
    Près du record mondial, son repère pulse ; dépassé, la barre passe à l'or
    avec un court bandeau sous la barre.
  - À la mort : l'écart avec le record mondial ou le gain sur le record perso.
  - Bouton ILL (logo + rang) dans le menu pause, bandeau de rang à la fin du
    niveau.
- **Explorer** (1.2), onglet doré à côté de « Ma progression » :
  - **Défi du jour** : un niveau par jour, objectif adapté à ton record, série.
  - **Objectifs** suggérés d'après ta sauvegarde (record mondial à portée,
    tags que tu joues, etc.).
  - **Roulette** : manches de plus en plus dures sur un palier choisi.
  - **Profil** : points estimés, place estimée, tags préférés, avancement par
    palier. **Comparer** deux joueurs record par record, ou toi contre un de
    tes amis GD en un clic (ceux qui ont des records sur la liste d'abord).
  - **Listes perso** et **notes** par niveau, affichées dans l'onglet Favoris.
  - **Suivi** : ce qui a bougé sur tes favoris et tes listes depuis ta
    dernière visite.
  - **Hors ligne** : vignettes gardées sur le disque, préchargement.
- Fiche du niveau : boutons **Listes** et **Partager** (résumé prêt à coller sur
  Discord), note perso sur la vignette.
- Option (désactivée par défaut) : rang ILL à côté du nom dans les listes de
  niveaux du jeu.
- Interface en **français ou anglais** (réglage « Langue », auto par défaut).
- **Mises à jour** (1.2.3) : au menu principal, un bandeau annonce une
  nouvelle release GitHub, avec **Infos** (page du mod dans Geode) et
  **Installer**. Dans les réglages Geode du mod, le bouton « Mise à jour »
  vérifie et installe en un clic ; un redémarrage du jeu l'active. Dans la
  liste des mods Geode, la mise à jour apparaît aussi comme celles de
  l'index : bouton rond sur la ligne du mod, bouton **Update** dans sa fiche,
  et bandeau **Update All** (qui l'inclut avec les autres mods).

## Intégration aux autres mods

- **Page des niveaux** : un bouton avec le rang s'ajoute au menu
  `left-side-menu` de node-ids, après les autres mods. Réglable. Un niveau
  des deux listes montre celle affichée dans l'écran ; badge "ILL #" ou "SLL #".
- **Raccourci clavier** natif de Geode (Ctrl+I, modifiable) pour ouvrir la
  liste depuis n'importe quel menu.
- Tous les boutons, menus et fenêtres portent un ID
  `zmkzfighter.ill-integration/…`.
- **API** sans dépendance obligatoire
  ([`include/ill-integration.hpp`](include/ill-integration.hpp)) :

```cpp
#include <zmkzfighter.ill-integration/include/ill-integration.hpp>

if (auto rank = ill_integration::getRank(levelID)) {
    log::info("#{} sur l'Impossible Levels List", rank.unwrap());
}
(void)ill_integration::openLevel(levelID);
(void)ill_integration::openList("@createur");
```

## Données

- La liste vient de `{api-base-url}/levels/details` (~440 Ko compressés), avec
  repli sur `/levels`, puis `/tags`, `/tiers` et `/creators` ; la SLL ajoute
  `listType=SLL` à chaque route. Elle est
  gardée sur le disque : l'écran s'ouvre aussitôt, même hors ligne, puis
  s'actualise en arrière-plan quand le cache a expiré.
- Le JSON et les vignettes sont décodés hors du thread principal ; les
  vignettes ne se chargent que pour les lignes visibles (120 gardées en
  mémoire au plus).
- La progression vient de la sauvegarde de Geometry Dash, les favoris sont
  enregistrés par le mod. Rien n'est envoyé à un serveur.
- Si l'API change, tout le parsing est dans `ImpossibleLevel::fromJson`
  (`src/ImpossibleLevelsAPI.cpp`).

## Compilation

Prérequis : [CLI Geode](https://docs.geode-sdk.org/getting-started/) installé
et configuré (`geode sdk install`).

```bash
geode build
```

ou, si tu utilises directement CMake :

```bash
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
cmake --build . --config Release
```

Le fichier `.geode` généré peut ensuite être installé via
`geode install` ou glissé dans le dossier `mods` de Geode.

### Compilation automatique (GitHub Actions)

Le workflow [`.github/workflows/build.yml`](.github/workflows/build.yml)
compile le mod à chaque push et chaque pull request sur `main` (et à la
demande via **Actions → Build Geode Mod → Run workflow**), pour quatre
cibles : **Win64**, **MacOS**, **Android32** et **Android64**.

Le job `package` fusionne ensuite les quatre binaires en **un seul fichier
`.geode` multi-plateforme**, publié comme artefact du run
(`ILL-Integration.geode`) — téléchargeable en bas de la page du run
dans l'onglet Actions, puis installable directement.

La CI compile contre la version de Geode déclarée dans `mod.json`
(`"geode": "6.0.0"`) grâce à `sdk: given` : bumper cette valeur suffit
pour changer de SDK, la CI suit automatiquement.

### Publier une release

Pousser un tag `vX.Y.Z` déclenche, après les 4 builds, un job `release` qui
crée une **release GitHub** avec le `.geode` multi-plateforme en pièce
jointe et un changelog généré automatiquement depuis les commits/PR
depuis la release précédente.

```bash
# 1. bump la version dans mod.json, commit, push
# 2. puis :
git tag v1.0.1
git push origin v1.0.1
```

Deux garde-fous :

- **Le tag doit correspondre à `mod.json`.** Taguer `v1.0.1` alors que
  `mod.json` déclare encore `1.0.0` fait échouer le job avant de publier
  quoi que ce soit — sinon le `.geode` publié annoncerait une version
  différente de celle du tag.
- **Un tag à suffixe est publié en pre-release** (`v1.1.0-beta.1`,
  `v2.0.0-rc1`...). Dans ce cas `mod.json` doit porter le même suffixe.

La release n'est créée que si les 4 builds passent : un tag poussé sur du
code qui ne compile pas ne publie rien.

Pense à :
- Adapter `mod.json` → `id`, `developer`, `repository` avec tes propres
  infos.
- Vérifier que la version `gd` dans `mod.json` correspond à ta version de
  Geometry Dash installée.
- Ajouter tes propres sprites si tu veux remplacer les icônes
  (`GJ_challengeBtn_001.png` pour le bouton d'ouverture) par une icône
  dédiée (place-la dans `resources/` et référence-la dans `mod.json` →
  `resources`, puis charge-la via son nom de fichier au lieu du sprite
  stock).

## Points à vérifier / limites connues

- La compilation est vérifiée automatiquement par la CI (Win64, MacOS,
  Android32/64), mais le mod n'a pas été testé **en jeu** : récupère
  l'artefact `.geode` du dernier run, installe-le, et ajuste le parsing de
  l'API en suivant la section ci-dessus si la liste reste vide.
