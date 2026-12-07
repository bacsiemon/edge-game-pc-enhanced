#include "audio/audio_decoder_base.h"

#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <objbase.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#pragma warning(push, 0)
#define DR_MP3_IMPLEMENTATION
#include "third_party/dr_mp3.h"

#define DR_WAV_IMPLEMENTATION
#include "third_party/dr_wav.h"

#define DR_FLAC_IMPLEMENTATION
#include "third_party/dr_flac.h"
#pragma warning(pop)

namespace {

using namespace edgemod;

static const GUID kMFMediaType_Audio = {
    0x73647561, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}
};
static const GUID kMFAudioFormat_PCM = {
    0x00000001, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}
};
static const GUID kMF_MT_MAJOR_TYPE = {
    0x48eba18e, 0xf8c9, 0x4687, {0xbf, 0x11, 0x0a, 0x74, 0xc9, 0xf9, 0x6a, 0x8f}
};
static const GUID kMF_MT_SUBTYPE = {
    0xf7e34c9a, 0x42e8, 0x4714, {0xb7, 0x4b, 0xcb, 0x29, 0xd7, 0x2c, 0x35, 0xe5}
};
static const GUID kMF_MT_AUDIO_NUM_CHANNELS = {
    0x37e48bf5, 0x645e, 0x4c5b, {0x89, 0xde, 0xad, 0xa9, 0xe2, 0x9b, 0x69, 0x6a}
};
static const GUID kMF_MT_AUDIO_SAMPLES_PER_SECOND = {
    0x5faeeae7, 0x0290, 0x4c31, {0x9e, 0x8a, 0xc5, 0x34, 0xf6, 0x8d, 0x9d, 0xba}
};
static const GUID kMF_MT_AUDIO_BITS_PER_SAMPLE = {
    0xf2deb57f, 0x40fa, 0x4764, {0xaa, 0x33, 0xed, 0x4f, 0x2d, 0x1f, 0xf6, 0x69}
};

static bool EndsWithNoCase(const std::string& s, const char* suffix) {
    size_t slen = std::strlen(suffix);
    if (s.size() < slen) return false;
    return _stricmp(s.c_str() + (s.size() - slen), suffix) == 0;
}

static std::wstring AcpToWide(const char* s) {
    if (s == nullptr || s[0] == '\0') return {};
    int needed = MultiByteToWideChar(CP_ACP, 0, s, -1, nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<size_t>(needed - 1), L'\0');
    MultiByteToWideChar(CP_ACP, 0, s, -1, &out[0], needed);
    return out;
}

static inline float ClampSample(float x) {
    if (x < -1.0f) return -1.0f;
    if (x > 1.0f) return 1.0f;
    return x;
}

static inline int16_t FloatToInt16Fast(float val) {
    const float clamped = ClampSample(val);
    const float scaled = clamped * 32767.0f;
    return static_cast<int16_t>(scaled + ((scaled >= 0.0f) ? 0.5f : -0.5f));
}

static void WriteTypedSample(uint32_t sampleType, void* basePtr, uint32_t idx, float val) {
    const float clamped = ClampSample(val);
    switch (sampleType) {
    case 0: {
        const float s = clamped * 127.0f;
        reinterpret_cast<int8_t*>(basePtr)[idx] = static_cast<int8_t>(s + ((s >= 0.0f) ? 0.5f : -0.5f));
        break;
    }
    case 1:
        reinterpret_cast<uint8_t*>(basePtr)[idx] = static_cast<uint8_t>((clamped + 1.0f) * 127.5f + 0.5f);
        break;
    case 2:
        reinterpret_cast<int16_t*>(basePtr)[idx] = FloatToInt16Fast(clamped);
        break;
    case 3:
        reinterpret_cast<float*>(basePtr)[idx] = clamped;
        break;
    default:
        break;
    }
}

