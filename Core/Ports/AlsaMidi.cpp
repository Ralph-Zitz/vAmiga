// -----------------------------------------------------------------------------
// This file is part of vAmiga
//
// Licensed under the Mozilla Public License v2
//
// See https://mozilla.org/MPL/2.0 for license information
// -----------------------------------------------------------------------------

#ifdef VAMIGA_ALSA

#include "AlsaMidi.h"
#include <alsa/asoundlib.h>
#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <poll.h>
#include <string>
#include <sys/eventfd.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace {

struct Port {

    snd_seq_t *seq = nullptr;
    snd_midi_event_t *coder = nullptr;
    int nr = -1;

    // Input ports
    MIDIReadProc callback = nullptr;
    void *refCon = nullptr;
    std::thread thread;
    int wakeup = -1;

    // Output ports
    MIDIEndpointRef target = 0;

    ~Port()
    {
        if (thread.joinable()) {
            const uint64_t one = 1;
            [[maybe_unused]] auto written = write(wakeup, &one, sizeof(one));
            thread.join();
        }
        if (wakeup >= 0) close(wakeup);
        if (coder) snd_midi_event_free(coder);
        if (seq) snd_seq_close(seq);
    }

    bool open(const char *name, bool input)
    {
        if (snd_seq_open(&seq, "default", input ? SND_SEQ_OPEN_INPUT : SND_SEQ_OPEN_OUTPUT, SND_SEQ_NONBLOCK) < 0) {
            seq = nullptr;
            return false;
        }
        snd_seq_set_client_name(seq, "vAmiga");
        nr = snd_seq_create_simple_port(seq, name,
                                        input ? SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE
                                              : SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ,
                                        SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
        if (nr < 0 || snd_midi_event_new(1024, &coder) < 0) return false;

        // Each message carries its own status byte
        snd_midi_event_no_status(coder, 1);
        return true;
    }

    void deliver(const unsigned char *bytes, size_t count)
    {
        while (count > 0) {
            MIDIPacketList list {};
            auto &packet = list.packet[0];
            list.numPackets = 1;
            packet.length = UInt16(std::min(count, sizeof(packet.data)));
            std::memcpy(packet.data, bytes, packet.length);
            callback(&list, refCon, nullptr);
            bytes += packet.length;
            count -= packet.length;
        }
    }

    void receive()
    {
        std::vector<pollfd> fds(size_t(snd_seq_poll_descriptors_count(seq, POLLIN)));
        snd_seq_poll_descriptors(seq, fds.data(), unsigned(fds.size()), POLLIN);
        fds.push_back({ .fd = wakeup, .events = POLLIN, .revents = 0 });

        while (poll(fds.data(), fds.size(), -1) >= 0 || errno == EINTR) {

            if (fds.back().revents) return;
            snd_seq_event_t *event = nullptr;

            // -ENOSPC means that some events got lost
            for (int result; (result = snd_seq_event_input(seq, &event)) >= 0 || result == -ENOSPC;) {

                if (result < 0 || !event) continue;
                if (event->type == SND_SEQ_EVENT_SYSEX) {
                    deliver(static_cast<const unsigned char *>(event->data.ext.ptr), event->data.ext.len);
                    continue;
                }
                unsigned char bytes[16];
                if (const long count = snd_midi_event_decode(coder, bytes, sizeof(bytes), event); count > 0) {
                    deliver(bytes, size_t(count));
                }
            }
        }
    }
};

struct Endpoint { MIDIEndpointRef ref; std::string name; };

snd_seq_addr_t
address(MIDIEndpointRef ref)
{
    return { .client = (unsigned char)((ref - 1) >> 8), .port = (unsigned char)((ref - 1) & 0xFF) };
}

// Lists all devices that can be written to or read from
std::vector<Endpoint>
endpoints(bool output)
{
    std::vector<Endpoint> result, last;

    snd_seq_t *seq = nullptr;
    if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK) < 0) return result;

    const unsigned needed = output ? SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE
                                   : SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ;
    snd_seq_client_info_t *client;
    snd_seq_port_info_t *port;
    snd_seq_client_info_alloca(&client);
    snd_seq_port_info_alloca(&port);
    snd_seq_client_info_set_client(client, -1);

    while (snd_seq_query_next_client(seq, client) >= 0) {

        const int nr = snd_seq_client_info_get_client(client);
        const std::string clientName = snd_seq_client_info_get_name(client);

        // Skip the timer, the sound server, and all instances of the emulator
        if (nr == SND_SEQ_CLIENT_SYSTEM || clientName == "vAmiga" || clientName.starts_with("PipeWire")) continue;

        snd_seq_port_info_set_client(port, nr);
        snd_seq_port_info_set_port(port, -1);
        while (snd_seq_query_next_port(seq, port) >= 0) {

            const unsigned caps = snd_seq_port_info_get_capability(port);
            if ((caps & needed) != needed || (caps & SND_SEQ_PORT_CAP_NO_EXPORT)) continue;

            std::string name = snd_seq_port_info_get_name(port);
            if (name.find(clientName) == std::string::npos) name = clientName + ": " + name;
            const Endpoint endpoint { ((nr << 8) | snd_seq_port_info_get_port(port)) + 1, name };

            // The first device is the default one. Prefer real devices
            (clientName == "Midi Through" ? last : result).push_back(endpoint);
        }
    }
    snd_seq_close(seq);
    result.insert(result.end(), last.begin(), last.end());
    return result;
}

Port *port(MIDIPortRef ref) { return reinterpret_cast<Port *>(ref); }

}

