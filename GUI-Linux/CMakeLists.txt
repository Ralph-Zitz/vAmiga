cmake_minimum_required(VERSION 3.21)
project(vAmigaLinux VERSION 6.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Optimizing across all files speeds up the emulator by about 20 percent
if(CMAKE_BUILD_TYPE STREQUAL "Release" AND NOT DEFINED CMAKE_INTERPROCEDURAL_OPTIMIZATION)
  include(CheckIPOSupported)
  check_ipo_supported(RESULT LTO_SUPPORTED LANGUAGES CXX)
  set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ${LTO_SUPPORTED})
endif()

# Lets the compiler learn from real runs, which speeds up the emulator further (see optimize.sh)
set(VAMIGA_PROFILE "" CACHE STRING "Profile-guided optimization: empty, 'generate', or 'use' (GCC only)")
set(VAMIGA_PROFILE_DIR "${CMAKE_BINARY_DIR}/profile" CACHE PATH "Where the recorded profiles are stored")
if(VAMIGA_PROFILE STREQUAL "generate")
  add_compile_options(-fprofile-generate -fprofile-update=prefer-atomic -fprofile-dir=${VAMIGA_PROFILE_DIR} -Wno-error)
  add_link_options(-fprofile-generate)
elseif(VAMIGA_PROFILE STREQUAL "use")
  add_compile_options(-fprofile-use=${VAMIGA_PROFILE_DIR} -fprofile-partial-training
                      -Wno-missing-profile -Wno-coverage-mismatch -Wno-error)
endif()

# The emulator core is used as is (the headless test app is not built)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../Core core EXCLUDE_FROM_ALL)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui GuiPrivate Qml Quick QuickControls2 ShaderTools)
find_package(SDL3 REQUIRED CONFIG)
find_package(PkgConfig REQUIRED)
pkg_check_modules(WAYLAND REQUIRED IMPORTED_TARGET wayland-client)
pkg_check_modules(XKBCOMMON REQUIRED IMPORTED_TARGET xkbcommon)
pkg_get_variable(WAYLAND_PROTOCOLS_DIR wayland-protocols pkgdatadir)
find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)

qt_standard_project_setup(REQUIRES 6.8)

# Everything except the entry point is shared with the tests
set(SOURCES
  src/Machine.h          src/Machine.cpp
  src/MachineSupport.h   src/MachineMedia.cpp   src/MachineSettings.cpp
  src/AudioOutput.h      src/AudioOutput.cpp
  src/AmigaScreen.h      src/AmigaScreen.cpp
  src/DiskExporter.h     src/DiskExporter.cpp
  src/DisplayMode.h      src/DisplayMode.cpp
  src/EffectChain.h      src/EffectChain.cpp
  src/Console.h          src/Console.cpp
  src/FrameSource.h      src/FrameSource.cpp
  src/GamePads.h         src/GamePads.cpp
  src/HostLayout.h       src/HostLayout.cpp
  src/ImageFile.h        src/ImageFile.cpp
  src/ImageStore.h
  src/Mice.h             src/Mice.cpp
  src/PointerLock.h      src/PointerLock.cpp
  src/Preferences.h      src/Preferences.cpp
  src/RtgPicture.h       src/RtgPicture.cpp
  src/RtgUpload.h        src/RtgUpload.cpp
  src/KeyMap.h           src/KeyMap.cpp
  src/MemoryModel.h      src/MemoryModel.cpp
  src/Inspector.h        src/Inspector.cpp      src/RowModel.h
  src/LogicView.h        src/LogicView.cpp      src/Mesh.h
  src/Chart.h            src/Chart.cpp
)
qt_add_executable(vamiga src/main.cpp src/App.h ${SOURCES})