static float PickMappedChannelSample(const float* frameSamples, uint32_t srcCh, uint32_t dstCh, uint32_t outChIdx) {
    if (srcCh == 0) return 0.0f;
    if (dstCh == 1) {
        if (srcCh == 1) return frameSamples[0];
        return 0.5f * (frameSamples[0] + frameSamples[1]);
    }
    if (srcCh == 1) {
        return (outChIdx < 2) ? frameSamples[0] : 0.0f;
    }
    return (outChIdx < srcCh) ? frameSamples[outChIdx] : 0.0f;
}

} // namespace

namespace edgemod {

static bool IsAbsolutePath(const std::string& p) {
    if (p.size() >= 2 && std::isalpha(static_cast<unsigned char>(p[0])) && p[1] == ':') return true;
    if (p.size() >= 2 && ((p[0] == '\\' && p[1] == '\\') || (p[0] == '/' && p[1] == '/'))) return true;
    if (!p.empty() && (p[0] == '\\' || p[0] == '/')) return true;
    return false;
}

const std::string& GetExeDirForDecoders() {
    static std::string s_dir;
    static bool s_inited = false;
    if (!s_inited) {
        s_inited = true;
        char buf[MAX_PATH] = {};
        DWORD len = GetModuleFileNameA(nullptr, buf, MAX_PATH);
        if (len > 0 && len < MAX_PATH) {
            char* lastSlash = nullptr;
            for (char* p = buf; *p != '\0'; ++p) {
                if (*p == '\\' || *p == '/') {
                    lastSlash = p;
                }
            }
            if (lastSlash != nullptr) {
                *lastSlash = '\0';
                s_dir = buf;
            }
        }
    }
    return s_dir;
}

bool FileExistsA(const char* path) {
    if (path == nullptr || path[0] == '\0') return false;
    DWORD attrs = GetFileAttributesA(path);
    return (attrs != INVALID_FILE_ATTRIBUTES) && ((attrs & FILE_ATTRIBUTE_DIRECTORY) == 0);
}

std::string ResolveFullDiskPath(const std::string& path) {
    if (IsAbsolutePath(path)) return path;
    const std::string& exeDir = GetExeDirForDecoders();
    if (exeDir.empty()) return path;
    std::string norm = path;
    for (char& c : norm) {
        if (c == '/') c = '\\';
    }
    return exeDir + "\\" + norm;
}

uint32_t EdgeAudioDecoder::decodeDeinterleaved(
    uint32_t sampleType, void** ppChannels, uint32_t channels, uint32_t frames, uint32_t offset
) {
    if (frames == 0 || ppChannels == nullptr || channels == 0) return 0;
    const uint32_t srcCh = sourceChannels();
    if (srcCh == 0) return 0;

    const size_t need = static_cast<size_t>(frames) * srcCh;
    if (m_scratch.size() < need) m_scratch.resize(need);
    const uint32_t got = decodeFloatFrames(m_scratch.data(), frames);
    if (got > 0) m_decodedAnySinceRewind = true;

    if (sampleType == 2u && srcCh == 2u && channels == 2u && ppChannels[0] != nullptr && ppChannels[1] != nullptr) {
        auto* dstL = reinterpret_cast<int16_t*>(ppChannels[0]) + offset;
        auto* dstR = reinterpret_cast<int16_t*>(ppChannels[1]) + offset;
        const float* src = m_scratch.data();
        for (uint32_t f = 0; f < got; ++f) {
            dstL[f] = FloatToInt16Fast(src[f * 2u + 0u]);
            dstR[f] = FloatToInt16Fast(src[f * 2u + 1u]);
        }
        return got;
    }

    for (uint32_t f = 0; f < got; ++f) {
        const float* frm = m_scratch.data() + static_cast<size_t>(f) * srcCh;
        for (uint32_t c = 0; c < channels; ++c) {
            if (ppChannels[c] != nullptr) {
                const float val = PickMappedChannelSample(frm, srcCh, channels, c);
                WriteTypedSample(sampleType, ppChannels[c], offset + f, val);
            }
        }
    }
    return got;
}

uint32_t EdgeAudioDecoder::decodeInterleaved(
    uint32_t sampleType, void* pBuffer, uint32_t channels, uint32_t frames, uint32_t offset
) {
    if (frames == 0 || pBuffer == nullptr || channels == 0) return 0;
    const uint32_t srcCh = sourceChannels();
    if (srcCh == 0) return 0;

    const size_t need = static_cast<size_t>(frames) * srcCh;
    if (m_scratch.size() < need) m_scratch.resize(need);
    const uint32_t got = decodeFloatFrames(m_scratch.data(), frames);
    if (got > 0) m_decodedAnySinceRewind = true;

    if (sampleType == 2u && srcCh == channels) {
        auto* dst = reinterpret_cast<int16_t*>(pBuffer) + static_cast<size_t>(offset) * channels;
        const float* src = m_scratch.data();
        const size_t totalSamples = static_cast<size_t>(got) * channels;
        for (size_t i = 0; i < totalSamples; ++i) {
            dst[i] = FloatToInt16Fast(src[i]);
        }
        return got;
    }

    for (uint32_t f = 0; f < got; ++f) {
        const float* frm = m_scratch.data() + static_cast<size_t>(f) * srcCh;
        const uint32_t baseIdx = (offset + f) * channels;
        for (uint32_t c = 0; c < channels; ++c) {
            const float val = PickMappedChannelSample(frm, srcCh, channels, c);
            WriteTypedSample(sampleType, pBuffer, baseIdx + c, val);
        }
    }
    return got;
}

bool EdgeAudioDecoder::rewind() {
    if (!m_decodedAnySinceRewind) {
        return false;
    }
    const bool ok = rewindStream();
    m_decodedAnySinceRewind = false;
    return ok;
}

} // namespace edgemod

