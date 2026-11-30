#pragma once

#include <Geode/Geode.hpp>
#include "ImpossibleLevelsAPI.hpp"
#include <deque>
#include <functional>
#include <list>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ill {

    // Image complete du niveau (comme sur impossiblelevels.com), reduite a une
    // bande pour le fond des lignes de la liste. Cle : listId.
    class BannerCache {
    protected:
        struct Entry {
            geode::Ref<cocos2d::CCTexture2D> texture;
            std::list<int>::iterator order;
        };

        // ~0,4 Mo par bande.
        static constexpr size_t kMaxTextures = 60;
        static constexpr size_t kMaxParallel = 4;

        std::unordered_map<int, Entry> m_textures;
        std::list<int> m_order;
        std::unordered_set<int> m_inFlight;
        std::unordered_set<int> m_missing;
        std::deque<int> m_queue;
        std::unordered_set<int> m_queued;
        std::unordered_map<int, std::string> m_urls;
        std::unordered_map<int, std::vector<std::function<void(cocos2d::CCTexture2D*)>>> m_waiters;

        void store(int key, cocos2d::CCTexture2D* tex);
        void pump();
        void fetch(int key);

    public:
        static BannerCache* get();

        // Image du site, sinon vignette en jeu du niveau ; vide si aucune.
        static std::string urlFor(ImpossibleLevel const& level);

        // Meme contrat que ThumbnailCache::request.
        cocos2d::CCTexture2D* request(int key, std::string const& url, std::function<void(cocos2d::CCTexture2D*)> callback);

        void dropQueued();
    };

}
