# vAmiga for Linux

A native Linux GUI for the vAmiga core, written in C++ and Qt Quick. The entire
window is drawn by the graphics card through Vulkan. Audio uses SDL3.

[PARITY.md](PARITY.md) compares it with the macOS app.

## Building

Requires CMake, a C++20 compiler, Qt 6.8 or later (with Qt Quick and Qt Shader
Tools), SDL3, wayland-client, wayland-protocols, and libxkbcommon. MIDI needs alsa-lib. If the
Vulkan headers are installed, graphics cards are displayed with less effort.

    cmake -S GUI-Linux -B GUI-Linux/build
    cmake --build GUI-Linux/build --target vamiga -j$(nproc)
    GUI-Linux/build/vamiga

The SVG plugin of Qt (package `qt6-svg`) is needed to show the icons.

With GCC, `GUI-Linux/optimize.sh [disk image ...]` creates a faster version. It runs the
emulator several times to find out which parts of the code matter most, which takes about
20 minutes. The emulator then needs about 15 percent less computation time. Disk images
of games or demos make the recorded runs more realistic.

Run the tests with `cmake --build GUI-Linux/build --target guitest uitest` followed by
`ctest --test-dir GUI-Linux/build -R 'GuiTest|UiTest'`. No window is opened.
Tests that need the GPU are skipped then. Run `GUI-Linux/build/uitest` directly to include them.

## Installing

On Arch Linux, run `makepkg -si` in `GUI-Linux/dist`. This installs a package with a
menu entry, icons, and file associations. `VAMIGA_OPTIMIZE=1 makepkg -si` creates the
faster version. On other systems, use

    sudo cmake --install GUI-Linux/build --component vamiga

### AppImage

    cmake --build GUI-Linux/build --target appimage -j$(nproc)

creates `GUI-Linux/build/vAmiga-x86_64.AppImage`, a single file that contains Qt and all other
libraries. It runs without installation. Only the graphics drivers and some basic libraries are
taken from the system. It follows the dark mode of the desktop, but not its other colors and fonts. After `optimize.sh`, use `GUI-Linux/build/pgo/build` to pack the faster version.

The AppImage runs on systems whose C library (glibc) is at least as new as the one it was built with.
The required version is shown at the end. This requires `mksquashfs` (package `squashfs-tools`) and,
for the first time, an internet connection to download the official AppImage runtime. Set
`VAMIGA_APPIMAGE_RUNTIME` to use a local copy.

If the system cannot mount AppImages (FUSE is missing), start it with `--appimage-extract-and-run`.

## Files

Settings are stored in `~/.config/vAmiga/vamiga.ini`, recently used files in
`recent.ini` next to it. ROMs and screenshots are in `~/.local/share/vAmiga`.

## Keys

All keys belong to the Amiga, except for combinations with Ctrl+Shift and
Ctrl+Alt, which are used by the menus.

| Key               | Function                                      |
|-------------------|-----------------------------------------------|
| Click / Ctrl+Alt+G | Grab the mouse                               |
| Ctrl+Alt+G / shake | Release the mouse                            |
| Super (left, right) | Amiga keys (Right Ctrl and Menu also act as the right Amiga key) |
| F11               | Help                                          |
| Ctrl+Shift+F / ESC | Enter or leave full screen                   |
| Ctrl+Shift+P      | Pause or continue                             |
| Ctrl+Shift++ / -  | Take a snapshot, restore the latest one       |
| Ctrl+Shift+3      | Take a screenshot                             |
| Ctrl+Shift+K      | Open or close the console (ESC closes it, too) |
| Ctrl+Alt+K        | Virtual keyboard                              |
| Ctrl+Shift+D      | Dashboard                                     |
| Ctrl+Shift+,      | Settings                                      |
| F10, F11          | Step over, step into (in the inspector)       |
| Ctrl+Shift+V      | Type the text in the clipboard                |

The Amiga keys can be configured in the settings (Controls). If the desktop uses
Super for its own shortcuts, let the Amiga keys stay down until the next key.

While the mouse is grabbed, the desktop is asked to pass on its own shortcuts,
so Super reaches the Amiga.

## Two mice

The desktop merges all mice. To use a mouse on its own, select it by its name in the
menu of a game port. It is taken away from the desktop while the mouse is grabbed.
This requires access to `/dev/input`:

    sudo usermod -aG input $USER

Log in again afterwards. Note that this allows all of your programs to read the
keyboard and the mouse.

## Graphics cards

A graphics card can be plugged in while the Amiga is switched off (Settings, Hardware).
The window shows the picture of the card as soon as the Amiga switches over to it.

### Virtual card

The virtual card offers resolutions from 320 x 200 to 5120 x 2880 pixels in 8 to 32 bits,
limited by its video memory (16 to 256 MB). It needs

- a 68020 or better (the 68EC020 of a plain A1200 can't reach the card),
- Kickstart 3.x, and
- Picasso96. The driver itself is part of the card and doesn't have to be installed.

To set it up, copy a monitor file of Picasso96 in `Devs:Monitors` together with its icon,
for example from `PicassoII` to `vAmigaGfx`. Select the icon, choose Information, change
the tool type `BOARDTYPE` to `BOARDTYPE=vAmigaGfx`, and reboot. Then pick a screen mode in
the ScreenMode preferences. Their names start with `vAmiga`.

Picasso96 keeps a copy of a screen in Fast RAM. With 8 MB of Fast RAM, the limit is about
1920 x 1080 in 24 bits. Larger screens need more RAM (Settings, Memory): Zorro III RAM in
an A3000 or A4000, accelerator RAM in an A1200.

A real A1200 has no Zorro III slots and takes 8 MB of Fast RAM at most, unless it is
equipped with an accelerator card. The accelerator RAM represents the memory of such a
card, without copying a specific one. Select the processor of the card, too, such as a
68030. Its clock rate doesn't change, unless you raise it in the settings.

### Picasso II+

The Picasso II+ needs a driver, such as Picasso96, and Kickstart 2.0 or later. The size of
the picture is limited by the 2 MB of the card, e.g. 1600 x 1200 pixels in 256 colors.

The card shares an address range with Fast RAM, which must not exceed 4 MB. The bundled
AROS ROM places the card incorrectly if there are more than 2 MB.

## MIDI

Select MIDI as the device of the serial port (Settings, Peripherals), and choose the
input and the output. Software synthesizers such as FluidSynth must be started first.

## Breakpoints

In the tables of the CPU and the Copper, a click in front of a line sets, disables,
and enables a breakpoint. A double click on the line sets or removes it. The address
of a breakpoint can be changed by a double click in the list of breakpoints.

## Measuring performance

    vamiga --benchmark 10 --screenshot shot.png

prints the graphics device, frame times, and audio underflows. It also saves all
windows, and the picture produced by the core (`shot.png.core.png`) to compare with.
`--panels inspector-CPU` or `--panels dashboard` opens a window in addition.
`--set MON.BLOOM=1` changes an option for this session.
`--opengl` switches from Vulkan to OpenGL, which is also used if Vulkan is not
available. The status bar shows a warning if no graphics card is used at all.

The output includes the CPU time of each thread. `skipped` counts the frames that
were computed but never shown. It should be 0 in normal operation.

Release builds are optimized across all files, which takes a while. Use
`-DCMAKE_INTERPROCEDURAL_OPTIMIZATION=OFF` for quicker builds during development.

## License

GPL-3.0-or-later, like the macOS app. The core keeps its own license (MPL-2.0).
The emulation of the Cirrus Logic chip (`Core/Components/Rtg/CirrusVGA.*`) is derived from
QEMU and WinUAE code under the MIT license.
