# Parity with the macOS app

Reference: vAmiga 6.0b1, commit `6691bdd86`. `[x]` done, `[~]` partly done, `[ ]` open.
The number in parentheses is the phase in which an item is planned.

## Main window
- [x] GPU-drawn picture, interlace weaving, zoom and auto-centering
- [x] Several machines in separate windows
- [x] Full screen with optional aspect ratio, exit with ESC
- [~] 50 Hz in full screen (Hyprland only; the live switch has not been tried yet)
- [x] Status bar: LEDs, drives, servers, track mode, mute, halt, warp, activity, speed
- [x] Toolbar that can be customized
- [x] Drag and drop: all file types, drop zones per drive; [ ] text (5)
- [x] Splash screen, zoom and fade animations, dimmed picture in pause mode
- [x] Console overlay / RetroShell (without the beep after an error)
- [x] Unsaved-changes prompt, pause in background

## Menus
- [x] Machine: workspaces, snapshots, scripts, screenshots, factory settings
- [x] Edit: grab mouse, pause, reset, power, step commands, warp; [ ] paste (5)
- [x] Df0-Df3: new, insert, recent, eject, export, export to, write protection
- [x] Hd0-Hd3: new, attach, recent, detach, export, storage, persist, properties, bootable, write protection
- [x] Keyboard: virtual keyboard (A500 and A1000, US, German, and Italian), Caps Lock warp, reset keyboard handler
- [x] About, help

## Input
- [x] Keyboard with separate left and right modifiers
- [x] Mouse grab by click, entering, and key; release by key and shaking
- [x] Joystick and mouse buttons emulated with keysets
- [~] Gamepads (tested with a virtual device only)
- [ ] Configurable Amiga key combination, auto-typing (5)
- [ ] Second mouse (5)

## Audio
- [x] Stereo output at the native rate of the device
- [x] Drive sounds: insert, eject, step, poll, hard drive

## Settings
- [x] Saving, reverting, and presets
- [x] General, Captures, Controls, Devices, Summary, ROMs, Hardware, Memory
- [x] Peripherals, Performance, Compatibility, Audio, Server
- [x] Video: color, geometry, effects
- [ ] MIDI devices in Peripherals (5)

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

## System (5)
- [ ] MIDI (ALSA)
- [ ] Desktop entry, file associations, icons, package

## Differences that will remain
- SF Symbols are replaced, because Apple's license forbids their use on Linux.
- `.vamiga` workspaces show up as ordinary folders in file managers.
- Menu shortcuts use Ctrl+Shift instead of Cmd, because Super acts as Amiga key.