namespace {

// ------------------------------------------------------------------
// Multi-channel to Stereo downmix helper for dr_mp3 / dr_wav / dr_flac
// ------------------------------------------------------------------
static void DownmixToStereo(const float* src, float* dst, uint32_t frames, uint32_t srcCh) {
    for (uint32_t f = 0; f < frames; ++f) {
        const float* s = src + static_cast<size_t>(f) * srcCh;
        float l = s[0];
        float r = s[1];
        if (srcCh >= 6) {
            // 5.1+ fold-down: L + 0.707*C + 0.5*Ls, R + 0.707*C + 0.5*Rs
            l += 0.70710678f * s[2] + 0.5f * s[4];
            r += 0.70710678f * s[2] + 0.5f * s[5];
        }
        dst[f * 2u + 0u] = l;
        dst[f * 2u + 1u] = r;
    }
}

// ------------------------------------------------------------------
// MP3 Decoder (dr_mp3)
// ------------------------------------------------------------------
class Mp3Decoder final : public EdgeAudioDecoder {
public:
    explicit Mp3Decoder(const drmp3& dec) : m_mp3(dec) {
        m_outCh = (m_mp3.channels == 1) ? 1u : 2u;
    }
    ~Mp3Decoder() override { drmp3_uninit(&m_mp3); }

    uint32_t getChannelCount() override { return m_outCh; }
    uint32_t getSampleRate() override { return m_mp3.sampleRate; }

protected:
    uint32_t sourceChannels() const override { return m_outCh; }

    uint32_t decodeFloatFrames(float* dstInterleaved, uint32_t frames) override {
        if (m_mp3.channels <= 2) {
            return static_cast<uint32_t>(drmp3_read_pcm_frames_f32(&m_mp3, frames, dstInterleaved));
        }
        m_rawTmp.resize(static_cast<size_t>(frames) * m_mp3.channels);
        const uint32_t got = static_cast<uint32_t>(drmp3_read_pcm_frames_f32(&m_mp3, frames, m_rawTmp.data()));
        DownmixToStereo(m_rawTmp.data(), dstInterleaved, got, m_mp3.channels);
        return got;
    }

