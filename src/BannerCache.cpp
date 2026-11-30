#include "BannerCache.hpp"
#include <Geode/utils/async.hpp>
#include <Geode/utils/web.hpp>
#include <arc/future/Future.hpp>
#include <algorithm>

using namespace geode::prelude;

namespace ill {

    namespace {
        // Proche du format d'une ligne : seule cette bande part sur le GPU,
        // une image entiere pesait jusqu'a 3 Mo en memoire.
        constexpr float kAspect = 10.f;
        constexpr int kMaxWidth = 1024;

        struct Band {
            std::vector<uint8_t> pixels;   // RGBA8888, alpha non premultiplie
            int width = 0;
            int height = 0;
            bool missing = false;
        };

        float smooth(float from, float to, float t) {
            float x = std::clamp((t - from) / (to - from), 0.f, 1.f);
            return x * x * (3.f - 2.f * x);
        }

        // Recadre le centre, reduit par moyenne de blocs et efface le bord
        // gauche, sous le rang et la vignette de la ligne.
        void toBand(CCImage* image, Band& out) {
            int w = image->getWidth();
            int h = image->getHeight();
            auto* src = image->getData();
            if (!src || w <= 0 || h <= 0) return;
            // Meme convention que CCTexture2D::initWithImage.
            int bpp = image->hasAlpha() ? 4 : 3;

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

        // Telechargement, decodage et reduction hors du thread principal.
        arc::Future<Band> downloadBand(std::string url) {
            Band out;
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
                toBand(image, out);
            }
            delete image;
            if (out.pixels.empty()) out.missing = true;
            co_return out;
        }
    }

    BannerCache* BannerCache::get() {
        static auto* s_instance = new BannerCache();
        return s_instance;
    }

    std::string BannerCache::urlFor(ImpossibleLevel const& level) {
        if (!level.bannerUrl.empty()) return level.bannerUrl;
        if (level.levelID <= 0) return "";
        auto base = Mod::get()->getSettingValue<std::string>("thumbnail-base-url");
        return fmt::format("{}/thumbnail/{}", base, level.levelID);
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
        async::spawn(downloadBand(m_urls[key]), [this, key](Band band) {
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
        });
    }

}
