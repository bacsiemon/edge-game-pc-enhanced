#include "config/mod_state.h"
#include <mmsystem.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#pragma warning(push, 0)
#include "third_party/dr_wav.h"
#include "third_party/dr_mp3.h"
#include "third_party/dr_flac.h"
#pragma warning(pop)

namespace edgemod {

namespace {

static const std::wstring& GetExeDirW() {
    static std::wstring s_dir;
    static bool s_inited = false;
    if (!s_inited) {
        s_inited = true;
        wchar_t buf[MAX_PATH]{};
        DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
        if (n == 0 || n >= MAX_PATH) {
            s_dir = L".";
        } else {
            std::wstring path(buf, n);
            size_t slash = path.find_last_of(L"\\/");
            s_dir = (slash != std::wstring::npos) ? path.substr(0, slash) : L".";
        }
    }
    return s_dir;
}

static std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &out[0], needed);
    return out;
}

// ------------------------------------------------------------------
// 5. Loose sfx/ Level Voice Fallback Player (for custom levels)
// ------------------------------------------------------------------

struct SharedCuePtr {
    void* ptr;
    void* ref;
};

struct WinmmWaveOutApi {
    HMODULE mod = nullptr;
    bool    initAttempted = false;
    MMRESULT (WINAPI* openFn)(LPHWAVEOUT, UINT, LPCWAVEFORMATEX, DWORD_PTR, DWORD_PTR, DWORD) = nullptr;
    MMRESULT (WINAPI* prepareFn)(HWAVEOUT, LPWAVEHDR, UINT) = nullptr;
    MMRESULT (WINAPI* writeFn)(HWAVEOUT, LPWAVEHDR, UINT) = nullptr;
    MMRESULT (WINAPI* unprepareFn)(HWAVEOUT, LPWAVEHDR, UINT) = nullptr;
    MMRESULT (WINAPI* resetFn)(HWAVEOUT) = nullptr;
    MMRESULT (WINAPI* closeFn)(HWAVEOUT) = nullptr;
};

static WinmmWaveOutApi g_winmmWaveOut;
static std::mutex        g_voiceMutex;
static std::thread       g_voiceThread;
static std::atomic<bool> g_voiceStop{false};
static std::atomic<bool> g_voicePlaying{false};

static bool EnsureWinmmWaveOutLoaded() {
    if (g_winmmWaveOut.initAttempted) {
        return g_winmmWaveOut.openFn != nullptr;
    }
    g_winmmWaveOut.initAttempted = true;
    HMODULE mod = LoadLibraryW(L"winmm.dll");
    if (mod == nullptr) return false;
    g_winmmWaveOut.mod = mod;
    g_winmmWaveOut.openFn      = reinterpret_cast<decltype(g_winmmWaveOut.openFn)>(GetProcAddress(mod, "waveOutOpen"));
    g_winmmWaveOut.prepareFn   = reinterpret_cast<decltype(g_winmmWaveOut.prepareFn)>(GetProcAddress(mod, "waveOutPrepareHeader"));
    g_winmmWaveOut.writeFn     = reinterpret_cast<decltype(g_winmmWaveOut.writeFn)>(GetProcAddress(mod, "waveOutWrite"));
    g_winmmWaveOut.unprepareFn = reinterpret_cast<decltype(g_winmmWaveOut.unprepareFn)>(GetProcAddress(mod, "waveOutUnprepareHeader"));
    g_winmmWaveOut.resetFn     = reinterpret_cast<decltype(g_winmmWaveOut.resetFn)>(GetProcAddress(mod, "waveOutReset"));
    g_winmmWaveOut.closeFn     = reinterpret_cast<decltype(g_winmmWaveOut.closeFn)>(GetProcAddress(mod, "waveOutClose"));
    if (g_winmmWaveOut.openFn == nullptr ||
        g_winmmWaveOut.prepareFn == nullptr ||
        g_winmmWaveOut.writeFn == nullptr ||
        g_winmmWaveOut.unprepareFn == nullptr ||
        g_winmmWaveOut.resetFn == nullptr ||
        g_winmmWaveOut.closeFn == nullptr) {
        g_winmmWaveOut.openFn = nullptr;
        return false;
    }
    return true;
}

