// -----------------------------------------------------------------------------
// This file is part of vAmiga
//
// Licensed under the Mozilla Public License v2
//
// See https://mozilla.org/MPL/2.0 for license information
// -----------------------------------------------------------------------------

#pragma once

#include <cstddef>
#include <cstdint>

/* MIDI for Linux. This file declares the small part of Apple's CoreMIDI API
 * that is used by class MidiManager. It is implemented on top of the ALSA
 * sequencer, which means that MidiManager is the same on both systems.
 */

using OSStatus = int;
using Byte = uint8_t;
using UInt16 = uint16_t;
using UInt32 = uint32_t;
using ItemCount = unsigned long;
using CFStringRef = const char *;

using MIDIClientRef = long;
using MIDIPortRef = long;
using MIDIEndpointRef = long;

struct MIDINotification { int messageID; };

struct MIDIPacket {
    uint64_t timeStamp;
    UInt16 length;
    Byte data[256];
};
struct MIDIPacketList {
    UInt32 numPackets;
    MIDIPacket packet[1];
};

using MIDINotifyProc = void (*)(const MIDINotification *, void *refCon);
using MIDIReadProc = void (*)(const MIDIPacketList *, void *readProcRefCon, void *srcConnRefCon);

enum { noErr = 0, kMIDIMsgSetupChanged = 1, kMIDIPropertyDisplayName = 1, kCFStringEncodingUTF8 = 1 };

#define CFSTR(text) text

// Clients and ports
OSStatus MIDIClientCreate(CFStringRef name, MIDINotifyProc, void *refCon, MIDIClientRef *);
OSStatus MIDIClientDispose(MIDIClientRef);
OSStatus MIDIInputPortCreate(MIDIClientRef, CFStringRef name, MIDIReadProc, void *refCon, MIDIPortRef *);
OSStatus MIDIOutputPortCreate(MIDIClientRef, CFStringRef name, MIDIPortRef *);
OSStatus MIDIPortDispose(MIDIPortRef);
OSStatus MIDIPortConnectSource(MIDIPortRef, MIDIEndpointRef, void *connRefCon);
OSStatus MIDIPortDisconnectSource(MIDIPortRef, MIDIEndpointRef);

// Devices
ItemCount MIDIGetNumberOfDestinations();
ItemCount MIDIGetNumberOfSources();
MIDIEndpointRef MIDIGetDestination(ItemCount);
MIDIEndpointRef MIDIGetSource(ItemCount);
OSStatus MIDIObjectGetStringProperty(MIDIEndpointRef, int property, CFStringRef *);
bool CFStringGetCString(CFStringRef, char *buffer, std::size_t size, int encoding);
void CFRelease(CFStringRef);

// Sending
MIDIPacket *MIDIPacketListInit(MIDIPacketList *);
MIDIPacket *MIDIPacketListAdd(MIDIPacketList *, std::size_t listSize, MIDIPacket *, uint64_t time, std::size_t length, const Byte *data);
MIDIPacket *MIDIPacketNext(const MIDIPacket *);
OSStatus MIDISend(MIDIPortRef, MIDIEndpointRef, const MIDIPacketList *);