//
// Clients and ports
//

OSStatus
MIDIClientCreate(CFStringRef, MIDINotifyProc, void *, MIDIClientRef *client)
{
    // Check if there is a sequencer at all. Each port uses its own connection
    snd_seq_t *seq = nullptr;
    if (const int error = snd_seq_open(&seq, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK); error < 0) return error;
    snd_seq_close(seq);
    *client = 1;
    return noErr;
}

OSStatus MIDIClientDispose(MIDIClientRef) { return noErr; }

OSStatus
MIDIInputPortCreate(MIDIClientRef, CFStringRef name, MIDIReadProc callback, void *refCon, MIDIPortRef *ref)
{
    auto *result = new Port;
    result->callback = callback;
    result->refCon = refCon;
    result->wakeup = eventfd(0, EFD_CLOEXEC);
    if (result->wakeup < 0 || !result->open(name, true)) { delete result; return -1; }
    result->thread = std::thread(&Port::receive, result);
    pthread_setname_np(result->thread.native_handle(), "midi");
    *ref = reinterpret_cast<MIDIPortRef>(result);
    return noErr;
}

OSStatus
MIDIOutputPortCreate(MIDIClientRef, CFStringRef name, MIDIPortRef *ref)
{
    auto *result = new Port;
    if (!result->open(name, false)) { delete result; return -1; }
    *ref = reinterpret_cast<MIDIPortRef>(result);
    return noErr;
}

OSStatus MIDIPortDispose(MIDIPortRef ref) { delete port(ref); return noErr; }

OSStatus
MIDIPortConnectSource(MIDIPortRef ref, MIDIEndpointRef source, void *)
{
    const auto addr = address(source);
    return std::min(0, snd_seq_connect_from(port(ref)->seq, port(ref)->nr, addr.client, addr.port));
}

OSStatus
MIDIPortDisconnectSource(MIDIPortRef ref, MIDIEndpointRef source)
{
    const auto addr = address(source);
    return std::min(0, snd_seq_disconnect_from(port(ref)->seq, port(ref)->nr, addr.client, addr.port));
}

//
// Devices
//

ItemCount MIDIGetNumberOfDestinations() { return endpoints(true).size(); }
ItemCount MIDIGetNumberOfSources() { return endpoints(false).size(); }

MIDIEndpointRef
MIDIGetDestination(ItemCount index)
{
    const auto list = endpoints(true);
    return index < list.size() ? list[index].ref : 0;
}

MIDIEndpointRef
MIDIGetSource(ItemCount index)
{
    const auto list = endpoints(false);
    return index < list.size() ? list[index].ref : 0;
}

OSStatus
MIDIObjectGetStringProperty(MIDIEndpointRef ref, int, CFStringRef *name)
{
    for (const bool output : { true, false }) {
        for (const auto &endpoint : endpoints(output)) {
            if (endpoint.ref == ref) { *name = strdup(endpoint.name.c_str()); return noErr; }
        }
    }
    return -1;
}

bool
CFStringGetCString(CFStringRef string, char *buffer, std::size_t size, int)
{
    snprintf(buffer, size, "%s", string);
    return true;
}

void CFRelease(CFStringRef string) { std::free(const_cast<char *>(string)); }

//
// Sending
//

MIDIPacket *
MIDIPacketListInit(MIDIPacketList *list)
{
    list->numPackets = 0;
    return list->packet;
}

MIDIPacket *
MIDIPacketListAdd(MIDIPacketList *list, std::size_t listSize, MIDIPacket *packet, uint64_t time, std::size_t length, const Byte *data)
{
    // There is never more than one packet
    if (length > sizeof(packet->data) || offsetof(MIDIPacketList, packet) + offsetof(MIDIPacket, data) + length > listSize) return nullptr;
    list->numPackets = 1;
    packet->timeStamp = time;
    packet->length = UInt16(length);
    std::memcpy(packet->data, data, length);
    return packet;
}

MIDIPacket *MIDIPacketNext(const MIDIPacket *packet) { return const_cast<MIDIPacket *>(packet) + 1; }

OSStatus
MIDISend(MIDIPortRef ref, MIDIEndpointRef destination, const MIDIPacketList *list)
{
    auto &out = *port(ref);

    // Hardware ports only work if somebody has subscribed to them
    if (out.target != destination) {

        if (out.target) {
            const auto addr = address(out.target);
            snd_seq_disconnect_to(out.seq, out.nr, addr.client, addr.port);
        }
        out.target = 0;
        const auto addr = address(destination);
        if (const int error = snd_seq_connect_to(out.seq, out.nr, addr.client, addr.port); error < 0) return error;
        out.target = destination;
    }
    for (UInt32 i = 0; i < list->numPackets; i++) {

        const auto &packet = list->packet[i];
        snd_seq_event_t event;
        snd_seq_ev_clear(&event);
        snd_midi_event_reset_encode(out.coder);

        for (long pos = 0; pos < packet.length;) {

            const long used = snd_midi_event_encode(out.coder, packet.data + pos, packet.length - pos, &event);
            if (used <= 0) break;
            pos += used;
            if (event.type == SND_SEQ_EVENT_NONE) continue;
            snd_seq_ev_set_source(&event, (unsigned char)out.nr);
            snd_seq_ev_set_subs(&event);
            snd_seq_ev_set_direct(&event);

            // A full queue is no reason to close the connection
            if (const int error = snd_seq_event_output_direct(out.seq, &event); error < 0 && error != -EAGAIN) return error;
        }
    }
    return noErr;
}

#endif
