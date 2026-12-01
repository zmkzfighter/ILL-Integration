#include "VideoFrame.hpp"

#if defined(_WIN32)

#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <cstdlib>

#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "ole32.lib")

namespace ill {

    namespace {
        using Microsoft::WRL::ComPtr;

        // Ouverts et refermes sur le fil de travail, a chaque image.
        struct MediaFoundation {
            bool com = false;
            bool mf = false;
            MediaFoundation() {
                com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
                mf = SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE));
            }
            ~MediaFoundation() {
                if (mf) MFShutdown();
                if (com) CoUninitialize();
            }
        };

        bool seekAndRead(IMFSourceReader* reader, double seconds, ComPtr<IMFSample>& sample) {
            PROPVARIANT position {};
            position.vt = VT_I8;
            position.hVal.QuadPart = static_cast<LONGLONG>(seconds * 10'000'000.0);
            if (FAILED(reader->SetCurrentPosition(GUID_NULL, position))) return false;
            // Le lecteur peut rendre quelques echantillons vides avant la premiere image.
            for (int i = 0; i < 64; i++) {
                DWORD flags = 0;
                LONGLONG time = 0;
                sample.Reset();
                if (FAILED(reader->ReadSample(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, &flags, &time, &sample))) return false;
                if (flags & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR)) return false;
                if (sample) return true;
            }
            return false;
        }
    }

    bool readVideoFrame(VideoPath const& path, double seconds, VideoFrame& out) {
        MediaFoundation session;
        if (!session.mf) return false;

        ComPtr<IMFAttributes> attributes;
        if (FAILED(MFCreateAttributes(&attributes, 1))) return false;
        // Media Foundation convertit lui-meme le YUV du codec en RGB32.
        attributes->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);

        ComPtr<IMFSourceReader> reader;
        if (FAILED(MFCreateSourceReaderFromURL(path.c_str(), attributes.Get(), &reader))) return false;
        reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS, FALSE);
        reader->SetStreamSelection(MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE);

        ComPtr<IMFMediaType> wanted;
        if (FAILED(MFCreateMediaType(&wanted))) return false;
        wanted->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        wanted->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
        if (FAILED(reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, wanted.Get()))) return false;

        // Video plus courte que `seconds` : premiere image.
        ComPtr<IMFSample> sample;
        if (!seekAndRead(reader.Get(), seconds, sample) && !seekAndRead(reader.Get(), 0.0, sample)) return false;

        ComPtr<IMFMediaType> current;
        if (FAILED(reader->GetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, &current))) return false;
        UINT32 width = 0, height = 0;
        if (FAILED(MFGetAttributeSize(current.Get(), MF_MT_FRAME_SIZE, &width, &height)) || width == 0 || height == 0) return false;

        ComPtr<IMFMediaBuffer> buffer;
        if (FAILED(sample->ConvertToContiguousBuffer(&buffer))) return false;

        // Lock2D donne la vraie premiere ligne et un pas negatif si l'image
        // est stockee a l'envers ; sinon le pas par defaut du format.
        BYTE* top = nullptr;
        LONG pitch = 0;
        ComPtr<IMF2DBuffer> buffer2d;
        bool locked2d = SUCCEEDED(buffer.As(&buffer2d)) && SUCCEEDED(buffer2d->Lock2D(&top, &pitch));
        if (!locked2d) {
            BYTE* data = nullptr;
            DWORD length = 0;
            if (FAILED(buffer->Lock(&data, nullptr, &length))) return false;
            pitch = static_cast<LONG>(static_cast<INT32>(MFGetAttributeUINT32(current.Get(), MF_MT_DEFAULT_STRIDE, width * 4)));
            size_t needed = static_cast<size_t>(std::abs(pitch)) * height;
            if (static_cast<size_t>(std::abs(pitch)) < width * 4 || needed > length) {
                buffer->Unlock();
                return false;
            }
            top = pitch < 0 ? data + needed + pitch : data;
        }

        out.width = static_cast<int>(width);
        out.height = static_cast<int>(height);
        out.pixels.resize(static_cast<size_t>(width) * height * 4);
        for (UINT32 y = 0; y < height; y++) {
            BYTE const* src = top + static_cast<ptrdiff_t>(pitch) * y;
            uint8_t* dst = &out.pixels[static_cast<size_t>(y) * width * 4];
            for (UINT32 x = 0; x < width; x++, src += 4, dst += 4) {
                // RGB32 = BGRX
                dst[0] = src[2];
                dst[1] = src[1];
                dst[2] = src[0];
                dst[3] = 255;
            }
        }

        if (locked2d) buffer2d->Unlock2D();
        else buffer->Unlock();
        return true;
    }

}