# Wayland protocols for grabbing the mouse and the desktop's shortcut keys. They
# are built separately, because the C++ flags of the core do not apply to C.
add_library(protocols STATIC)
target_include_directories(protocols PUBLIC ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(protocols PUBLIC PkgConfig::WAYLAND PkgConfig::XKBCOMMON)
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

file(GLOB QML_FILES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS qml/*.qml qml/*.js)
file(GLOB ICONS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS icons/*.svg)
qt_add_qml_module(vamiga URI vAmiga QML_FILES ${QML_FILES})
qt_add_resources(vamiga "icons" PREFIX "/" FILES ${ICONS})

file(GLOB IMAGES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS images/*.png)
function(add_images target)
  set(splash ${CMAKE_CURRENT_SOURCE_DIR}/../Resources/Assets.xcassets/Images/background.imageset/background.jpg)
  set_source_files_properties(${splash} PROPERTIES QT_RESOURCE_ALIAS images/splash.jpg)
  qt_add_resources(${target} "${target}_images" PREFIX "/" FILES ${IMAGES} ${splash})
endfunction()
add_images(vamiga)

set(SHADERS shaders/merge.comp shaders/epx.comp shaders/xbr.comp shaders/blur.comp shaders/scanlines.comp
            shaders/screen.vert shaders/screen.frag shaders/rtg.comp shaders/rtg.frag)
qt_add_shaders(vamiga "shaders" PREFIX "/" FILES ${SHADERS} GLSL "310es,430")

# Free ROMs, sounds, and the gamepad database, shared with the macOS app
function(add_media target)
  set(resources ${CMAKE_CURRENT_SOURCE_DIR}/../Resources)
  set(roms)
  foreach(name aros-20260820-rom aros-20260820-ext aros-20250219-rom aros-20250219-ext
               aros-svn55696-rom aros-svn55696-ext aros-svn54705-rom aros-svn54705-ext
               diagrom-20 diagrom-13 diagrom-121 emutos-13 kickslopstart-00-02-72)
    file(GLOB file ${resources}/Assets.xcassets/Binary/${name}.dataset/*.bin
                   ${resources}/Assets.xcassets/Binary/${name}.dataset/*.rom
                   ${resources}/Assets.xcassets/Binary/${name}.dataset/*.img)
    string(REGEX REPLACE "-(rom|ext)$" "" base ${name})
    set(kind rom)
    if(name MATCHES "-ext$")
      set(kind ext)
    endif()
    set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS ${base}-${kind}.bin)
    list(APPEND roms ${file})
  endforeach()
  qt_add_resources(${target} "${target}_roms" PREFIX "/roms" FILES ${roms})

  set(sounds)
  foreach(name insert eject drive_head hdr_click)
    set(file ${resources}/sounds/${name}.aiff)
    set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS ${name}.aiff)
    list(APPEND sounds ${file})
  endforeach()
  qt_add_resources(${target} "${target}_sounds" PREFIX "/sounds" FILES ${sounds})

  set(database ${resources}/gamecontrollerdb.txt)
  set_source_files_properties(${database} PROPERTIES QT_RESOURCE_ALIAS gamecontrollerdb.txt)
  qt_add_resources(${target} "${target}_database" PREFIX "/" FILES ${database})
endfunction()
add_media(vamiga)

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
  qt_add_executable(guitest tests/GuiTest.cpp ${SOURCES})
  add_media(guitest)
  target_compile_definitions(guitest PRIVATE QT_NO_KEYWORDS)
  target_include_directories(guitest PRIVATE src)
  target_link_libraries(guitest PRIVATE VACore Qt6::Core Qt6::Gui Qt6::GuiPrivate Qt6::Qml Qt6::Quick
    Qt6::Test SDL3::SDL3 protocols)
  add_test(NAME GuiTest COMMAND guitest)
  set_tests_properties(GuiTest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;SDL_AUDIO_DRIVER=dummy")

  # Operates the real windows with simulated clicks and keys
  qt_add_executable(uitest tests/UiTest.cpp src/App.h ${SOURCES})
  qt_add_qml_module(uitest URI vAmiga QML_FILES ${QML_FILES}
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/uitest_qml/vAmiga)
  qt_add_resources(uitest "uitest_icons" PREFIX "/" FILES ${ICONS})
  add_images(uitest)
  qt_add_shaders(uitest "uitest_shaders" PREFIX "/" FILES ${SHADERS} GLSL "310es,430")
  add_media(uitest)
  target_compile_definitions(uitest PRIVATE QT_NO_KEYWORDS)
  target_include_directories(uitest PRIVATE src)
  target_link_libraries(uitest PRIVATE VACore Qt6::Core Qt6::Gui Qt6::GuiPrivate Qt6::Qml Qt6::Quick
    Qt6::QuickControls2 Qt6::Test SDL3::SDL3 protocols)
  add_test(NAME UiTest COMMAND uitest)
  set_tests_properties(UiTest PROPERTIES ENVIRONMENT
    "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;SDL_AUDIO_DRIVER=dummy")
endif()

# Installation: use "cmake --install <dir> --component vamiga"
include(GNUInstallDirs)
install(TARGETS vamiga RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT vamiga)
install(FILES dist/vamiga.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications COMPONENT vamiga)
install(FILES dist/vamiga-mime.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/mime/packages RENAME vamiga.xml COMPONENT vamiga)
install(FILES dist/io.github.vamiga.vamiga.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo COMPONENT vamiga)

# The icons are shared with the macOS app
function(install_icons set context name)
  set(dir ${CMAKE_CURRENT_SOURCE_DIR}/../Resources/Assets.xcassets/${set})
  foreach(size 16 32 128 256 512)
    set(target ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size})
    install(FILES ${dir}/icon_${size}x${size}.png DESTINATION ${target}/${context} RENAME ${name}.png COMPONENT vamiga)
    install(FILES ${dir}/icon_${size}x${size}@2x.png DESTINATION ${target}@2/${context} RENAME ${name}.png COMPONENT vamiga)
  endforeach()
endfunction()
install_icons(AppIcon.appiconset apps vamiga)
install_icons(ADFIcon.iconset mimetypes application-x-amiga-adf)
install_icons(HDFIcon.iconset mimetypes application-x-amiga-hdf)

# AppImage: use "cmake --build <dir> --target appimage". The installed
# program looks for libraries in ../lib (see qt_standard_project_setup). The old format of this
# entry also applies to the libraries that are loaded by other libraries.
target_link_options(vamiga PRIVATE LINKER:--disable-new-dtags)
set(VAMIGA_APPIMAGE_RUNTIME "" CACHE FILEPATH "AppImage runtime to use (empty: download the official one)")
get_target_property(QMAKE Qt6::qmake IMPORTED_LOCATION)
add_custom_target(appimage
  COMMAND ${CMAKE_COMMAND}
    -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
    -DBUILD_DIR=${CMAKE_CURRENT_BINARY_DIR}
    -DARCH=${CMAKE_SYSTEM_PROCESSOR}
    -DQMAKE=${QMAKE}
    -DSTRIP=${CMAKE_STRIP}
    -DOBJDUMP=${CMAKE_OBJDUMP}
    -DRUNTIME=${VAMIGA_APPIMAGE_RUNTIME}
    -P ${CMAKE_CURRENT_SOURCE_DIR}/dist/AppImage.cmake
  DEPENDS vamiga USES_TERMINAL VERBATIM)
