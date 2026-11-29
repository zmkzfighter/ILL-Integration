#pragma once

#include <Geode/Geode.hpp>
#include <deque>
#include <functional>
#include <list>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ill {

    // Vignettes de niveaux, servies par la meme API que le mod
    // "Level Thumbnails" (cdc.level_thumbnails). Ce mod n'est pas declare
    // comme une API Geode : on appelle le meme point d'acces public, dont
    // l'URL reste configurable.
    class ThumbnailCache {
    protected:
        struct Entry {
            geode::Ref<cocos2d::CCTexture2D> texture;
            std::list<int>::iterator order;
        };

        // Une texture decodee occupe ~0,9 Mo : sans plafond, parcourir toute
        // la liste gardait pres de 2 Go en memoire.
        static constexpr size_t kMaxTextures = 120;
        static constexpr size_t kMaxParallel = 6;

        std::unordered_map<int, Entry> m_textures;
        std::list<int> m_order;            // utilise le plus recemment en tete
        std::unordered_set<int> m_inFlight;
        std::unordered_set<int> m_missing; // 404 : inutile de redemander
        std::deque<int> m_queue;
        std::unordered_set<int> m_queued;
        std::unordered_set<int> m_priority;
        std::unordered_map<int, std::vector<std::function<void(cocos2d::CCTexture2D*)>>> m_waiters;

        void store(int levelID, cocos2d::CCTexture2D* tex);
        void deliver(int levelID, cocos2d::CCTexture2D* tex);
        void pump();
        void fetch(int levelID);

    public:
        static ThumbnailCache* get();

        // Renvoie la texture si elle est en cache. Sinon renvoie nullptr et
        // appelle `callback` plus tard sur le thread principal, au plus une
        // fois, et jamais en cas d'echec.
        cocos2d::CCTexture2D* request(int levelID, std::function<void(cocos2d::CCTexture2D*)> callback, bool priority = false);

        // Abandonne les demandes pas encore parties (changement de page).
        void dropQueued();
    };

}
