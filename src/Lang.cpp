#include "Lang.hpp"
#include <Geode/Geode.hpp>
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
    }

    bool english() {
        static bool const s_systemFrench = systemIsFrench();
        auto choice = Mod::get()->getSettingValue<std::string>("language");
        if (choice == "Francais") return false;
        if (choice == "English") return true;
        return !s_systemFrench;
    }

}
