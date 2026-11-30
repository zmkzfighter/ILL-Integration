#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <functional>
#include <vector>
#include "ImpossibleLevelsAPI.hpp"

// Tous les filtres sous forme de boutons a choix unique, avec le nombre de
// niveaux correspondants mis a jour en direct.
class FilterPopup : public geode::Popup {
public:
    using ApplyCallback = std::function<void(ill::Filters const&)>;
    using CountCallback = std::function<size_t(ill::Filters const&)>;

protected:
    struct Chip {
        cocos2d::extension::CCScale9Sprite* background;
        cocos2d::CCLabelBMFont* text;
        std::function<bool()> active;
    };

    ill::Filters m_filters;
    ApplyCallback m_apply;
    CountCallback m_count;
    geode::TextInput* m_minInput = nullptr;
    geode::TextInput* m_maxInput = nullptr;
    cocos2d::CCLabelBMFont* m_countLabel = nullptr;
    cocos2d::CCLabelBMFont* m_tagLabel = nullptr;
    std::vector<Chip> m_chips;

    bool init(ill::Filters const& filters, ApplyCallback apply, CountCallback count);
    void addTitle(char const* text, float y);
    float addChip(std::string const& text, float x, float y, std::function<bool()> active, std::function<void()> select);
    void readRanks();
    void refresh();

public:
    static FilterPopup* create(ill::Filters const& filters, ApplyCallback apply, CountCallback count);
};

// Choix de plusieurs tags ; chacun affiche son nombre de niveaux.
// Tags exiges (id) et exclus (-id) dans un seul vecteur.
class TagPopup : public geode::Popup {
protected:
    std::vector<int> m_selected;

    bool init(std::vector<int> selected, std::function<void(std::vector<int> const&)> callback);

public:
    static TagPopup* create(std::vector<int> selected, std::function<void(std::vector<int> const&)> callback);
};

// Choix direct du tri, sans faire defiler les modes un par un.
class SortPopup : public geode::Popup {
protected:
    bool init(ill::SortMode current, std::function<void(ill::SortMode)> callback);

public:
    static SortPopup* create(ill::SortMode current, std::function<void(ill::SortMode)> callback);
};

class PagePopup : public geode::Popup {
protected:
    geode::TextInput* m_input = nullptr;

    bool init(int pageCount, std::function<void(int)> callback);

public:
    static PagePopup* create(int pageCount, std::function<void(int)> callback);
};
