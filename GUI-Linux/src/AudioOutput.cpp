// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include "AudioOutput.h"
#include <QtLogging>
#include <SDL3/SDL.h>
#include "VAmiga.h"
#include <algorithm>
#include <cstring>

static void SDLCALL
feed(void *userdata, SDL_AudioStream *stream, int additional, int)
{
    auto *emu = static_cast<vamiga::VAmiga *>(userdata);
    constexpr int frameSize = 2 * sizeof(float);
    float buffer[2 * 1024];

    for (int frames = (additional + frameSize - 1) / frameSize; frames > 0; ) {

        const int n = std::min(frames, 1024);
        const auto copied = int(emu->audioPort.copyInterleaved(buffer, n));

        // Output silence if the emulator did not deliver enough samples
        if (copied < n) std::memset(buffer + 2 * copied, 0, size_t(n - copied) * frameSize);

        SDL_PutAudioStreamData(stream, buffer, n * frameSize);
        frames -= n;
    }
}

AudioOutput::AudioOutput(std::shared_ptr<vamiga::VAmiga> e) : emu(std::move(e))
{
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        qWarning("Audio is unavailable: %s", SDL_GetError());
        return;
    }

    // Run the emulator at the native rate of the device to avoid resampling
    SDL_AudioSpec spec { SDL_AUDIO_F32, 2, 48000 };
    SDL_AudioSpec device;
    if (SDL_GetAudioDeviceFormat(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &device, nullptr)) {
        spec.freq = device.freq;
    }
    emu->setAsync(vamiga::Opt::HOST_SAMPLE_RATE, spec.freq);

    stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, emu.get());
    if (!stream) {
        qWarning("Failed to open the audio device: %s", SDL_GetError());
        return;
    }
    SDL_ResumeAudioStreamDevice(stream);
}

AudioOutput::~AudioOutput()
{
    // Destroying the stream waits for a running callback to return
    if (stream) SDL_DestroyAudioStream(stream);
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}
