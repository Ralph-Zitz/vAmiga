// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <memory>

namespace vamiga { class VAmiga; }
struct SDL_AudioStream;

/* Streams the emulator's audio to the default output device. SDL pulls the
 * samples from its own audio thread, directly out of the core's ring buffer.
 */
class AudioOutput {

    std::shared_ptr<vamiga::VAmiga> emu;
    SDL_AudioStream *stream = nullptr;

public:

    explicit AudioOutput(std::shared_ptr<vamiga::VAmiga> emu);
    ~AudioOutput();

    bool isOpen() const { return stream != nullptr; }
};