static bool IsSafeCueFileName(const char* cueName) {
    if (cueName == nullptr || cueName[0] == '\0') return false;
    for (const char* p = cueName; *p != '\0'; ++p) {
        char c = *p;
        if (c == '/' || c == '\\' || c == ':') return false;
        if (c == '.' && p[1] == '.') return false;
    }
    return true;
}

static bool DecodeLooseVoiceFile(
    const std::wstring& path, int extKind,
    std::vector<int16_t>* outPcm, uint32_t* outRate, uint16_t* outCh
) {
    outPcm->clear();
    *outRate = 0;
    *outCh   = 0;

    uint32_t rate = 0;
    uint32_t ch   = 0;
    std::vector<int16_t> raw;

    if (extKind == 0) {
        drwav wav{};
        if (!drwav_init_file_w(&wav, path.c_str(), nullptr)) return false;
        rate = wav.sampleRate;
        ch   = wav.channels;
        if (rate < 8000u || rate > 192000u || ch == 0u || ch > 8u) {
            drwav_uninit(&wav);
            return false;
        }
        uint64_t maxFrames = static_cast<uint64_t>(rate) * 30u;
        uint64_t capFrames = (wav.totalPCMFrameCount > 0 && wav.totalPCMFrameCount < maxFrames)
            ? wav.totalPCMFrameCount
            : maxFrames;
        raw.resize(static_cast<size_t>(capFrames) * ch);
        drwav_uint64 got = drwav_read_pcm_frames_s16(&wav, capFrames, raw.data());
        drwav_uninit(&wav);
        raw.resize(static_cast<size_t>(got) * ch);
    } else if (extKind == 1) {
        drmp3 mp3{};
        if (!drmp3_init_file_w(&mp3, path.c_str(), nullptr)) return false;
        rate = mp3.sampleRate;
        ch   = mp3.channels;
        if (rate < 8000u || rate > 192000u || ch == 0u || ch > 8u) {
            drmp3_uninit(&mp3);
            return false;
        }
        uint64_t maxFrames = static_cast<uint64_t>(rate) * 30u;
        constexpr uint64_t kChunk = 4096u;
        raw.reserve(static_cast<size_t>((std::min)(maxFrames, static_cast<uint64_t>(rate) * 4u)) * ch);
        std::vector<int16_t> tmp(static_cast<size_t>(kChunk) * ch);
        uint64_t totalFrames = 0;
        while (totalFrames < maxFrames) {
            uint64_t toRead = (std::min)(kChunk, maxFrames - totalFrames);
            drmp3_uint64 got = drmp3_read_pcm_frames_s16(&mp3, toRead, tmp.data());
            if (got == 0) break;
            raw.insert(raw.end(), tmp.data(), tmp.data() + static_cast<size_t>(got) * ch);
            totalFrames += got;
        }
        drmp3_uninit(&mp3);
    } else if (extKind == 2) {
        drflac* flac = drflac_open_file_w(path.c_str(), nullptr);
        if (flac == nullptr) return false;
        rate = flac->sampleRate;
        ch   = flac->channels;
        if (rate < 8000u || rate > 192000u || ch == 0u || ch > 8u) {
            drflac_close(flac);
            return false;
        }
        uint64_t maxFrames = static_cast<uint64_t>(rate) * 30u;
        constexpr uint64_t kChunk = 4096u;
        raw.reserve(static_cast<size_t>((std::min)(maxFrames, static_cast<uint64_t>(rate) * 4u)) * ch);
        std::vector<int16_t> tmp(static_cast<size_t>(kChunk) * ch);
        uint64_t totalFrames = 0;
        while (totalFrames < maxFrames) {
            uint64_t toRead = (std::min)(kChunk, maxFrames - totalFrames);
            drflac_uint64 got = drflac_read_pcm_frames_s16(flac, toRead, tmp.data());
            if (got == 0) break;
            raw.insert(raw.end(), tmp.data(), tmp.data() + static_cast<size_t>(got) * ch);
            totalFrames += got;
        }
        drflac_close(flac);
    } else {
        return false;
    }

    if (raw.empty()) return false;

    if (ch > 2u) {
        size_t frames = raw.size() / ch;
        outPcm->resize(frames * 2u);
        for (size_t f = 0; f < frames; ++f) {
            (*outPcm)[f * 2u + 0u] = raw[f * ch + 0u];
            (*outPcm)[f * 2u + 1u] = raw[f * ch + 1u];
        }
        *outCh = 2u;
    } else {
        *outPcm = std::move(raw);
        *outCh  = static_cast<uint16_t>(ch);
    }
    *outRate = rate;
    return true;
}

