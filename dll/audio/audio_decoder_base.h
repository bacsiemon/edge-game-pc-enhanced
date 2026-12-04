#pragma once

#include "config/mod_state.h"
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>

namespace edgemod {

// Virtual base layout matching edge.exe OggDecoder vtable (0x580c5c)
struct EdgeAudioDecoder {
    virtual ~EdgeAudioDecoder() = default;                                                                                              // +0x00
    virtual uint32_t getChannelCount() = 0;                                                                                             // +0x04
    virtual uint32_t getSampleRate() = 0;                                                                                               // +0x08
    virtual uint32_t getSampleSizeBits() { return 32u; }                                                                                // +0x0c
    virtual uint32_t getFrameCount() { return 0u; }                                                                                     // +0x10
    virtual uint32_t getExtra() { return 0u; }                                                                                          // +0x14
    virtual uint32_t decodeDeinterleaved(uint32_t sampleType, void** ppChannels, uint32_t channels, uint32_t frames, uint32_t offset); // +0x18
    virtual uint32_t decodeInterleaved(uint32_t sampleType, void* pBuffer, uint32_t channels, uint32_t frames, uint32_t offset);       // +0x1c
    virtual bool     rewind();                                                                                                          // +0x20

protected:
    virtual uint32_t decodeFloatFrames(float* dstInterleaved, uint32_t frames) = 0;
    virtual uint32_t sourceChannels() const = 0;
    virtual bool     rewindStream() = 0;

    bool m_decodedAnySinceRewind = false;
    std::vector<float> m_scratch;
};

const std::string& GetExeDirForDecoders();
bool               FileExistsA(const char* path);
std::string        ResolveFullDiskPath(const std::string& path);

// MIDI synthesizer decoder factory (audio/midi_synth.cpp)
void* CreateMidiMusicDecoder(const char* fullPath, const char* soundFontPath, float soundFontGainDb);

} // namespace edgemod
