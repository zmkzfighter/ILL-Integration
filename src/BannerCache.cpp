#include "BannerCache.hpp"
#include "VideoFrame.hpp"
#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>
#include <Geode/utils/web.hpp>
#include <arc/future/Future.hpp>
#include <asp/fs/fs.hpp>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <mutex>
#include <thread>

using namespace geode::prelude;

namespace ill {

    struct BannerBand {
        std::vector<uint8_t> pixels;   // RGBA8888, alpha non premultiplie
        int width = 0;
        int height = 0;
        bool missing = false;
    };

    namespace {
        // Proche du format d'une ligne : seule cette bande part sur le GPU,
        // une image entiere pesait jusqu'a 3 Mo en memoire.
        constexpr float kAspect = 10.f;
        constexpr int kMaxWidth = 1024;
        // Apres l'eventuel fondu d'ouverture de la video.
        constexpr double kFrameSeconds = 1.0;

        struct VideoFetch {
            BannerBand band;
            asp::fs::Path video;
            asp::fs::Path bandFile;
            bool decode = false;       // video sur le disque, image a extraire
        };

        float smooth(float from, float to, float t) {
            float x = std::clamp((t - from) / (to - from), 0.f, 1.f);
            return x * x * (3.f - 2.f * x);
        }

        // Recadre le centre, reduit par moyenne de blocs et efface le bord
        // gauche, sous le rang et la vignette de la ligne.
        void toBand(uint8_t const* src, int w, int h, int bpp, BannerBand& out) {
            if (!src || w <= 0 || h <= 0) return;

            int cw = w;
            int ch = std::max(1, static_cast<int>(w / kAspect));
            if (ch > h) {
                ch = h;
                cw = std::clamp(static_cast<int>(h * kAspect), 1, w);
            }
            int cx = (w - cw) / 2;
            int cy = (h - ch) / 2;
            int ow = std::min(cw, kMaxWidth);
            int oh = std::max(1, ch * ow / cw);

            out.pixels.resize(static_cast<size_t>(ow) * oh * 4);
            for (int y = 0; y < oh; y++) {
                int y0 = cy + y * ch / oh;
                int y1 = std::max(y0 + 1, cy + (y + 1) * ch / oh);
                for (int x = 0; x < ow; x++) {
                    int x0 = cx + x * cw / ow;
                    int x1 = std::max(x0 + 1, cx + (x + 1) * cw / ow);
                    uint32_t r = 0, g = 0, b = 0, n = 0;
                    for (int sy = y0; sy < y1; sy++) {
                        auto* p = src + (static_cast<size_t>(sy) * w + x0) * bpp;
                        for (int sx = x0; sx < x1; sx++, p += bpp) {
                            r += p[0];
                            g += p[1];
                            b += p[2];
                            n++;
                        }
                    }
                    auto* d = &out.pixels[(static_cast<size_t>(y) * ow + x) * 4];
                    d[0] = static_cast<uint8_t>(r / n);
                    d[1] = static_cast<uint8_t>(g / n);
                    d[2] = static_cast<uint8_t>(b / n);
                    d[3] = static_cast<uint8_t>(255.f * smooth(0.02f, 0.4f, (x + 0.5f) / ow));
                }
            }
            out.width = ow;
            out.height = oh;
        }

        std::string urlPath(std::string const& url) {
            return url.substr(0, url.find_first_of("?#"));
        }

        bool isVideoUrl(std::string const& url) {
            auto path = urlPath(url);
            std::transform(path.begin(), path.end(), path.begin(), [](unsigned char c) { return std::tolower(c); });
            return path.ends_with(".mp4") || path.ends_with(".webm") || path.ends_with(".mov") || path.ends_with(".m4v");
        }

        // Nom du fichier sur le CDN, extension gardee : Media Foundation et
        // AVFoundation choisissent le decodeur d'apres elle.
        std::string videoFileName(std::string const& url) {
            auto path = urlPath(url);
            auto name = path.substr(path.find_last_of('/') + 1);
            for (auto& c : name) {
                if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '_' && c != '.') c = '_';
            }
            if (name.size() > 120) name = name.substr(name.size() - 120);
            return name;
        }

        // Bande deja extraite : "ILLB", largeur, hauteur, pixels RGBA.
        ByteVector encodeBand(BannerBand const& band) {
            ByteVector out(12 + band.pixels.size());
            auto w = static_cast<uint32_t>(band.width);
            auto h = static_cast<uint32_t>(band.height);
            std::memcpy(out.data(), "ILLB", 4);
            std::memcpy(out.data() + 4, &w, 4);
            std::memcpy(out.data() + 8, &h, 4);
            std::memcpy(out.data() + 12, band.pixels.data(), band.pixels.size());
            return out;
        }

        bool decodeBand(ByteVector const& data, BannerBand& out) {
            if (data.size() < 12 || std::memcmp(data.data(), "ILLB", 4) != 0) return false;
            uint32_t w = 0, h = 0;
            std::memcpy(&w, data.data() + 4, 4);
            std::memcpy(&h, data.data() + 8, 4);
            if (w == 0 || h == 0 || w > 4096 || h > 4096) return false;
            if (data.size() != 12 + static_cast<size_t>(w) * h * 4) return false;
            out.pixels.assign(data.begin() + 12, data.end());
            out.width = static_cast<int>(w);
            out.height = static_cast<int>(h);
            return true;
        }