static float QueryLiveSfxGain() {
    // Vanilla XACT3 levelsfx_* cues in audio/sfx.xsb use volByte=90 (-11.94 dB = 0.2529x linear).
    constexpr float kVanillaXactSfxBaseGain = 0.2529f;
    if (IsGameAudioMutedByFocus()) return 0.0f;
    const uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return kVanillaXactSfxBaseGain;
    int32_t vol = std::clamp(*reinterpret_cast<const int32_t*>(sm + 0x2b0), 0, 100);
    return kVanillaXactSfxBaseGain * (static_cast<float>(vol) / 100.0f);
}

struct CachedLooseVoice {
    bool                 found      = false;
    std::vector<int16_t> pcm;
    uint32_t             sampleRate = 0;
    uint16_t             channels   = 0;
};

static HANDLE g_voiceStopEvent = nullptr;
static std::unordered_map<std::string, std::shared_ptr<const CachedLooseVoice>> g_looseVoiceCache;

static HANDLE EnsureVoiceStopEventLocked() {
    if (g_voiceStopEvent == nullptr) {
        g_voiceStopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    }
    return g_voiceStopEvent;
}

static void StopCustomLevelVoice() {
    std::lock_guard<std::mutex> lock(g_voiceMutex);
    g_voiceStop.store(true, std::memory_order_release);
    if (g_voiceStopEvent != nullptr) {
        SetEvent(g_voiceStopEvent);
    }
    if (g_voiceThread.joinable()) {
        g_voiceThread.join();
    }
    g_voicePlaying.store(false, std::memory_order_release);
}

