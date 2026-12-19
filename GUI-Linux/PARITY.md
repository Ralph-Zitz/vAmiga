# Parity with the macOS app

Reference: vAmiga 6.0b1, commit `6691bdd86`. `[x]` done, `[~]` partly tested.

## Main window
- [x] GPU-drawn picture, interlace weaving, zoom and auto-centering
- [x] Several machines in separate windows
- [x] Full screen with optional aspect ratio, exit with ESC
- [~] 50 Hz in full screen (Hyprland only; the live switch has not been tried yet)
- [x] Status bar: LEDs, drives, servers, track mode, mute, halt, warp, activity, speed
- [x] Toolbar that can be customized
- [x] Drag and drop: all file types, drop zones per drive, text (is typed)
- [x] Splash screen, zoom and fade animations, dimmed picture in pause mode
- [x] Console overlay / RetroShell (without the beep after an error)
- [x] Unsaved-changes prompt, pause in background

## Menus
- [x] Machine: workspaces, snapshots, scripts, screenshots, factory settings
- [x] Edit: grab mouse, pause, reset, power, step commands, warp, paste (types up to 256 characters)
- [x] Df0-Df3: new, insert, recent, eject, export, export to, write protection
- [x] Hd0-Hd3: new, attach, recent, detach, export, storage, persist, properties, bootable, write protection
- [x] Keyboard: virtual keyboard (A500 and A1000, US, German, and Italian), Caps Lock warp, reset keyboard handler
- [x] About, help

## Input
- [x] Keyboard with separate left and right modifiers
- [x] Mouse grab by click, entering, and key; release by key and shaking
- [x] Joystick and mouse buttons emulated with keysets
- [~] Gamepads (tested with a virtual device only)
- [x] Configurable Amiga keys (Super, or Super + Alt, hold or press once), auto-typing
- [~] Second mouse (tested with a virtual device only)

## Audio
- [x] Stereo output at the native rate of the device
- [x] Drive sounds: insert, eject, step, poll, hard drive

## Settings
- [x] Saving, reverting, and presets
- [x] General, Captures, Controls, Devices, Summary, ROMs, Hardware, Memory
- [x] Peripherals, Performance, Compatibility, Audio, Server
- [x] Video: color, geometry, effects
- [x] MIDI devices in Peripherals

## Dialogs
- [x] Floppy creator, hard disk creator and configurator, disk exporter with partitions
- [x] Snapshot viewer, screenshot viewer

## Video effects
- [x] Enhancer and upscaler: EPX, xBR (the xBR enhancer skips hires lines, like EPX does)
- [x] Scanlines, bloom, blur, dot mask, disalignment
- [x] Flicker fixer, X-ray overlay on the GPU

UiTest compares the upscalers and the blur with the original algorithms. This needs a
graphics card: `GUI-Linux/build/uitest effects`

## Developer tools
- [x] CPU: registers, disassembly, trace, syntax options, breakpoints, watchpoints
- [x] Memory: CPU and Agnus view, banks, sources, memory map, search
- [x] Bus and logic analyzer, DMA debugger, CIA, Agnus, Copper, Blitter
- [x] Denise, Paula, Ports, Events
- [x] Run, pause, step over, step into, finish line, finish frame, number formats
- [x] Dashboard with all panels
- [x] Several inspectors (8) and dashboards (24) at the same time
- Disk and volume inspector: not part of vAmiga 6.0b1 any more (removed on macOS in b6072ba74)

Differences: only the components shown in an inspector are recorded, to save
computation time. The memory table shows the entire address space instead of one bank.
The Copper lists include the instruction at which the Copper has stopped.

## System
- [~] MIDI through ALSA, input and output (tested with a virtual device only)
- [x] Desktop entry, file associations, icons, AppStream data, Arch Linux package

The first MIDI device is selected by default. Unlike on macOS, the selection is saved
by name, and the devices are connected again after a reset. EXE and IMG files are not
associated with vAmiga, because they usually belong to other programs on Linux.

For MIDI, the core has been changed as follows: `Core/Ports/AlsaMidi.*` provides the functions
of CoreMIDI that the core uses, and `SerialPortAPI` has got two functions to list and
connect devices. The options `MIDI_DEVICE_OUT` and `MIDI_DEVICE_IN` cannot be used, as the
core's MIDI component is not registered in class `Amiga`. This has been left as it is.

## Beyond the macOS app: graphics cards
- [x] Picasso II+ (Zorro II, 2 MB, Cirrus Logic GD5428), tested with Picasso96 on
      Workbench 3.2.3 (A1200, 800 x 600 in 24 bits)
- [x] All screen modes of the chip in 4 to 32 bits, converted and scaled by the GPU
- [x] With Vulkan, the GPU fetches the pixels from the copy of the video memory by itself.
      The CPU copies them once instead of three times.
- [x] Only the modified areas of the picture are converted
- [x] Automatic switching between the card and the native video, screenshots, snapshots
- [x] Virtual card (Zorro III, 16 to 256 MB) with a Picasso96 driver in its ROM, up to
      5120 x 2880 in 8 to 32 bits, tested with Workbench 3.2.3 on an A1200 and an A4000
- [x] Fills, copies, text, patterns and planar images of the virtual card are drawn by
      the emulator

The driver is written in assembler. `Core/Components/Rtg/VirtualCardRom.sh` rebuilds it.

The card lives in `Core/Components/Rtg`. Run-ahead has no effect on its picture.
While it drives the monitor, Denise draws nothing, which saves about 20 percent of the
computation time. As in warp mode, collisions with the playfield are not detected then.

Other changes in the core:
- The format of snapshots has changed. Snapshots of earlier versions and of the macOS app
  are rejected, and the macOS app can't open new ones.
- The RESET instruction of the CPU puts all expansion boards back into autoconfig state.
  Before, they stayed in the memory map, which led to overlapping boards after a reboot.
- Run-ahead copies the Zorro III RAM. It was left out before, which led to a crash.
- Zorro III RAM can be added to an A1200 with a 32-bit processor, in place of the memory of
  an accelerator card. The original machine has no such slot. It is off by default.
- The hard drive can load data into Zorro III RAM. Before, this data was lost.
- Boards can be shut up by Kickstart if there is no room for them.

## Differences that will remain
- SF Symbols are replaced, because Apple's license forbids their use on Linux.
- `.vamiga` workspaces show up as ordinary folders in file managers.
- Characters that need more than the shift key (such as AltGr) are skipped when text is typed.
- Menu shortcuts use Ctrl+Shift instead of Cmd, because Super acts as Amiga key.
