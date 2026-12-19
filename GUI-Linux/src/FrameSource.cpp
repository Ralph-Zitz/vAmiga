// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include "FrameSource.h"
#include "VAmiga.h"
#include <chrono>
#include <pthread.h>

using namespace vamiga;
using Clock = std::chrono::steady_clock;

// A quarter of a PAL frame. A frame starts at most this much later than planned
static constexpr auto interval = std::chrono::milliseconds(5);

static std::int64_t
milliseconds()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}

FrameSource::FrameSource(std::shared_ptr<VAmiga> e) : emu(std::move(e))
{
    thread = std::thread(&FrameSource::run, this);
}

FrameSource::~FrameSource()
{
    {   std::lock_guard guard(mutex);
        stopping = true;
    }
    condition.notify_one();
    thread.join();
}

void
FrameSource::configure(bool vs, int runAhead, double emulated, double displayed)
{
    vsync = vs;

    /* The textures of the run-ahead instance come and go with the instance, and
     * the run-behind mode returns the oldest texture in the ring, which is
     * overwritten next. Hence, they must be fetched when they are needed.
     */
    direct = vs || runAhead != 0;

    // Frames only line up if the monitor is too slow. Show the latest ones then
    capacity = displayed <= 0 || emulated <= 1.01 * displayed ? 2 : 1;
}

bool
FrameSource::isActive() const
{
    return emu->isRunning() || emu->isPoweredOff();
}

Frame
FrameSource::latest() const
{
    Frame frame;
    isize nr = 0;
    frame.pixels = emu->videoPort.getTexture(&nr, &frame.lof, &frame.prevlof);
    frame.nr = long(nr);
    frame.xray = emu->videoPort.getXrayTexture();
    return frame;
}

bool
FrameSource::begin(Frame &frame)
{
    lastRequest.store(milliseconds(), std::memory_order_relaxed);

    if (direct.load(std::memory_order_relaxed)) {

        emu->videoPort.lockTexture();
        frame = latest();

        std::lock_guard guard(mutex);
        count = 0;
        if (frame.nr == lastNr) frame = {}; else lastNr = frame.nr;
        return true;
    }

    // Pick up a frame that has just been finished
    collect();

    std::lock_guard guard(mutex);
    if (count > 0) {
        frame = queue[0];
        queue[0] = queue[1];
        count--;
    }
    return false;
}

void
FrameSource::end(bool locked)
{
    if (locked) emu->videoPort.unlockTexture();
    if (vsync.load(std::memory_order_relaxed)) emu->wakeUp();
}

void
FrameSource::collect()
{
    std::lock_guard guard(mutex);

    // This lock is only held for an instant to get consistent values
    emu->videoPort.lockTexture();
    const Frame frame = latest();
    emu->videoPort.unlockTexture();

    if (frame.nr == lastNr) return;
    lastNr = frame.nr;

    // Drop the oldest frames if the renderer is too slow, or in warp mode
    const int limit = emu->isWarping() ? 1 : capacity.load(std::memory_order_relaxed);
    while (count >= limit) {
        queue[0] = queue[1];
        count--;
    }
    queue[size_t(count++)] = frame;
}

void
FrameSource::run()
{
    pthread_setname_np(pthread_self(), "pacemaker");

    auto wakeup = Clock::now();
    for (int tick = 0;; tick++) {

        // Nothing is in a hurry if the emulator is paused
        wakeup += emu->isRunning() ? interval : 4 * interval;
        if (wakeup < Clock::now()) wakeup = Clock::now();

        {   std::unique_lock guard(mutex);
            if (condition.wait_until(guard, wakeup, [this] { return stopping; })) return;
        }

        if (vsync.load(std::memory_order_relaxed)) {

            /* Each wakeup results in a frame. Step in if the renderer sleeps, which
             * happens if the window is not visible.
             */
            const bool sleeping = milliseconds() - lastRequest.load(std::memory_order_relaxed) > 100;
            if (sleeping && tick % 4 == 0) emu->wakeUp();
            continue;
        }
        if (!direct.load(std::memory_order_relaxed)) collect();
        emu->wakeUp();
    }
}
