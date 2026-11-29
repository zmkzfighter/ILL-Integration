#pragma once

namespace ill {

    // Langue de l'interface, d'apres le reglage "language" (auto : langue du
    // systeme quand elle est connue, sinon anglais).
    bool english();

    inline char const* T(char const* fr, char const* en) { return english() ? en : fr; }

}