    bool rewindStream() override {
        return drmp3_seek_to_pcm_frame(&m_mp3, 0) != 0;
    }

private:
    drmp3 m_mp3{};
    uint32_t m_outCh = 2u;
    std::vector<float> m_rawTmp;
};

// ------------------------------------------------------------------
// WAV Decoder (dr_wav)
// ------------------------------------------------------------------
class WavDecoder final : public EdgeAudioDecoder {
public:
    explicit WavDecoder(const drwav& dec) : m_wav(dec) {
        m_outCh = (m_wav.channels == 1) ? 1u : 2u;
    }
    ~WavDecoder() override { drwav_uninit(&m_wav); }

    uint32_t getChannelCount() override { return m_outCh; }
    uint32_t getSampleRate() override { return m_wav.sampleRate; }

protected:
    uint32_t sourceChannels() const override { return m_outCh; }

    uint32_t decodeFloatFrames(float* dstInterleaved, uint32_t frames) override {
        if (m_wav.channels <= 2) {
            return static_cast<uint32_t>(drwav_read_pcm_frames_f32(&m_wav, frames, dstInterleaved));
        }
        m_rawTmp.resize(static_cast<size_t>(frames) * m_wav.channels);
        const uint32_t got = static_cast<uint32_t>(drwav_read_pcm_frames_f32(&m_wav, frames, m_rawTmp.data()));
        DownmixToStereo(m_rawTmp.data(), dstInterleaved, got, m_wav.channels);
        return got;
    }

    bool rewindStream() override {
        return drwav_seek_to_pcm_frame(&m_wav, 0) != 0;
    }

private:
    drwav m_wav{};
    uint32_t m_outCh = 2u;
    std::vector<float> m_rawTmp;
};

// ------------------------------------------------------------------
// FLAC Decoder (dr_flac)
// ------------------------------------------------------------------
class FlacDecoder final : public EdgeAudioDecoder {
public:
    explicit FlacDecoder(drflac* dec) : m_flac(dec) {
        m_outCh = (m_flac->channels == 1) ? 1u : 2u;
    }
    ~FlacDecoder() override {
        if (m_flac != nullptr) drflac_close(m_flac);
    }

    uint32_t getChannelCount() override { return m_outCh; }
    uint32_t getSampleRate() override { return m_flac->sampleRate; }

protected:
    uint32_t sourceChannels() const override { return m_outCh; }

    uint32_t decodeFloatFrames(float* dstInterleaved, uint32_t frames) override {
        if (m_flac->channels <= 2) {
            return static_cast<uint32_t>(drflac_read_pcm_frames_f32(m_flac, frames, dstInterleaved));
        }
        m_rawTmp.resize(static_cast<size_t>(frames) * m_flac->channels);
        const uint32_t got = static_cast<uint32_t>(drflac_read_pcm_frames_f32(m_flac, frames, m_rawTmp.data()));
        DownmixToStereo(m_rawTmp.data(), dstInterleaved, got, m_flac->channels);
        return got;
    }

    bool rewindStream() override {
        return drflac_seek_to_pcm_frame(m_flac, 0) != 0;
    }

private:
    drflac* m_flac = nullptr;
    uint32_t m_outCh = 2u;
    std::vector<float> m_rawTmp;
};

// ------------------------------------------------------------------
// Windows Media Foundation Fallback (.m4a/.aac/.wma/.aif/.aiff/.opus/abs .ogg)
// ------------------------------------------------------------------
struct MfApi {
    using FnMFStartup = HRESULT(STDAPICALLTYPE*)(ULONG, DWORD);
    using FnMFCreateMediaType = HRESULT(STDAPICALLTYPE*)(IMFMediaType**);
    using FnMFCreateSourceReaderFromURL = HRESULT(STDAPICALLTYPE*)(LPCWSTR, IMFAttributes*, IMFSourceReader**);

