#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ill {

    struct VideoFrame {
        std::vector<uint8_t> pixels;   // RGBA8888, ligne du haut en premier
        int width = 0;
        int height = 0;
    };

#ifdef _WIN32
    using VideoPath = std::wstring;
#else
    using VideoPath = std::string;     // UTF-8
#endif

    // Image d'une video locale vers `seconds` (image cle la plus proche),
    // decodee par le systeme : Media Foundation, AVFoundation ou
    // MediaMetadataRetriever. Bloquant, jamais sur le thread principal.
    // false si la plateforme ou le codec ne le permet pas.
    bool readVideoFrame(VideoPath const& path, double seconds, VideoFrame& out);

}
