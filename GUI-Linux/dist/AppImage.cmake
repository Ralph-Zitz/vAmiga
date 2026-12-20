# Packs vAmiga, Qt, and all other libraries it needs into a single file. Called by
#
#     cmake --build GUI-Linux/build --target appimage
#
# The folders have the same structure as in /usr, because the files of Qt find each
# other by relative paths. The result runs on systems that are not older than this one.

cmake_minimum_required(VERSION 3.21)
find_program(MKSQUASHFS mksquashfs)
if(NOT MKSQUASHFS)
  message(FATAL_ERROR "mksquashfs is missing (package squashfs-tools)")
endif()

set(dir ${BUILD_DIR}/AppDir)
set(usr ${dir}/usr)
set(result ${BUILD_DIR}/vAmiga-${ARCH}.AppImage)
file(REMOVE_RECURSE ${dir})

# Runs a command and stops if it fails
function(run)
  execute_process(COMMAND ${ARGV} COMMAND_ERROR_IS_FATAL ANY OUTPUT_QUIET)
endfunction()

# The small program at the beginning of the file, which makes the content accessible
if(NOT RUNTIME)
  set(version 20251108)
  set(hash_x86_64 2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d)
  set(hash_aarch64 00cbdfcf917cc6c0ff6d3347d59e0ca1f7f45a6df1a428a0d6d8a78664d87444)
  if(NOT hash_${ARCH})
    message(FATAL_ERROR "There is no AppImage runtime for ${ARCH}")
  endif()
  set(RUNTIME ${BUILD_DIR}/appimage-runtime-${version})
  file(DOWNLOAD https://github.com/AppImage/type2-runtime/releases/download/${version}/runtime-${ARCH}
    ${RUNTIME} EXPECTED_HASH SHA256=${hash_${ARCH}} TLS_VERIFY ON)
endif()

# The program
run(${CMAKE_COMMAND} --install ${BUILD_DIR} --component vamiga --prefix ${usr})
file(WRITE ${usr}/bin/qt.conf "[Paths]\nPrefix = ..\nPlugins = lib/qt6/plugins\nQmlImports = lib/qt6/qml\n")
file(CREATE_LINK usr/bin/vamiga ${dir}/AppRun SYMBOLIC)
file(CREATE_LINK usr/share/applications/vamiga.desktop ${dir}/vamiga.desktop SYMBOLIC)
file(CREATE_LINK usr/share/icons/hicolor/256x256/apps/vamiga.png ${dir}/vamiga.png SYMBOLIC)
file(CREATE_LINK vamiga.png ${dir}/.DirIcon SYMBOLIC)