    bool ready = false;
    FnMFStartup pMFStartup = nullptr;
    FnMFCreateMediaType pMFCreateMediaType = nullptr;
    FnMFCreateSourceReaderFromURL pMFCreateSourceReaderFromURL = nullptr;
};

static MfApi& GetMfApi() {
    static MfApi api;
    static std::once_flag once;
    std::call_once(once, []() {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        HMODULE hPlat = LoadLibraryA("mfplat.dll");
        HMODULE hRead = LoadLibraryA("mfreadwrite.dll");
        if (hPlat == nullptr || hRead == nullptr) return;
        api.pMFStartup = reinterpret_cast<MfApi::FnMFStartup>(GetProcAddress(hPlat, "MFStartup"));
        api.pMFCreateMediaType = reinterpret_cast<MfApi::FnMFCreateMediaType>(GetProcAddress(hPlat, "MFCreateMediaType"));
        api.pMFCreateSourceReaderFromURL =
            reinterpret_cast<MfApi::FnMFCreateSourceReaderFromURL>(GetProcAddress(hRead, "MFCreateSourceReaderFromURL"));
        if (api.pMFStartup && api.pMFCreateMediaType && api.pMFCreateSourceReaderFromURL) {
            if (SUCCEEDED(api.pMFStartup(MF_VERSION, MFSTARTUP_LITE))) {
                api.ready = true;
            }
        }
    });
    return api;
}

class MfDecoder final : public EdgeAudioDecoder {
public:
    static MfDecoder* Open(const char* fullPath) {
        MfApi& mf = GetMfApi();
        if (!mf.ready) return nullptr;
        std::wstring wpath = AcpToWide(fullPath);
        if (wpath.empty()) return nullptr;

        IMFSourceReader* reader = nullptr;
        if (FAILED(mf.pMFCreateSourceReaderFromURL(wpath.c_str(), nullptr, &reader)) || reader == nullptr) {
            return nullptr;
        }

        IMFMediaType* outType = nullptr;
        if (FAILED(mf.pMFCreateMediaType(&outType)) || outType == nullptr) {
            reader->Release();
            return nullptr;
        }
        outType->SetGUID(kMF_MT_MAJOR_TYPE, kMFMediaType_Audio);
        outType->SetGUID(kMF_MT_SUBTYPE, kMFAudioFormat_PCM);
        outType->SetUINT32(kMF_MT_AUDIO_NUM_CHANNELS, 2u);
        outType->SetUINT32(kMF_MT_AUDIO_SAMPLES_PER_SECOND, kSampleRate);
        outType->SetUINT32(kMF_MT_AUDIO_BITS_PER_SAMPLE, 16u);

        HRESULT hr = reader->SetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), nullptr, outType);
        outType->Release();
        if (FAILED(hr)) {
            reader->Release();
            return nullptr;
        }

        reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE);
        reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), TRUE);
        return new MfDecoder(reader);
    }

    ~MfDecoder() override {
        if (m_reader != nullptr) {
            m_reader->Release();
            m_reader = nullptr;
        }
    }

    uint32_t getChannelCount() override { return 2u; }
    uint32_t getSampleRate() override { return kSampleRate; }

