#include "ThumbnailCache.hpp"
#include <Geode/utils/async.hpp>
#include <Geode/utils/web.hpp>
#include <arc/future/Future.hpp>
#include <asp/fs/fs.hpp>

using namespace geode::prelude;

namespace ill {

    namespace {
        struct Decoded {
            CCImage* image = nullptr;   // appartient au destinataire
            bool missing = false;
        };

        asp::fs::Path diskDir() {
            return Mod::get()->getSaveDir() / "thumbnails";
        }

        asp::fs::Path diskPath(int levelID) {
            return diskDir() / fmt::format("{}.img", levelID);
        }

        bool diskEnabled() {
            return Mod::get()->getSettingValue<bool>("thumbnail-disk-cache");
        }

        CCImage* decode(ByteVector const& data) {
            auto* image = new CCImage();
            if (image->initWithImageData(const_cast<uint8_t*>(data.data()), static_cast<int>(data.size()))) return image;
            delete image;
            return nullptr;
        }

        // Tout se passe hors du thread principal : lecture, telechargement,
        // ecriture et decodage.
        arc::Future<Decoded> downloadImage(std::string url, asp::fs::Path path, bool disk) {
            Decoded out;
            if (disk) {
                if (auto bytes = file::readBinary(path); bytes.isOk()) {
                    out.image = decode(bytes.unwrap());
                    if (out.image) co_return out;
                }
            }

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
            out.image = decode(data);
            if (out.image && disk) {
                (void)file::createDirectoryAll(diskDir());
                (void)file::writeBinarySafe(path, data);
            }
            co_return out;
        }

        // true si la vignette est sur le disque a la fin.
        arc::Future<bool> saveToDisk(std::string url, asp::fs::Path path) {
            if (asp::fs::exists(path)) co_return true;
            auto req = web::WebRequest();
            req.userAgent("ImpossibleLevelsGeodeMod/1.2");
            req.timeout(asp::Duration::fromSecs(15));
            auto res = co_await req.get(url);
            if (!res.ok()) co_return false;
            auto data = std::move(res).data();
            // Une page d'erreur servie en 200 resterait en cache pour de bon.
            auto* image = decode(data);
            if (!image) co_return false;
            delete image;
            (void)file::createDirectoryAll(diskDir());
            co_return file::writeBinarySafe(path, data).isOk();
        }

        arc::Future<size_t> removeAll(asp::fs::Path dir) {
            size_t removed = 0;
            if (auto files = file::readDirectory(dir); files.isOk()) {
                for (auto const& path : files.unwrap()) {
                    if (asp::fs::remove(path).isOk()) removed++;
                }
            }
            co_return removed;
        }

        struct Usage {
            size_t files = 0;
            uint64_t bytes = 0;
        };

        arc::Future<Usage> measure(asp::fs::Path dir) {
            Usage out;
            if (auto files = file::readDirectory(dir); files.isOk()) {
                for (auto const& path : files.unwrap()) {
                    out.files++;
                    out.bytes += asp::fs::fileSize(path).unwrapOr(0);
                }
            }
            co_return out;
        }

        struct Prefetch {
            std::vector<int> ids;
            size_t next = 0;
            size_t done = 0;
            size_t running = 0;
            std::string base;
            std::function<void(size_t, size_t)> progress;
        };

        void pumpPrefetch(std::shared_ptr<Prefetch> job) {
            while (job->running < 3 && job->next < job->ids.size()) {
                int id = job->ids[job->next++];
                job->running++;
                auto url = fmt::format("{}/thumbnail/{}/small", job->base, id);
                async::spawn(saveToDisk(std::move(url), diskPath(id)), [job](bool) {
                    job->running--;
                    job->done++;
                    if (job->progress) job->progress(job->done, job->ids.size());
                    pumpPrefetch(job);
                });
            }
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

        async::spawn(downloadImage(std::move(url), diskPath(levelID), diskEnabled()), [this, levelID](Decoded result) {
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

    void ThumbnailCache::prefetch(std::vector<int> levelIDs, std::function<void(size_t, size_t)> progress) {
        std::erase_if(levelIDs, [](int id) { return id <= 0; });
        auto job = std::make_shared<Prefetch>();
        job->ids = std::move(levelIDs);
        job->base = Mod::get()->getSettingValue<std::string>("thumbnail-base-url");
        job->progress = std::move(progress);
        if (job->ids.empty()) {
            if (job->progress) job->progress(0, 0);
            return;
        }
        pumpPrefetch(job);
    }

    void ThumbnailCache::clearDisk(std::function<void()> done) {
        async::spawn(removeAll(diskDir()), [done = std::move(done)](size_t) {
            if (done) done();
        });
    }

    void ThumbnailCache::diskUsage(std::function<void(size_t, uint64_t)> callback) {
        async::spawn(measure(diskDir()), [callback = std::move(callback)](Usage usage) {
            if (callback) callback(usage.files, usage.bytes);
        });
    }

}
