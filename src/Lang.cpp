#include "Lang.hpp"
#include <Geode/Geode.hpp>
#include <atomic>
#include <cstdlib>
#include <string_view>

#ifdef GEODE_IS_WINDOWS
#include <Windows.h>
#endif

using namespace geode::prelude;

namespace ill {

    namespace {
        bool systemIsFrench() {
#ifdef GEODE_IS_WINDOWS
            wchar_t name[LOCALE_NAME_MAX_LENGTH] {};
            if (GetUserDefaultLocaleName(name, LOCALE_NAME_MAX_LENGTH) > 1) return name[0] == L'f' && name[1] == L'r';
#endif
            for (auto* var : { "LC_ALL", "LC_MESSAGES", "LANG" }) {
                auto* value = std::getenv(var);
                if (value && *value) return std::string_view(value).starts_with("fr");
            }
            return false;
        }

        bool englishFor(std::string_view choice) {
            static bool const s_systemFrench = systemIsFrench();
            if (choice == "Francais") return false;
            if (choice == "English") return true;
            return !s_systemFrench;
        }

        // Aussi lu par le thread qui decode la liste : copie tenue a jour sur
        // le thread principal plutot qu'une lecture du reglage a chaque appel.
        std::atomic<bool> s_english { true };
    }

    bool english() {
        return s_english.load(std::memory_order_relaxed);
    }

}

$on_mod(Loaded) {
    ill::s_english = ill::englishFor(Mod::get()->getSettingValue<std::string>("language"));
    listenForSettingChanges<std::string>("language", [](std::string const& value) {
        ill::s_english = ill::englishFor(value);
    });
}