static void VoicePlaybackWorker(std::shared_ptr<const CachedLooseVoice> voice, HANDLE hStopEvent) {
    struct PlayingResetGuard {
        ~PlayingResetGuard() {
            g_voicePlaying.store(false, std::memory_order_release);
        }
    } guard;

    if (!voice || voice->pcm.empty() || voice->channels == 0) return;
    const std::vector<int16_t>& pcm = voice->pcm;
    const uint32_t sampleRate = voice->sampleRate;
    const uint16_t channels = voice->channels;

    HANDLE hEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (hEvent == nullptr) return;

    WAVEFORMATEX wfx{};
    wfx.wFormatTag      = WAVE_FORMAT_PCM;
    wfx.nChannels       = channels;
    wfx.nSamplesPerSec  = sampleRate;
    wfx.wBitsPerSample  = 16;
    wfx.nBlockAlign     = static_cast<WORD>(channels * 2u);
    wfx.nAvgBytesPerSec = sampleRate * wfx.nBlockAlign;

    HWAVEOUT hwo = nullptr;
    if (g_winmmWaveOut.openFn(&hwo, WAVE_MAPPER, &wfx, reinterpret_cast<DWORD_PTR>(hEvent), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        CloseHandle(hEvent);
        return;
    }

    const size_t totalFrames = pcm.size() / channels;
    const size_t chunkFrames = std::clamp<size_t>(sampleRate / 20u, 256u, 8192u);
    std::vector<int16_t> buf0(chunkFrames * channels);
    std::vector<int16_t> buf1(chunkFrames * channels);

    WAVEHDR hdr[2]{};
    bool prepared[2] = {false, false};
    bool inFlight[2] = {false, false};
    std::vector<int16_t>* bufs[2] = {&buf0, &buf1};

    size_t frameCursor = 0;

    auto submitSlot = [&](int slot) -> bool {
        if (g_voiceStop.load(std::memory_order_acquire) || frameCursor >= totalFrames) {
            return false;
        }
        size_t nFrames = (std::min)(chunkFrames, totalFrames - frameCursor);
        size_t nSamples = nFrames * channels;
        const float gain = QueryLiveSfxGain();
        const int16_t* src = pcm.data() + frameCursor * channels;
        int16_t* dst = bufs[slot]->data();
        if (gain >= 0.999f) {
            std::memcpy(dst, src, nSamples * sizeof(int16_t));
        } else if (gain <= 0.001f) {
            std::memset(dst, 0, nSamples * sizeof(int16_t));
        } else {
            for (size_t i = 0; i < nSamples; ++i) {
                float scaled = static_cast<float>(src[i]) * gain;
                int32_t s = static_cast<int32_t>(scaled + ((scaled >= 0.0f) ? 0.5f : -0.5f));
                dst[i] = static_cast<int16_t>(std::clamp<int32_t>(s, -32768, 32767));
            }
        }
        frameCursor += nFrames;

        const DWORD bytesNeeded = static_cast<DWORD>(nSamples * sizeof(int16_t));
        if (!prepared[slot] || hdr[slot].dwBufferLength != bytesNeeded) {
            if (prepared[slot]) {
                g_winmmWaveOut.unprepareFn(hwo, &hdr[slot], sizeof(WAVEHDR));
                prepared[slot] = false;
            }
            std::memset(&hdr[slot], 0, sizeof(WAVEHDR));
            hdr[slot].lpData         = reinterpret_cast<LPSTR>(dst);
            hdr[slot].dwBufferLength = bytesNeeded;
            if (g_winmmWaveOut.prepareFn(hwo, &hdr[slot], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
                return false;
            }
            prepared[slot] = true;
        } else {
            hdr[slot].dwFlags &= ~WHDR_DONE;
        }
        if (g_winmmWaveOut.writeFn(hwo, &hdr[slot], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
            g_winmmWaveOut.unprepareFn(hwo, &hdr[slot], sizeof(WAVEHDR));
            prepared[slot] = false;
            return false;
        }
        inFlight[slot] = true;
        return true;
    };

    submitSlot(0);
    submitSlot(1);

    HANDLE waitHandles[2] = {hEvent, hStopEvent};
    DWORD waitCount = (hStopEvent != nullptr) ? 2u : 1u;

    while ((inFlight[0] || inFlight[1])) {
        if (g_voiceStop.load(std::memory_order_acquire)) {
            g_winmmWaveOut.resetFn(hwo);
            break;
        }
        for (int s = 0; s < 2; ++s) {
            if (inFlight[s] && (hdr[s].dwFlags & WHDR_DONE) != 0) {
                inFlight[s] = false;
                if (!g_voiceStop.load(std::memory_order_acquire)) {
                    submitSlot(s);
                }
            }
        }
        if (!inFlight[0] && !inFlight[1]) break;
        WaitForMultipleObjects(waitCount, waitHandles, FALSE, 25);
    }

    for (int s = 0; s < 2; ++s) {
        if (prepared[s]) {
            g_winmmWaveOut.unprepareFn(hwo, &hdr[s], sizeof(WAVEHDR));
            prepared[s] = false;
        }
    }
    g_winmmWaveOut.closeFn(hwo);
    CloseHandle(hEvent);
}

static void TryPlayLooseLevelVoice(const char* cueName) {
    if (!IsSafeCueFileName(cueName) || !EnsureWinmmWaveOutLoaded()) return;

    std::string cacheKey(cueName);
    for (char& ch : cacheKey) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }

    std::shared_ptr<const CachedLooseVoice> cached;
    {
        auto it = g_looseVoiceCache.find(cacheKey);
        if (it != g_looseVoiceCache.end()) {
            cached = it->second;
        }
    }

    if (!cached) {
        const std::wstring& exeDir = GetExeDirW();
        std::vector<std::wstring> stems;
        stems.reserve(2);
        stems.push_back(exeDir + L"\\sfx\\" + Utf8ToWide(cueName));
        if (_strnicmp(cueName, "levelsfx_", 9) == 0 && cueName[9] != '\0') {
            stems.push_back(exeDir + L"\\sfx\\" + Utf8ToWide(cueName + 9));
        }

        static const wchar_t* const kExts[3] = {L".wav", L".mp3", L".flac"};
        auto entry = std::make_shared<CachedLooseVoice>();
        for (const auto& stem : stems) {
            for (int k = 0; k < 3; ++k) {
                std::wstring fullPath = stem + kExts[k];
                DWORD attrs = GetFileAttributesW(fullPath.c_str());
                if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                    continue;
                }
                if (DecodeLooseVoiceFile(fullPath, k, &entry->pcm, &entry->sampleRate, &entry->channels) && !entry->pcm.empty()) {
                    entry->found = true;
                    break;
                }
            }
            if (entry->found) break;
        }
        // Keep cache bounded so custom packs with many voices never bloat RAM.
        if (g_looseVoiceCache.size() >= 16u) {
            g_looseVoiceCache.clear();
        }
        g_looseVoiceCache.emplace(std::move(cacheKey), entry);
        cached = std::move(entry);
    }

    if (!cached || !cached->found || cached->pcm.empty()) return;

    StopCustomLevelVoice();
    std::lock_guard<std::mutex> lock(g_voiceMutex);
    HANDLE hStop = EnsureVoiceStopEventLocked();
    if (hStop != nullptr) {
        ResetEvent(hStop);
    }
    g_voiceStop.store(false, std::memory_order_release);
    g_voicePlaying.store(true, std::memory_order_release);
    g_voiceThread = std::thread(VoicePlaybackWorker, std::move(cached), hStop);
}

static SharedCuePtr* __cdecl PlayCueInstance_Impl(
    uint8_t* ap, SharedCuePtr* outPtr, const EdgeString* cueName
) {
    StopCustomLevelVoice();
    if (outPtr == nullptr) return nullptr;
    outPtr->ptr = nullptr;
    outPtr->ref = nullptr;

    if (ap != nullptr && cueName != nullptr) {
        void* soundSys = *reinterpret_cast<void**>(ap + 0xc);
        if (soundSys != nullptr) {
            void** vt = *reinterpret_cast<void***>(soundSys);
            using PlayCueFn = void(__thiscall*)(void*, SharedCuePtr*, const EdgeString*);
            reinterpret_cast<PlayCueFn>(vt[0x0c / 4])(soundSys, outPtr, cueName);
        }
        if (outPtr->ptr == nullptr && !IsGraphicsPreviewActive()) {
            TryPlayLooseLevelVoice(cueName->c_str());
        }
    }
    return outPtr;
}

static uint8_t __cdecl IsCustomLevelVoicePlaying_Impl() {
    return g_voicePlaying.load(std::memory_order_acquire) ? 1 : 0;
}

static void __cdecl StopCustomLevelVoice_Impl() {
    StopCustomLevelVoice();
}

static void __declspec(naked) hk_audioPlayCueInstance() {
    __asm {
        push DWORD PTR [esp + 8] // cueName
        push DWORD PTR [esp + 8] // outPtr
        push ecx                 // AudioPlayer*
        call PlayCueInstance_Impl
        add esp, 12
        ret 8
    }
}

static void __declspec(naked) hk_levelIsVoiceDone() {
    __asm {
        push ecx
        call IsCustomLevelVoicePlaying_Impl
        pop ecx
        test al, al
        jz lv_vanilla
        xor eax, eax
        ret
    lv_vanilla:
        mov ecx, DWORD PTR [ecx + 0x9c]
        mov eax, 0x474906
        jmp eax
    }
}

static void __declspec(naked) hk_audioPlayerShutdown() {
    __asm {
        call StopCustomLevelVoice_Impl
        mov ecx, DWORD PTR ds:[0x5f903c]
        mov eax, 0x4746f6
        jmp eax
    }
}

} // namespace

} // namespace edgemod

void RegisterCustomSfxPlayer() {
    using namespace edgemod;

    // 5. Loose sfx/ level name voice fallback (0x474090, 0x474900, 0x4746f0)
    static const uint8_t exPlayCue[7] = {0x55, 0x8b, 0xec, 0x83, 0x79, 0x0c, 0x00};
    RegRelJmp(0x474090, exPlayCue, sizeof(exPlayCue), sizeof(exPlayCue), &hk_audioPlayCueInstance, 0x90);

    static const uint8_t exVoiceDone[6] = {0x8b, 0x89, 0x9c, 0x00, 0x00, 0x00};
    RegRelJmp(0x474900, exVoiceDone, sizeof(exVoiceDone), sizeof(exVoiceDone), &hk_levelIsVoiceDone, 0x90);

    static const uint8_t exApShut[6] = {0x8b, 0x0d, 0x3c, 0x90, 0x5f, 0x00};
    RegRelJmp(0x4746f0, exApShut, sizeof(exApShut), sizeof(exApShut), &hk_audioPlayerShutdown, 0x90);
}
