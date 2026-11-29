#include "ThumbnailCache.hpp"
#include <Geode/utils/async.hpp>
#include <Geode/utils/web.hpp>
#include <arc/future/Future.hpp>

using namespace geode::prelude;

namespace ill {

    namespace {
        struct Decoded {
            CCImage* image = nullptr;   // appartient au destinataire
            bool missing = false;
        };

        arc::Future<Decoded> downloadImage(std::string url) {
            Decoded out;
            auto req = web::WebRequest();
            req.userAgent("ImpossibleLevelsGeodeMod/1.1");
            req.timeout(asp::Duration::fromSecs(15));
            auto res = co_await req.get(url);

            if (!res.ok()) {
                out.missing = res.code() == 404;
                co_return out;
            }

            // GD decode le WebP nativement. Fait ici, hors du thread
            // principal : un decodage par image provoquait des saccades.
            auto data = std::move(res).data();
            auto* image = new CCImage();
            if (image->initWithImageData(data.data(), static_cast<int>(data.size()))) {
                out.image = image;
            } else {
                delete image;
            }
            co_return out;
        }
    }

    ThumbnailCache* ThumbnailCache::get() {
        static auto* s_instance = new ThumbnailCache();
        return s_instance;
    }

    void ThumbnailCache::store(int levelID, CCTexture2D* tex) {
        m_order.push_front(levelID);
        m_textures.insert_or_assign(levelID, Entry { tex, m_order.begin() });

        while (m_textures.size() > kMaxTextures) {
            m_textures.erase(m_order.back());
            m_order.pop_back();
        }
    }

    void ThumbnailCache::deliver(int levelID, CCTexture2D* tex) {
        auto it = m_waiters.find(levelID);
        if (it == m_waiters.end()) return;
        auto callbacks = std::move(it->second);
        m_waiters.erase(it);
        for (auto& cb : callbacks) {
            if (cb && tex) cb(tex);
        }
    }

    void ThumbnailCache::pump() {
        while (m_inFlight.size() < kMaxParallel && !m_queue.empty()) {
            int id = m_queue.front();
            m_queue.pop_front();
            m_queued.erase(id);
            fetch(id);
        }
    }

    void ThumbnailCache::dropQueued() {
        // Une fiche ouverte attend encore son image.
        std::deque<int> kept;
        for (int id : m_queue) {
            if (m_priority.contains(id)) {
                kept.push_back(id);
                continue;
            }
            m_waiters.erase(id);
            m_queued.erase(id);
        }
        m_queue = std::move(kept);
    }

    CCTexture2D* ThumbnailCache::request(int levelID, std::function<void(CCTexture2D*)> callback, bool priority) {
        if (levelID <= 0) return nullptr;

        if (auto it = m_textures.find(levelID); it != m_textures.end()) {
            m_order.splice(m_order.begin(), m_order, it->second.order);
            return it->second.texture;
        }
        if (m_missing.contains(levelID)) return nullptr;

        if (callback) m_waiters[levelID].push_back(std::move(callback));
        if (priority) m_priority.insert(levelID);
        if (m_inFlight.contains(levelID)) return nullptr;
        if (m_queued.contains(levelID)) {
            if (!priority) return nullptr;
            std::erase(m_queue, levelID);
        }

        if (priority) m_queue.push_front(levelID);
        else m_queue.push_back(levelID);
        m_queued.insert(levelID);
        pump();
        return nullptr;
    }

    void ThumbnailCache::fetch(int levelID) {
        m_inFlight.insert(levelID);

        auto base = Mod::get()->getSettingValue<std::string>("thumbnail-base-url");
        auto url = fmt::format("{}/thumbnail/{}/small", base, levelID);

        async::spawn(downloadImage(std::move(url)), [this, levelID](Decoded result) {
            m_inFlight.erase(levelID);
            m_priority.erase(levelID);

            CCTexture2D* tex = nullptr;
            if (result.image) {
                tex = new CCTexture2D();
                if (tex->initWithImage(result.image)) {
                    tex->autorelease();
                    store(levelID, tex);
                } else {
                    tex->release();
                    tex = nullptr;
                }
                delete result.image;
            } else if (result.missing) {
                m_missing.insert(levelID);
            }

            deliver(levelID, tex);
            pump();
        });
    }

}
