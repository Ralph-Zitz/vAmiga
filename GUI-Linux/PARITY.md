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
- [~] Drag and drop: all file types; [ ] drop zones per drive (3)
- [ ] Splash screen, zoom and fade animations (3)
- [ ] Console overlay / RetroShell (3)
- [x] Unsaved-changes prompt, pause in background

## Menus
- [x] Machine: workspaces, snapshots, scripts, screenshots, factory settings
- [x] Edit: grab mouse, pause, reset, power, step commands, warp; [ ] paste (5)
- [x] Df0-Df3: new, insert, recent, eject, export, export to, write protection; [ ] inspectors (4)
- [x] Hd0-Hd3: new, attach, recent, detach, export, storage, persist, properties, bootable, write protection; [ ] inspectors (4)
- [~] Keyboard: Caps Lock warp, reset keyboard handler; [ ] virtual keyboard (3)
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
- [~] Video: color and geometry; [ ] effects can be set, but are not drawn (3)
- [ ] MIDI devices in Peripherals (5)

## Dialogs
- [x] Floppy creator, hard disk creator and configurator, disk exporter with partitions
- [x] Snapshot viewer, screenshot viewer ("Upscaled" equals "Emulator" until phase 3)

## Video effects (3)
- [ ] Enhancer and upscaler: EPX, xBR
- [ ] Scanlines, bloom, blur, dot mask, disalignment
- [ ] Flicker fixer, X-ray overlay on the GPU

## Developer tools (4)
- [~] CPU: registers and disassembly; [ ] trace, syntax options, breakpoints, watchpoints
- [~] Memory: CPU view; [ ] banks, sources, bank map
- [ ] Bus and logic analyzer, [ ] CIA, [ ] Agnus, [ ] Copper, [ ] Blitter
- [ ] Denise, [ ] Paula, [ ] Ports, [ ] Events
- [ ] Dashboard
- [ ] Disk inspector, volume inspector

## System (5)
- [ ] MIDI (ALSA)
- [ ] Desktop entry, file associations, icons, package

## Differences that will remain
- SF Symbols are replaced, because Apple's license forbids their use on Linux.
- `.vamiga` workspaces show up as ordinary folders in file managers.
- Menu shortcuts use Ctrl+Shift instead of Cmd, because Super acts as Amiga key.
