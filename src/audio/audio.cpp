#include "audio/audio.hpp"
#include "math/math_util.hpp"
#include <cstring>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#endif

namespace dino {

namespace {

// Compact MIDI-note frequency lookup (C3=48 .. C6=84), 0 = rest
constexpr uint16_t kNoteHz[37] = {
    131, 139, 147, 156, 165, 175, 185, 196, 208, 220, 233, 247, // C3..B3 (0..11)
    262, 277, 294, 311, 330, 349, 370, 392, 415, 440, 466, 494, // C4..B4 (12..23)
    523, 554, 587, 622, 659, 698, 740, 784, 831, 880, 932, 988, // C5..B5 (24..35)
    1047                                                        // C6     (36)
};

// 6 catchy 16-step chiptune melodies (0 = rest, 1..37 = index+1 into kNoteHz)
constexpr uint8_t kLeadTracks[6][16] = {
    // 0: Green Meadow (bright Mario-style bounce)
    {25,29,32,29, 34,0,32,0, 29,27,25,27, 29,0,25,0},
    // 1: Shallow Waterway (gentle aquatic waltz)
    {25,28,32,35, 32,28,25,0, 23,28,30,35, 30,28,23,0},
    // 2: Inverted Corridor (mysterious crystalline arpeggio)
    {22,25,29,34, 32,29,25,22, 20,24,29,32, 34,0,29,0},
    // 3: Tidal Mine (rhythmic cavern groove)
    {18,0,21,25, 24,0,21,18, 16,0,20,23, 21,0,18,0},
    // 4: Final Tower (heroic dino summit anthem)
    {25,25,32,34, 35,34,32,29, 32,34,37,35, 34,32,29,0},
    // 5: Title Screen (cheerful upbeat dino theme)
    {25,29,32,37, 34,32,29,0, 27,30,34,32, 29,27,25,0}
};

constexpr uint8_t kBassTracks[6][16] = {
    {13,0,8,0,  10,0,8,0,  6,0,8,0,  13,0,8,0},
    {13,0,0,8,  10,0,0,6,  11,0,0,6, 8,0,0,13},
    {10,0,10,0, 8,0,8,0,   6,0,6,0,  10,0,8,0},
    {6,0,6,8,   9,0,8,6,   4,0,4,8,  6,0,4,0},
    {13,13,8,8, 10,10,6,6, 8,8,10,10,13,0,8,0},
    {13,0,8,0,  10,0,6,0,  8,0,10,0, 13,0,8,0}
};

} // namespace

bool AudioSystem::Init() noexcept {
    std::memset(hdrStorage_, 0, sizeof(hdrStorage_));
    std::memset(pcmBufs_, 0, sizeof(pcmBufs_));
    for (int i = 0; i < MAX_VOICES; ++i) voices_[i].active = false;
    initialized_ = false;

#ifdef _WIN32
    static_assert(sizeof(WAVEHDR) <= 64, "WAVEHDR storage too small");
    WAVEFORMATEX wfx = {};
    wfx.wFormatTag      = WAVE_FORMAT_PCM;
    wfx.nChannels       = 1;
    wfx.nSamplesPerSec  = SAMPLE_RATE;
    wfx.wBitsPerSample  = 16;
    wfx.nBlockAlign     = 2;
    wfx.nAvgBytesPerSec = SAMPLE_RATE * 2;

    HWAVEOUT hwo = nullptr;
    if (waveOutOpen(&hwo, WAVE_MAPPER, &wfx, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        return false; // Gracefully degrade to silent mode on headless/no-audio machines!
    }
    hWaveOut_ = static_cast<void*>(hwo);
    WAVEHDR* hdrs = reinterpret_cast<WAVEHDR*>(hdrStorage_);
    for (int i = 0; i < NUM_BUFS; ++i) {
        hdrs[i].lpData = reinterpret_cast<LPSTR>(pcmBufs_[i]);
        hdrs[i].dwBufferLength = BUF_SAMPLES * sizeof(int16_t);
        waveOutPrepareHeader(hwo, &hdrs[i], sizeof(WAVEHDR));
        waveOutWrite(hwo, &hdrs[i], sizeof(WAVEHDR));
    }
    initialized_ = true;
#endif
    return initialized_;
}

void AudioSystem::Shutdown() noexcept {
#ifdef _WIN32
    if (initialized_ && hWaveOut_) {
        HWAVEOUT hwo = static_cast<HWAVEOUT>(hWaveOut_);
        waveOutReset(hwo);
        WAVEHDR* hdrs = reinterpret_cast<WAVEHDR*>(hdrStorage_);
        for (int i = 0; i < NUM_BUFS; ++i) {
            waveOutUnprepareHeader(hwo, &hdrs[i], sizeof(WAVEHDR));
        }
        waveOutClose(hwo);
    }
#endif
    hWaveOut_ = nullptr;
    initialized_ = false;
}

void AudioSystem::SetMuted(bool muted) noexcept {
    muted_ = muted;
}

void AudioSystem::SetTrack(int trackId) noexcept {
    if (trackId < -1 || trackId > 5) trackId = -1;
    targetTrack_ = trackId;
    // Notice we DO NOT abruptly reset waveOut or phases here — fadeGain_ smoothly ramps down
    // to 0, switches track cleanly at zero-crossing, then ramps back up -> ZERO pop (FR-23)!
}

void AudioSystem::PlaySfx(SfxId id) noexcept {
    if (muted_) return;
    // Pick free voice or steal oldest
    int slot = 0;
    int minRem = 0x7FFFFFFF;
    for (int i = 0; i < MAX_VOICES; ++i) {
        if (!voices_[i].active) { slot = i; break; }
        if (voices_[i].remain < minRem) { minRem = voices_[i].remain; slot = i; }
    }
    SfxVoice& v = voices_[slot];
    v.active = true;
    v.phase  = 0;

    switch (id) {
        case SFX_JUMP:        v.freqHz = 280; v.slideHz = +420; v.total = 2600; v.wave = 0; v.vol = 68; break;
        case SFX_STOMP:       v.freqHz = 360; v.slideHz = -220; v.total = 2200; v.wave = 2; v.vol = 80; break;
        case SFX_STOMP_COMBO: v.freqHz = 520; v.slideHz = +380; v.total = 2800; v.wave = 0; v.vol = 82; break;
        case SFX_GEM:         v.freqHz = 780; v.slideHz = +440; v.total = 2400; v.wave = 0; v.vol = 66; break;
        case SFX_BRICK_BREAK: v.freqHz = 220; v.slideHz = -160; v.total = 2600; v.wave = 2; v.vol = 82; break;
        case SFX_SWITCH:      v.freqHz = 440; v.slideHz = +520; v.total = 3600; v.wave = 0; v.vol = 78; break;
        case SFX_FLIP:        v.freqHz = 320; v.slideHz = +640; v.total = 3200; v.wave = 1; v.vol = 84; break;
        case SFX_SPLASH:      v.freqHz = 300; v.slideHz = -180; v.total = 2400; v.wave = 2; v.vol = 58; break;
        case SFX_BUBBLE:      v.freqHz = 480; v.slideHz = +520; v.total = 2200; v.wave = 1; v.vol = 70; break;
        case SFX_CHECKPOINT:  v.freqHz = 523; v.slideHz = +480; v.total = 4800; v.wave = 0; v.vol = 78; break;
        case SFX_HURT:        v.freqHz = 240; v.slideHz = -190; v.total = 4400; v.wave = 2; v.vol = 88; break;
        case SFX_WIN:         v.freqHz = 523; v.slideHz = +523; v.total = 7200; v.wave = 0; v.vol = 82; break;
        case SFX_SELECT:      v.freqHz = 620; v.slideHz = +180; v.total = 1300; v.wave = 0; v.vol = 56; break;
    }
    v.remain = v.total;
}

void AudioSystem::RenderBuffer(int16_t* out, int count) noexcept {
    constexpr int SAMPLES_PER_STEP = SAMPLE_RATE / 6; // ~166 ms per 16th-beat note

    for (int s = 0; s < count; ++s) {
        // Smooth anti-pop fade ramp between tracks or mute toggle (FR-23)
        const bool needDown = muted_ || (currentTrack_ != targetTrack_) || (targetTrack_ < 0);
        if (needDown) {
            fadeGain_ -= 0.0025f;
            if (fadeGain_ <= 0.0f) {
                fadeGain_ = 0.0f;
                if (currentTrack_ != targetTrack_) {
                    currentTrack_ = targetTrack_;
                    bgmStepIdx_ = 0;
                    bgmStepSample_ = 0;
                    bgmLeadPhase_ = 0;
                    bgmBassPhase_ = 0;
                }
            }
        } else {
            if (fadeGain_ < 1.0f) {
                fadeGain_ += 0.0025f;
                if (fadeGain_ > 1.0f) fadeGain_ = 1.0f;
            }
        }

        int32_t mix = 0;

        // 1. Lightweight 2-channel chiptune BGM (Lead square + Bass triangle)
        if (currentTrack_ >= 0 && currentTrack_ < 6 && fadeGain_ > 0.001f) {
            if (++bgmStepSample_ >= SAMPLES_PER_STEP) {
                bgmStepSample_ = 0;
                bgmStepIdx_ = (bgmStepIdx_ + 1) & 15;
            }
            uint8_t ln = kLeadTracks[currentTrack_][bgmStepIdx_];
            uint8_t bn = kBassTracks[currentTrack_][bgmStepIdx_];

            // Gentle note envelope to keep chiptune pleasant & non-fatiguing
            int env = 256 - ((bgmStepSample_ * 180) / SAMPLES_PER_STEP);
            if (ln > 0 && ln <= 37) {
                uint32_t step = (static_cast<uint32_t>(kNoteHz[ln - 1]) << 16) / SAMPLE_RATE;
                bgmLeadPhase_ += step;
                int32_t sq = ((bgmLeadPhase_ & 0xFFFFu) < 0x4000u) ? 1400 : -1400; // 25% pulse duty
                mix += (sq * env) >> 8;
            }
            if (bn > 0 && bn <= 37) {
                uint32_t step = (static_cast<uint32_t>(kNoteHz[bn - 1]) << 16) / SAMPLE_RATE;
                bgmBassPhase_ += step;
                int32_t p = static_cast<int32_t>((bgmBassPhase_ >> 8) & 0xFFu);
                int32_t tri = (p < 128) ? (p * 24 - 1536) : ((255 - p) * 24 - 1536);
                mix += (tri * env) >> 8;
            }
            mix = static_cast<int32_t>(static_cast<float>(mix) * fadeGain_);
        }

        // 2. SFX Voices
        if (!muted_) {
            for (int v = 0; v < MAX_VOICES; ++v) {
                SfxVoice& sv = voices_[v];
                if (!sv.active) continue;
                int32_t elapsed = sv.total - sv.remain;
                int32_t curHz = static_cast<int32_t>(sv.freqHz) + (sv.slideHz * elapsed) / sv.total;
                if (curHz < 40) curHz = 40;
                uint32_t step = (static_cast<uint32_t>(curHz) << 16) / SAMPLE_RATE;
                sv.phase += step;

                int32_t sample = 0;
                if (sv.wave == 0) {
                    sample = ((sv.phase & 0xFFFFu) < 0x8000u) ? 4096 : -4096;
                } else if (sv.wave == 1) {
                    int32_t p = static_cast<int32_t>((sv.phase >> 8) & 0xFFu);
                    sample = (p < 128) ? (p * 64 - 4096) : ((255 - p) * 64 - 4096);
                } else {
                    // 16-bit LFSR noise stepped by frequency
                    if ((sv.phase & 0xF000u) < step) {
                        uint32_t bit = ((lfsr_ >> 0) ^ (lfsr_ >> 2) ^ (lfsr_ >> 3) ^ (lfsr_ >> 5)) & 1u;
                        lfsr_ = (lfsr_ >> 1) | (bit << 15);
                    }
                    sample = (lfsr_ & 1u) ? 3600 : -3600;
                }
                // Linear decay envelope (smooth fade-in over first 32 samples, fade-out to zero)
                int32_t env = (sv.remain * 256) / sv.total;
                if (elapsed < 32) env = (env * elapsed) >> 5;
                mix += ((sample * env) >> 8) * sv.vol / 100;

                if (--sv.remain <= 0) sv.active = false;
            }
        }

        out[s] = static_cast<int16_t>(Clamp(mix, -28000, 28000));
    }
}

void AudioSystem::Pump() noexcept {
#ifdef _WIN32
    if (!initialized_ || !hWaveOut_) return;
    HWAVEOUT hwo = static_cast<HWAVEOUT>(hWaveOut_);
    WAVEHDR* hdrs = reinterpret_cast<WAVEHDR*>(hdrStorage_);
    for (int i = 0; i < NUM_BUFS; ++i) {
        if (hdrs[i].dwFlags & WHDR_DONE) {
            RenderBuffer(pcmBufs_[i], BUF_SAMPLES);
            waveOutWrite(hwo, &hdrs[i], sizeof(WAVEHDR));
        }
    }
#endif
}

} // namespace dino
