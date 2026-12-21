#pragma once

#include <cstdint>
#include <cstring>
#include <string>

namespace edgemod {

inline bool EndsWithNoCase(const std::string& s, const char* suffix) {
    size_t slen = std::strlen(suffix);
    if (s.size() < slen) return false;
    return _stricmp(s.c_str() + (s.size() - slen), suffix) == 0;
}

struct MidiTuningConfig {
    std::string soundFontPath;
    bool     cubicInterp   = true;
    int      maxVoices     = 128;
    uint32_t sampleRate    = 44100u;
    bool     autoLevel     = true;
    float    targetDb      = -17.0f;
    float    gainDb        = 0.0f;
    bool     limiter       = true;
    bool     dcBlocker     = true;
    bool     modWheel      = true;
    float    modWheelCents = 50.0f;
    float    reverbLevel   = 0.18f;
    float    reverbRoom    = 0.55f;
    float    reverbDamp    = 0.55f;
    float    reverbWidth   = 0.85f;
    float    chorusLevel   = 0.12f;
    float    chorusSpeed   = 0.35f;
    float    chorusDepthMs = 2.0f;
    bool     seamlessLoop  = true;
    bool     cc111Loop     = true;
};

void SetSfxVolume(int newVol, int sfxId, bool save);
void SetMusicVolume(int newVol, int sfxId, bool save);
void SyncFocusAudioMute();
bool __cdecl IsGameAudioMutedByFocus();

void EnsureMusicPlaylistReady();
void OnMusicPlaylistChanged();
void EnsureMidiConfigReady();
MidiTuningConfig GetActiveMidiTuningConfig();
uint64_t GetMidiConfigRevision();
bool IsSupportedMusicExtension(const char* extWithDot);
std::string GetActiveSoundFontPath();
float GetActiveSoundFontGainDb();
void* CreateCustomMusicDecoder(const char* fullPath, const char* soundFontPath, float soundFontGainDb = 0.0f);

} // namespace edgemod
