cmake_minimum_required(VERSION 3.21)
project(vAmigaLinux VERSION 6.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# The emulator core is used as is (the headless test app is not built)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../Core core EXCLUDE_FROM_ALL)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui GuiPrivate Qml Quick QuickControls2 ShaderTools)
find_package(SDL3 REQUIRED CONFIG)
find_package(PkgConfig REQUIRED)
pkg_check_modules(WAYLAND REQUIRED IMPORTED_TARGET wayland-client)
pkg_get_variable(WAYLAND_PROTOCOLS_DIR wayland-protocols pkgdatadir)
find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)

qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(vamiga
  src/main.cpp
  src/Machine.h          src/Machine.cpp
  src/AudioOutput.h      src/AudioOutput.cpp
  src/AmigaScreen.h          src/AmigaScreen.cpp
  src/PointerLock.h      src/PointerLock.cpp
  src/KeyMap.h           src/KeyMap.cpp
  src/MemoryModel.h      src/MemoryModel.cpp
)

# Wayland protocols for grabbing the mouse and the desktop's shortcut keys. They
# are built separately, because the C++ flags of the core do not apply to C.
add_library(protocols STATIC)
target_include_directories(protocols PUBLIC ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(protocols PUBLIC PkgConfig::WAYLAND)
foreach(protocol
    pointer-constraints/pointer-constraints-unstable-v1
    relative-pointer/relative-pointer-unstable-v1
    keyboard-shortcuts-inhibit/keyboard-shortcuts-inhibit-unstable-v1)
  get_filename_component(name ${protocol} NAME)
  set(xml ${WAYLAND_PROTOCOLS_DIR}/unstable/${protocol}.xml)
  set(out ${CMAKE_CURRENT_BINARY_DIR}/${name})
  add_custom_command(
    OUTPUT ${out}-client.h ${out}.c
    COMMAND ${WAYLAND_SCANNER} client-header ${xml} ${out}-client.h
    COMMAND ${WAYLAND_SCANNER} private-code ${xml} ${out}.c
    DEPENDS ${xml} VERBATIM)
  target_sources(protocols PRIVATE ${out}-client.h ${out}.c)
endforeach()

qt_add_qml_module(vamiga
  URI vAmiga
  QML_FILES
    qml/Main.qml
    qml/DriveStatus.qml
    qml/SettingsWindow.qml
    qml/InspectorWindow.qml
    qml/OptionSlider.qml
    qml/OptionCombo.qml
)

qt_add_shaders(vamiga "shaders"
  PREFIX "/"
  FILES shaders/merge.comp shaders/screen.vert shaders/screen.frag
  GLSL "310es,430")

# Free AROS replacement ROMs, shared with the macOS app
set(BINARY_ASSETS ${CMAKE_CURRENT_SOURCE_DIR}/../Resources/Assets.xcassets/Binary)
set(AROS_ROM ${BINARY_ASSETS}/aros-20250219-rom.dataset/aros-20250219-rom.bin)
set(AROS_EXT ${BINARY_ASSETS}/aros-20250219-ext.dataset/aros-20250219-ext.bin)
set_source_files_properties(${AROS_ROM} PROPERTIES QT_RESOURCE_ALIAS aros-rom.bin)
set_source_files_properties(${AROS_EXT} PROPERTIES QT_RESOURCE_ALIAS aros-ext.bin)
qt_add_resources(vamiga "roms" PREFIX "/roms" FILES ${AROS_ROM} ${AROS_EXT})

target_compile_definitions(vamiga PRIVATE QT_NO_KEYWORDS)
target_include_directories(vamiga PRIVATE src)
target_link_libraries(vamiga PRIVATE
  VACore
  Qt6::Core Qt6::Gui Qt6::GuiPrivate Qt6::Qml Qt6::Quick Qt6::QuickControls2
  SDL3::SDL3 protocols)

# Tests (need no graphics card, except for the Wayland test)
find_package(Qt6 QUIET COMPONENTS Test)
if(Qt6Test_FOUND)
  enable_testing()
  qt_add_executable(guitest tests/GuiTest.cpp
    src/Machine.h src/Machine.cpp src/AudioOutput.cpp src/AmigaScreen.h src/AmigaScreen.cpp
    src/PointerLock.h src/PointerLock.cpp src/KeyMap.cpp src/MemoryModel.h src/MemoryModel.cpp)
  qt_add_resources(guitest "testroms" PREFIX "/roms" FILES ${AROS_ROM} ${AROS_EXT})
  target_compile_definitions(guitest PRIVATE QT_NO_KEYWORDS)
  target_include_directories(guitest PRIVATE src)
  target_link_libraries(guitest PRIVATE VACore Qt6::Core Qt6::Gui Qt6::GuiPrivate Qt6::Qml Qt6::Quick
    Qt6::Test SDL3::SDL3 protocols)
  add_test(NAME GuiTest COMMAND guitest)
  set_tests_properties(GuiTest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;SDL_AUDIO_DRIVER=dummy")
endif()

install(TARGETS vamiga RUNTIME DESTINATION bin)