#elif defined(__APPLE__)

#import <AVFoundation/AVFoundation.h>
#import <CoreGraphics/CoreGraphics.h>

namespace ill {

    bool readVideoFrame(VideoPath const& path, double seconds, VideoFrame& out) {
        @autoreleasepool {
            NSString* file = [NSString stringWithUTF8String:path.c_str()];
            if (!file) return false;
            AVURLAsset* asset = [AVURLAsset URLAssetWithURL:[NSURL fileURLWithPath:file] options:nil];
            AVAssetImageGenerator* generator = [AVAssetImageGenerator assetImageGeneratorWithAsset:asset];
            generator.appliesPreferredTrackTransform = YES;

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
            // Appel synchrone voulu : on est deja sur un fil de travail.
            CGImageRef image = [generator copyCGImageAtTime:CMTimeMakeWithSeconds(seconds, 600) actualTime:nil error:nil];
            if (!image) image = [generator copyCGImageAtTime:kCMTimeZero actualTime:nil error:nil];
#pragma clang diagnostic pop
            if (!image) return false;

            size_t width = CGImageGetWidth(image);
            size_t height = CGImageGetHeight(image);
            out.pixels.assign(width * height * 4, 255);
            CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
            CGContextRef context = CGBitmapContextCreate(out.pixels.data(), width, height, 8, width * 4, space,
                kCGImageAlphaNoneSkipLast | kCGBitmapByteOrder32Big);
            CGColorSpaceRelease(space);
            if (context) {
                CGContextDrawImage(context, CGRectMake(0, 0, width, height), image);
                CGContextRelease(context);
            }
            CGImageRelease(image);
            if (!context || width == 0 || height == 0) return false;

            // Octet "skip" laisse indefini par CoreGraphics.
            for (size_t i = 3; i < out.pixels.size(); i += 4) out.pixels[i] = 255;
            out.width = static_cast<int>(width);
            out.height = static_cast<int>(height);
            return true;
        }
    }

}

#elif defined(__ANDROID__)

#include <Geode/Geode.hpp>
#include <Geode/cocos/platform/android/jni/JniHelper.h>

namespace ill {