protected:
    uint32_t sourceChannels() const override { return 2u; }

    uint32_t decodeFloatFrames(float* dstInterleaved, uint32_t frames) override {
        if (m_reader == nullptr || frames == 0) return 0;
        const size_t wantFloats = static_cast<size_t>(frames) * 2u;

        while (m_fifo.size() - m_fifoHead < wantFloats && !m_eof) {
            DWORD flags = 0;
            IMFSample* sample = nullptr;
            HRESULT hr = m_reader->ReadSample(
                static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), 0, nullptr, &flags, nullptr, &sample
            );
            if (FAILED(hr) || (flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0) {
                if (sample != nullptr) sample->Release();
                m_eof = true;
                break;
            }
            if (sample != nullptr) {
                IMFMediaBuffer* buf = nullptr;
                if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buf)) && buf != nullptr) {
                    BYTE* pData = nullptr;
                    DWORD cbLen = 0;
                    if (SUCCEEDED(buf->Lock(&pData, nullptr, &cbLen)) && pData != nullptr && cbLen >= 4) {
                        const size_t nSamples = cbLen / sizeof(int16_t);
                        const int16_t* pcm = reinterpret_cast<const int16_t*>(pData);
                        const size_t oldSz = m_fifo.size();
                        if (m_fifo.capacity() < oldSz + nSamples) {
                            m_fifo.reserve((std::max)(oldSz + nSamples, size_t(32768u)));
                        }
                        m_fifo.resize(oldSz + nSamples);
                        float* dst = m_fifo.data() + oldSz;
                        constexpr float kInv32768 = 1.0f / 32768.0f;
                        for (size_t i = 0; i < nSamples; ++i) {
                            dst[i] = static_cast<float>(pcm[i]) * kInv32768;
                        }
                        buf->Unlock();
                    }
                    buf->Release();
                }
                sample->Release();
            }
        }

        const size_t availFloats = m_fifo.size() - m_fifoHead;
        const uint32_t gotFrames = static_cast<uint32_t>((std::min)(wantFloats, availFloats) / 2u);
        if (gotFrames > 0) {
            const size_t gotFloats = static_cast<size_t>(gotFrames) * 2u;
            std::memcpy(dstInterleaved, m_fifo.data() + m_fifoHead, gotFloats * sizeof(float));
            m_fifoHead += gotFloats;
            if (m_fifoHead >= m_fifo.size()) {
                m_fifo.clear();
                m_fifoHead = 0;
            } else if (m_fifoHead > 16384u) {
                m_fifo.erase(m_fifo.begin(), m_fifo.begin() + static_cast<ptrdiff_t>(m_fifoHead));
                m_fifoHead = 0;
            }
        }
        return gotFrames;
    }

    bool rewindStream() override {
        if (m_reader == nullptr) return false;
        PROPVARIANT var{};
        PropVariantInit(&var);
        var.vt = VT_I8;
        var.hVal.QuadPart = 0;
        const HRESULT hr = m_reader->SetCurrentPosition(GUID_NULL, var);
        PropVariantClear(&var);
        m_fifo.clear();
        m_fifoHead = 0;
        m_eof = false;
        return SUCCEEDED(hr);
    }

private:
    static constexpr uint32_t kSampleRate = 44100u;
    static constexpr float    kDefaultMidiGainDb = -1.5f;

    explicit MfDecoder(IMFSourceReader* reader) : m_reader(reader) {}

    IMFSourceReader* m_reader = nullptr;
    std::vector<float> m_fifo;
    size_t m_fifoHead = 0;
    bool m_eof = false;
};

static uint8_t __stdcall OpenMusicDecoder_Impl(uint8_t* mp, const EdgeString* pathStr) {
    if (mp == nullptr || pathStr == nullptr || pathStr->size == 0) {
        return 0;
    }
    const char* rawPtr = pathStr->c_str();
    if (rawPtr == nullptr || rawPtr[0] == '\0') {
        return 0;
    }
    std::string path(rawPtr, pathStr->size);

    // Native OggDecoder for relative .ogg paths (preserves vanilla streaming behavior 100%).
    if (!IsAbsolutePath(path) && EndsWithNoCase(path, ".ogg")) {
        std::string diskPath = ResolveFullDiskPath(path);
        if (!FileExistsA(diskPath.c_str())) {
            return 0;
        }
        return reinterpret_cast<uint8_t(__thiscall*)(void*, const EdgeString*)>(0x43ccc0)(mp, pathStr);
    }

    // Destroy any previous decoder attached to this MusicPlayer before loading our custom decoder.
    void* oldDec = *reinterpret_cast<void**>(mp + 0x40);
    if (oldDec != nullptr) {
        auto** vt = *reinterpret_cast<void***>(oldDec);
        reinterpret_cast<void(__thiscall*)(void*, int)>(vt[0])(oldDec, 1);
    }
    *reinterpret_cast<uint32_t*>(mp + 0x40) = 0;
    *reinterpret_cast<uint32_t*>(mp + 0x44) = 0;
    *reinterpret_cast<uint32_t*>(mp + 0x48) = 0;

    std::string fullPath = ResolveFullDiskPath(path);
    if (!FileExistsA(fullPath.c_str())) {
        return 0;
    }

    const bool isMidi = EndsWithNoCase(fullPath, ".mid") || EndsWithNoCase(fullPath, ".midi");
    std::string sfPath = isMidi ? GetActiveSoundFontPath() : std::string();
    float sfGainDb = isMidi ? GetActiveSoundFontGainDb() : 0.0f;
    auto* dec = static_cast<EdgeAudioDecoder*>(CreateCustomMusicDecoder(fullPath.c_str(), sfPath.c_str(), sfGainDb));
    if (dec == nullptr) {
        return 0;
    }

    *reinterpret_cast<EdgeAudioDecoder**>(mp + 0x40) = dec;
    *reinterpret_cast<uint32_t*>(mp + 0x44) = dec->getChannelCount();
    *reinterpret_cast<uint32_t*>(mp + 0x48) = dec->getSampleRate();
    return 1;
}

