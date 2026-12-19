// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>

namespace vamiga { class VAmiga; }

// A picture computed by the emulator. The pixels belong to the emulator
struct Frame {

    const std::uint32_t *pixels = nullptr;
    const std::uint32_t *xray = nullptr;    // Output of the DMA debugger
    long nr = -1;
    bool lof = true, prevlof = true;        // Long frame flags of this and the previous frame
};

/* Connects the emulator with the renderer.
 *
 * The emulator computes a frame if it is due and somebody wakes it up. If this
 * was left to the renderer, unsteady redraws would cause the emulator to compute
 * no frame at one time, and two at another, with one of them never being seen.
 * Therefore, a thread wakes up the emulator at a steady pace. It also collects
 * the finished frames, so that the renderer can show all of them in order.
 *
 * Pixels are not copied. The emulator writes into a ring of eight textures, which
 * means that a finished frame stays intact while the next six are computed.
 */
class FrameSource {

    std::shared_ptr<vamiga::VAmiga> emu;
    std::thread thread;

    // Protects the queue and the variables for stopping the thread. It is never
    // held while the emulator is computing
    std::mutex mutex;
    std::condition_variable condition;
    bool stopping = false;
    std::array<Frame, 2> queue;
    int count = 0;
    long lastNr = -1;

    std::atomic<bool> direct { false };     // Bypass the queue
    std::atomic<bool> vsync { false };      // The renderer sets the pace
    std::atomic<int> capacity { 2 };
    std::atomic<std::int64_t> lastRequest { 0 };

public:

    explicit FrameSource(std::shared_ptr<vamiga::VAmiga> emu);
    ~FrameSource();

    /* Adapts to the settings. 'emulated' and 'displayed' are the frame rates of
     * the Amiga and of the monitor.
     */
    void configure(bool vsync, int runAhead, double emulated, double displayed);

    /* Hands over the next frame (called by the renderer once per redraw). If there
     * is a new one, 'consume' is called with it. The pixels must not be used later.
     */
    template <typename Consumer> bool next(Consumer consume)
    {
        Frame frame;
        const bool locked = begin(frame);
        const bool fresh = frame.pixels != nullptr;
        if (fresh) consume(frame);
        end(locked);
        return fresh;
    }

    // Indicates if new frames are to be expected
    bool isActive() const;

private:

    bool begin(Frame &frame);
    void end(bool locked);
    Frame latest() const;
    void collect();
    void run();
};