# Plugins of Qt. Some do not exist in all versions.
foreach(name PLUGINS QML)
  execute_process(COMMAND ${QMAKE} -query QT_INSTALL_${name} OUTPUT_VARIABLE ${name}
    OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
endforeach()
foreach(plugin
    platforms/libqwayland platforms/libqwayland-generic platforms/libqwayland-egl
    platforms/libqxcb platforms/libqoffscreen
    platformthemes/libqxdgdesktopportal
    platforminputcontexts/libcomposeplatforminputcontextplugin
    platforminputcontexts/libibusplatforminputcontextplugin
    wayland-decoration-client/libadwaita wayland-decoration-client/libbradient
    wayland-graphics-integration-client/libqt-plugin-wayland-egl
    wayland-shell-integration/libxdg-shell
    xcbglintegrations/libqxcb-egl-integration xcbglintegrations/libqxcb-glx-integration
    iconengines/libqsvgicon imageformats/libqsvg imageformats/libqjpeg)
  if(EXISTS ${PLUGINS}/${plugin}.so)
    cmake_path(GET plugin PARENT_PATH folder)
    file(COPY ${PLUGINS}/${plugin}.so DESTINATION ${usr}/lib/qt6/plugins/${folder})
  endif()
endforeach()
foreach(plugin iconengines/libqsvgicon imageformats/libqsvg imageformats/libqjpeg)
  if(NOT EXISTS ${usr}/lib/qt6/plugins/${plugin}.so)
    message(FATAL_ERROR "The Qt plugin ${plugin} is missing")
  endif()
endforeach()

# QML modules, except for the styles that are not used
foreach(module QML QtQml QtQuick Qt/labs/folderlistmodel)
  cmake_path(GET module PARENT_PATH folder)
  file(COPY ${QML}/${module} DESTINATION ${usr}/lib/qt6/qml/${folder}
    REGEX "/QtQuick/(Controls/(FluentWinUI3|Imagine|Material|Universal|designer)|LocalStorage|NativeStyle|Particles|Pdf|Scene2D|Scene3D|Studio|Timeline|VectorImage|VirtualKeyboard|tooling)$" EXCLUDE
    REGEX "\\.(qmltypes|debug)$" EXCLUDE)
endforeach()

# Libraries. Those closely connected to the system's graphics drivers, sound, and fonts
# are part of every desktop and must come from there.
file(GLOB_RECURSE plugins ${usr}/lib/*.so)
file(GET_RUNTIME_DEPENDENCIES
  EXECUTABLES ${usr}/bin/vamiga MODULES ${plugins}
  RESOLVED_DEPENDENCIES_VAR libraries UNRESOLVED_DEPENDENCIES_VAR missing
  PRE_EXCLUDE_REGEXES
    "^ld-linux" "^lib(c|m|dl|rt|pthread|resolv|util|anl)\\.so" "^lib(stdc\\+\\+|gcc_s)\\.so"
    "^lib(GL|GLX|GLdispatch|EGL|OpenGL|GLESv2|gbm|drm|vulkan)\\.so" "^libwayland-"
    "^lib(X11|X11-xcb|xcb|xcb-dri2|xcb-dri3|xcb-glx)\\.so" "^libasound\\.so"
    "^lib(fontconfig|freetype|harfbuzz|expat|z)\\.so"
  DIRECTORIES ${PLUGINS}/../..)
if(missing)
  message(FATAL_ERROR "Libraries not found: ${missing}")
endif()
foreach(library ${libraries})
  file(COPY ${library} DESTINATION ${usr}/lib FOLLOW_SYMLINK_CHAIN)
endforeach()

# Remove debug information and find out which system is required
file(GLOB_RECURSE binaries LIST_DIRECTORIES false ${usr}/lib/*.so ${usr}/lib/*.so.*)
list(APPEND binaries ${usr}/bin/vamiga)
set(glibc 0)
foreach(binary ${binaries})
  if(IS_SYMLINK ${binary})
    continue()
  endif()
  file(CHMOD ${binary} PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
  run(${STRIP} --strip-unneeded ${binary})
  execute_process(COMMAND ${OBJDUMP} -p ${binary} OUTPUT_VARIABLE info COMMAND_ERROR_IS_FATAL ANY)
  # Some libraries search a fixed folder of this system, which must not be used
  if(info MATCHES "(RPATH|RUNPATH) +(/[^\n]*)")
    file(RPATH_CHANGE FILE ${binary} OLD_RPATH "${CMAKE_MATCH_2}" NEW_RPATH "$ORIGIN")
  endif()
  string(REGEX MATCHALL "GLIBC_[0-9.]+" versions "${info}")
  foreach(version ${versions})
    string(REPLACE "GLIBC_" "" version ${version})
    if(version VERSION_GREATER glibc)
      set(glibc ${version})
    endif()
  endforeach()
endforeach()

# The AppImage is the runtime followed by the compressed content
run(${MKSQUASHFS} ${dir} ${BUILD_DIR}/AppDir.squashfs -root-owned -noappend -comp zstd -Xcompression-level 19 -quiet -no-progress)
execute_process(COMMAND cat ${RUNTIME} ${BUILD_DIR}/AppDir.squashfs OUTPUT_FILE ${result} COMMAND_ERROR_IS_FATAL ANY)
file(CHMOD ${result} PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
file(SIZE ${result} size)
math(EXPR size "${size} / 1000000")
file(REMOVE ${BUILD_DIR}/AppDir.squashfs)
file(REMOVE_RECURSE ${dir})
message("Created ${result} (${size} MB). It requires glibc ${glibc} or later.")
