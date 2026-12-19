# vAmiga for Linux

A native Linux GUI for the vAmiga core, written in C++ and Qt Quick. The entire
window is drawn by the graphics card through Vulkan. Audio uses SDL3.

This is work in progress. See [PARITY.md](PARITY.md) for what is still missing
compared to the macOS app.

## Building

Requires CMake, a C++20 compiler, Qt 6.8 or later (with Qt Quick and Qt Shader
Tools), SDL3, wayland-client, and wayland-protocols.

    cmake -S GUI-Linux -B GUI-Linux/build
    cmake --build GUI-Linux/build --target vamiga -j
    GUI-Linux/build/vamiga

Run the tests with `cmake --build GUI-Linux/build --target guitest` followed by
`ctest --test-dir GUI-Linux/build -R GuiTest`.

## Keys

All keys belong to the Amiga, except for combinations with Ctrl+Shift and
Ctrl+Alt, which are used by the menus.

| Key               | Function                                      |
|-------------------|-----------------------------------------------|
| Click / Ctrl+Alt+G | Grab the mouse                               |
| Ctrl+Alt+G / shake | Release the mouse                            |
| Super (left, right) | Amiga keys (Right Ctrl and Menu also act as the right Amiga key) |
| F11               | Help                                          |
| Ctrl+Shift+F      | Full screen                                   |

While the mouse is grabbed, the desktop is asked to pass on its own shortcuts,
so Super reaches the Amiga.

## Measuring performance

    vamiga --benchmark 10 --screenshot shot.png

prints the graphics device, frame times, and audio underflows. It also saves all
windows, and the picture produced by the core (`shot.png.core.png`) to compare with.
`--opengl` switches from Vulkan to OpenGL, which is also used if Vulkan is not
available. The status bar shows a warning if no graphics card is used at all.

## License

GPL-3.0-or-later, like the macOS app. The core keeps its own license (MPL-2.0).
