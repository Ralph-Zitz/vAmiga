// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <memory>
#include <vector>

namespace vamiga { class VAmiga; }
struct SDL_AudioStream;

enum class Sound { INSERT, EJECT, STEP, MOVE };

/* Streams the emulator's audio to the default output device. SDL pulls the
 * samples from its own audio thread, directly out of the core's ring buffer.
 * The sounds of the disk drives are mixed in there, too.
 */
class AudioOutput {

    struct Voice {
        const std::vector<float> *samples;
        size_t position;
        float left, right;
    };

    std::shared_ptr<vamiga::VAmiga> emu;
    SDL_AudioStream *stream = nullptr;
    std::vector<float> sounds[4];           // Mono samples at the device's rate
    std::vector<Voice> voices;              // Protected by the lock of the stream

public:

    explicit AudioOutput(std::shared_ptr<vamiga::VAmiga> emu);
    ~AudioOutput();

    bool isOpen() const { return stream != nullptr; }

    // Volume: 0 to 100, pan: 0 to 400 (like in the options of the core)
    void play(Sound sound, int volume, int pan);

    // Called on the audio thread
    void feed(int bytes);

    // Reads an AIFF file with 16-bit samples and converts it to mono
    static std::vector<float> readAiff(const std::vector<unsigned char> &data, double &rate);
};