    namespace {
        // Le fil de travail n'est pas connu de la JVM : on l'y attache.
        struct JniThread {
            JavaVM* vm = nullptr;
            JNIEnv* env = nullptr;
            bool attached = false;
            JniThread() {
                vm = cocos2d::JniHelper::getJavaVM();
                if (!vm) return;
                if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_4) == JNI_EDETACHED) {
                    attached = vm->AttachCurrentThread(&env, nullptr) == JNI_OK;
                    if (!attached) env = nullptr;
                }
            }
            ~JniThread() {
                if (attached) vm->DetachCurrentThread();
            }
        };

        bool failed(JNIEnv* env) {
            if (!env->ExceptionCheck()) return false;
            env->ExceptionClear();
            return true;
        }

        jobject frameAt(JNIEnv* env, jobject retriever, jmethodID method, double seconds) {
            // OPTION_CLOSEST_SYNC (2) : image cle la plus proche, la plus rapide.
            jobject bitmap = env->CallObjectMethod(retriever, method, static_cast<jlong>(seconds * 1'000'000.0), static_cast<jint>(2));
            return failed(env) ? nullptr : bitmap;
        }

        bool grab(JNIEnv* env, std::string const& path, double seconds, VideoFrame& out) {
            jclass retrieverClass = env->FindClass("android/media/MediaMetadataRetriever");
            if (failed(env) || !retrieverClass) return false;
            jmethodID init = env->GetMethodID(retrieverClass, "<init>", "()V");
            jmethodID setSource = env->GetMethodID(retrieverClass, "setDataSource", "(Ljava/lang/String;)V");
            jmethodID getFrame = env->GetMethodID(retrieverClass, "getFrameAtTime", "(JI)Landroid/graphics/Bitmap;");
            jmethodID release = env->GetMethodID(retrieverClass, "release", "()V");
            if (failed(env) || !init || !setSource || !getFrame || !release) return false;

            jobject retriever = env->NewObject(retrieverClass, init);
            if (failed(env) || !retriever) return false;
            jobject bitmap = nullptr;
            jstring jpath = env->NewStringUTF(path.c_str());
            if (!failed(env) && jpath) {
                env->CallVoidMethod(retriever, setSource, jpath);
                if (!failed(env)) {
                    bitmap = frameAt(env, retriever, getFrame, seconds);
                    if (!bitmap) bitmap = frameAt(env, retriever, getFrame, 0.0);
                }
            }
            env->CallVoidMethod(retriever, release);
            failed(env);
            if (!bitmap) return false;

            jclass bitmapClass = env->GetObjectClass(bitmap);
            jmethodID getWidth = env->GetMethodID(bitmapClass, "getWidth", "()I");
            jmethodID getHeight = env->GetMethodID(bitmapClass, "getHeight", "()I");
            jmethodID getPixels = env->GetMethodID(bitmapClass, "getPixels", "([IIIIIII)V");
            jmethodID recycle = env->GetMethodID(bitmapClass, "recycle", "()V");
            if (failed(env) || !getWidth || !getHeight || !getPixels || !recycle) return false;

            jint width = env->CallIntMethod(bitmap, getWidth);
            jint height = env->CallIntMethod(bitmap, getHeight);
            if (failed(env) || width <= 0 || height <= 0) return false;
            jintArray argb = env->NewIntArray(width * height);
            if (failed(env) || !argb) return false;
            env->CallVoidMethod(bitmap, getPixels, argb, 0, width, 0, 0, width, height);
            if (failed(env)) return false;

            std::vector<jint> colors(static_cast<size_t>(width) * height);
            env->GetIntArrayRegion(argb, 0, width * height, colors.data());
            env->CallVoidMethod(bitmap, recycle);
            failed(env);

            out.pixels.resize(colors.size() * 4);
            for (size_t i = 0; i < colors.size(); i++) {
                auto color = static_cast<uint32_t>(colors[i]);   // ARGB
                out.pixels[i * 4 + 0] = static_cast<uint8_t>(color >> 16);
                out.pixels[i * 4 + 1] = static_cast<uint8_t>(color >> 8);
                out.pixels[i * 4 + 2] = static_cast<uint8_t>(color);
                out.pixels[i * 4 + 3] = 255;
            }
            out.width = width;
            out.height = height;
            return true;
        }
    }

    bool readVideoFrame(VideoPath const& path, double seconds, VideoFrame& out) {
        JniThread thread;
        if (!thread.env || thread.env->PushLocalFrame(32) != 0) return false;
        bool ok = grab(thread.env, path, seconds, out);
        thread.env->PopLocalFrame(nullptr);
        return ok;
    }

}

#else

namespace ill {
    bool readVideoFrame(VideoPath const&, double, VideoFrame&) {
        return false;
    }
}

#endif