static void __declspec(naked) hk_openMusicDecoder() {
    // Replaces `call 0x43ccc0` at 0x43cf31 (5B).
    // __thiscall: ecx = MusicPlayer*, [esp+4] = const EdgeString* pathStr. Callee cleans 4 bytes.
    __asm {
        pop eax
        pop edx
        push edx
        push ecx
        push eax
        jmp OpenMusicDecoder_Impl
    }
}

} // namespace

namespace edgemod {

bool IsSupportedMusicExtension(const char* extWithDot) {
    if (extWithDot == nullptr || extWithDot[0] != '.') return false;
    static const char* const kExts[] = {
        ".ogg", ".flac", ".wav", ".mp3", ".m4a", ".aac", ".wma", ".aif", ".aiff", ".opus", ".mid", ".midi"
    };
    for (const char* e : kExts) {
        if (_stricmp(extWithDot, e) == 0) return true;
    }
    return false;
}

void* CreateCustomMusicDecoder(const char* fullPath, const char* soundFontPath, float soundFontGainDb) {
    if (fullPath == nullptr || fullPath[0] == '\0') return nullptr;
    std::string p(fullPath);

    if (EndsWithNoCase(p, ".mid") || EndsWithNoCase(p, ".midi")) {
        return CreateMidiMusicDecoder(fullPath, soundFontPath, soundFontGainDb);
    }
    if (EndsWithNoCase(p, ".mp3")) {
        drmp3 mp3{};
        if (drmp3_init_file(&mp3, fullPath, nullptr) && mp3.channels > 0 && mp3.sampleRate > 0) {
            return new Mp3Decoder(mp3);
        }
        return nullptr;
    }
    if (EndsWithNoCase(p, ".wav")) {
        drwav wav{};
        if (drwav_init_file(&wav, fullPath, nullptr) && wav.channels > 0 && wav.sampleRate > 0) {
            return new WavDecoder(wav);
        }
        return nullptr;
    }
    if (EndsWithNoCase(p, ".flac")) {
        drflac* flac = drflac_open_file(fullPath, nullptr);
        if (flac != nullptr) {
            if (flac->channels > 0 && flac->sampleRate > 0) {
                return new FlacDecoder(flac);
            }
            drflac_close(flac);
        }
        return nullptr;
    }
    return MfDecoder::Open(fullPath);
}

} // namespace edgemod

void RegisterMusicDecoders() {
    // MusicPlayer::play -> MusicPlayer::openDecoder (0x43cf31, 5B)
    static const uint8_t expOpenDec[5] = {0xe8, 0x8a, 0xfd, 0xff, 0xff};
    RegRelCall(0x43cf31, expOpenDec, 5, 5, &hk_openMusicDecoder);
}
