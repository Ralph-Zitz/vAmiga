// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include "AudioOutput.h"
#include <QFile>
#include <SDL3/SDL.h>
#include "VAmiga.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>

static void SDLCALL
callback(void *userdata, SDL_AudioStream *, int additional, int)
{
    static_cast<AudioOutput *>(userdata)->feed(additional);
}

void
AudioOutput::feed(int bytes)
{
    constexpr int frameSize = 2 * sizeof(float);
    float buffer[2 * 1024];

    for (int frames = (bytes + frameSize - 1) / frameSize; frames > 0; ) {

        const int n = std::min(frames, 1024);
        const auto copied = int(emu->audioPort.copyInterleaved(buffer, n));

        // Output silence if the emulator did not deliver enough samples
        if (copied < n) std::memset(buffer + 2 * copied, 0, size_t(n - copied) * frameSize);

        for (auto &voice : voices) {
            for (int i = 0; i < n && voice.position < voice.samples->size(); i++) {
                const float sample = (*voice.samples)[voice.position++];
                buffer[2 * i] += voice.left * sample;
                buffer[2 * i + 1] += voice.right * sample;
            }
        }
        std::erase_if(voices, [](const Voice &v) { return v.position >= v.samples->size(); });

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

    const char *names[] = { "insert", "eject", "drive_head", "hdr_click" };
    for (int i = 0; i < 4; i++) {

        QFile file(QString(":/sounds/%1.aiff").arg(names[i]));
        if (!file.open(QIODevice::ReadOnly)) continue;
        const QByteArray bytes = file.readAll();
        double rate = 0;
        const auto source = readAiff({ bytes.begin(), bytes.end() }, rate);
        if (source.empty() || rate <= 0) continue;

        // Adapt the sample rate (linear interpolation is fine for clicks)
        auto &target = sounds[i];
        target.resize(size_t(double(source.size()) * spec.freq / rate));
        for (size_t j = 0; j < target.size(); j++) {
            const double pos = double(j) * rate / spec.freq;
            const auto k = std::min(size_t(pos), source.size() - 1);
            const auto next = std::min(k + 1, source.size() - 1);
            target[j] = std::lerp(source[k], source[next], float(pos - double(k)));
        }
    }
    voices.reserve(16);

    stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, callback, this);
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

void
AudioOutput::play(Sound sound, int volume, int pan)
{
    const auto &samples = sounds[int(sound)];
    if (!stream || volume <= 0 || samples.empty()) return;

    // Same formula as in the macOS app: 0 = center, 100 = right, 300 = left
    const double p = 0.5 * (std::sin(pan * std::numbers::pi / 200.0) + 1.0);
    const double v = std::min(volume, 100) / 100.0;

    SDL_LockAudioStream(stream);
    if (voices.size() < 16) {
        voices.push_back({ &samples, 0, float(v * std::min(1.0, 2.0 * (1.0 - p))), float(v * std::min(1.0, 2.0 * p)) });
    }
    SDL_UnlockAudioStream(stream);
}

std::vector<float>
AudioOutput::readAiff(const std::vector<unsigned char> &data, double &rate)
{
    const auto u16 = [&](size_t i) { return unsigned(data[i] << 8 | data[i + 1]); };
    const auto u32 = [&](size_t i) { return size_t(u16(i)) << 16 | u16(i + 2); };
    const auto tag = [&](size_t i, const char *name) { return std::memcmp(data.data() + i, name, 4) == 0; };

    std::vector<float> result;
    if (data.size() < 12 || !tag(0, "FORM") || !tag(8, "AIFF")) return result;

    size_t channels = 0, bits = 0;
    for (size_t pos = 12; pos + 8 <= data.size(); ) {

        const size_t size = u32(pos + 4), body = pos + 8;
        if (size > data.size() - body) break;

        if (tag(pos, "COMM") && size >= 18) {

            channels = u16(body);
            bits = u16(body + 6);

            // The rate is stored as an 80-bit floating-point number
            const double mantissa = double(u32(body + 10)) * 4294967296.0 + double(u32(body + 14));
            rate = std::ldexp(mantissa, int(u16(body + 8) & 0x7FFF) - 16383 - 63);

        } else if (tag(pos, "SSND") && size >= 8 && channels && bits == 16) {

            const size_t frame = 2 * channels;
            for (size_t i = body + 8 + u32(body); i + frame <= body + size; i += frame) {
                float sum = 0;
                for (size_t c = 0; c < channels; c++) sum += float(qint16(u16(i + 2 * c))) / 32768.0f;
                result.push_back(sum / float(channels));
            }
        }
        pos = body + size + (size & 1);
    }
    return result;
}
