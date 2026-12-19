# Parity with the macOS app

Reference: vAmiga 6.0b1, commit `6691bdd86`. `[x]` done, `[~]` partly done, `[ ]` open.
The number in parentheses is the phase in which an item is planned.

## Main window
- [x] GPU-drawn picture, interlace weaving, zoom and auto-centering
- [x] Several machines in separate windows
- [x] Full screen; [ ] 50 Hz mode in full screen (2); [ ] exit with ESC, keep-aspect option (2)
- [~] Status bar: power LED, drives, warp, speed; [ ] hard drives, server, mute, halt, track icons, activity selector, speed stepper (2)
- [ ] Toolbar: settings, inspectors, snapshots, ports, keyboard, controls (2)
- [~] Drag and drop: ROMs and floppies; [ ] drop zones per drive, hard drives, snapshots, scripts (3)
- [ ] Splash screen, zoom and fade animations (3)
- [ ] Console overlay / RetroShell (3)
- [ ] Unsaved-changes prompt, pause in background (2)

## Menus
- [~] Machine: new, close, pause, reset, power, warp; [ ] open/save workspace, snapshots, scripts, screenshots, step commands, factory settings (2)
- [~] Df0–Df3: insert, eject; [ ] new, recent, export, export to, write protection, inspectors (2)
- [ ] Hd0–Hd3: new, attach, recent, detach, export, storage, persist, properties, bootable, write protection (2)
- [ ] Keyboard: virtual keyboard (3), Caps Lock warp, reset keyboard handler (2)
- [ ] About, help, customizable toolbar (2)

## Input
- [x] Keyboard with separate left and right modifiers
- [x] Mouse grab by click and key, release by key and shaking; [ ] configurable (2)
- [ ] Gamepads, device database, joystick emulation with keysets (2)
- [ ] Configurable Amiga key combination, auto-typing (5)
- [ ] Second mouse (5)

## Audio
- [x] Stereo output at the native rate of the device
- [ ] Drive sounds: insert, eject, step, poll (2)

## Settings (2)
- [ ] Saving, reverting, and presets (ROMs are remembered already)
- [ ] General, [ ] Captures, [ ] Controls, [ ] Devices, [ ] Summary
- [~] ROMs: load Kickstart and extension, AROS; [ ] ROM manager, details, DiagROM
- [ ] Hardware, [~] Memory, [ ] Peripherals, [~] Performance, [ ] Compatibility
- [ ] Audio, [~] Video, [ ] Server

## Video effects (3)
- [ ] Enhancer and upscaler: EPX, xBR
- [ ] Scanlines, bloom, blur, dot mask, disalignment
- [ ] Flicker fixer, X-ray overlay on the GPU

## Dialogs (2)
- [ ] Floppy creator, hard disk creator and configurator, disk exporter, partition selector
- [ ] Snapshot viewer, screenshot viewer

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