        // Telechargement, decodage et reduction hors du thread principal.
        arc::Future<BannerBand> downloadImageBand(std::string url) {
            BannerBand out;
            auto req = web::WebRequest();
            req.userAgent("ImpossibleLevelsGeodeMod/1.2");
            req.timeout(asp::Duration::fromSecs(20));
            auto res = co_await req.get(url);
            if (!res.ok()) {
                out.missing = res.code() == 404 || res.code() == 403;
                co_return out;
            }
            auto data = std::move(res).data();
            auto* image = new CCImage();
            if (image->initWithImageData(const_cast<uint8_t*>(data.data()), static_cast<int>(data.size()))) {
                // Meme convention que CCTexture2D::initWithImage.
                toBand(image->getData(), image->getWidth(), image->getHeight(), image->hasAlpha() ? 4 : 3, out);
            }
            delete image;
            if (out.pixels.empty()) out.missing = true;
            co_return out;
        }

        // Bande deja extraite d'une session precedente, sinon la video
        // entiere sur le disque pour le decodeur du systeme.
        arc::Future<VideoFetch> downloadVideo(std::string url, asp::fs::Path dir, std::string name) {
            VideoFetch out;
            out.video = dir / name;
            out.bandFile = dir / (name + ".band");
            if (auto bytes = file::readBinary(out.bandFile); bytes.isOk() && decodeBand(bytes.unwrap(), out.band)) {
                co_return out;
            }

            auto req = web::WebRequest();
            req.userAgent("ImpossibleLevelsGeodeMod/1.2");
            req.timeout(asp::Duration::fromSecs(120));
            auto res = co_await req.get(url);
            if (!res.ok()) {
                out.band.missing = res.code() == 404 || res.code() == 403;
                co_return out;
            }
            auto data = std::move(res).data();
            (void)file::createDirectoryAll(dir);
            if (file::writeBinary(out.video, data).isErr()) {
                out.band.missing = true;
                co_return out;
            }
            out.decode = true;
            co_return out;
        }

        // Une video a la fois : chaque image pleine pese plusieurs Mo.
        std::mutex s_decodeMutex;

        BannerBand videoBand(asp::fs::Path const& video, asp::fs::Path const& bandFile) {
            BannerBand band;
            {
                std::lock_guard lock(s_decodeMutex);
                VideoFrame frame;
                if (readVideoFrame(video.native(), kFrameSeconds, frame)) {
                    toBand(frame.pixels.data(), frame.width, frame.height, 4, band);
                }
            }
            (void)asp::fs::remove(video);
            if (band.pixels.empty()) band.missing = true;
            else (void)file::writeBinarySafe(bandFile, encodeBand(band));
            return band;
        }
    }

    BannerCache* BannerCache::get() {
        static auto* s_instance = new BannerCache();
        return s_instance;
    }

    void BannerCache::store(int key, CCTexture2D* tex) {
        m_order.push_front(key);
        m_textures.insert_or_assign(key, Entry { tex, m_order.begin() });
        while (m_textures.size() > kMaxTextures) {
            m_textures.erase(m_order.back());
            m_order.pop_back();
        }
    }

    void BannerCache::pump() {
        while (m_inFlight.size() < kMaxParallel && !m_queue.empty()) {
            int key = m_queue.front();
            m_queue.pop_front();
            m_queued.erase(key);
            fetch(key);
        }
    }

    void BannerCache::dropQueued() {
        for (int key : m_queue) {
            m_waiters.erase(key);
            m_queued.erase(key);
        }
        m_queue.clear();
    }

    CCTexture2D* BannerCache::request(int key, std::string const& url, std::function<void(CCTexture2D*)> callback) {
        if (url.empty()) return nullptr;

        if (auto it = m_textures.find(key); it != m_textures.end()) {
            m_order.splice(m_order.begin(), m_order, it->second.order);
            return it->second.texture;
        }
        if (m_missing.contains(key)) return nullptr;

        if (callback) m_waiters[key].push_back(std::move(callback));
        m_urls[key] = url;
        if (m_inFlight.contains(key) || m_queued.contains(key)) return nullptr;

        m_queue.push_back(key);
        m_queued.insert(key);
        pump();
        return nullptr;
    }

    void BannerCache::fetch(int key) {
        m_inFlight.insert(key);
        auto const& url = m_urls[key];
        if (!isVideoUrl(url)) {
            async::spawn(downloadImageBand(url), [this, key](BannerBand band) {
                finish(key, std::move(band));
            });
            return;
        }

        auto dir = Mod::get()->getSaveDir() / "banner-frames";
        async::spawn(downloadVideo(url, dir, videoFileName(url)), [this, key](VideoFetch fetched) {
            if (!fetched.decode) {
                finish(key, std::move(fetched.band));
                return;
            }
            // Le decodage bloque plusieurs centaines de ms : fil dedie.
            std::thread([this, key, video = fetched.video, bandFile = fetched.bandFile] {
                auto band = videoBand(video, bandFile);
                queueInMainThread([this, key, band = std::move(band)]() mutable {
                    finish(key, std::move(band));
                });
            }).detach();
        });
    }

    void BannerCache::finish(int key, BannerBand band) {
        m_inFlight.erase(key);

        CCTexture2D* tex = nullptr;
        if (!band.pixels.empty()) {
            tex = new CCTexture2D();
            CCSize size { static_cast<float>(band.width), static_cast<float>(band.height) };
            if (tex->initWithData(band.pixels.data(), kCCTexture2DPixelFormat_RGBA8888,
                                  band.width, band.height, size)) {
                tex->autorelease();
                store(key, tex);
            } else {
                tex->release();
                tex = nullptr;
            }
        } else if (band.missing) {
            m_missing.insert(key);
        }

        auto it = m_waiters.find(key);
        if (it != m_waiters.end()) {
            auto callbacks = std::move(it->second);
            m_waiters.erase(it);
            for (auto& cb : callbacks) {
                if (cb && tex) cb(tex);
            }
        }
        pump();
    }

}
