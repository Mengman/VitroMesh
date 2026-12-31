cmake_minimum_required(VERSION 3.16)

if(POLICY CMP0091)
  cmake_policy(SET CMP0091 NEW)
endif()
if(POLICY CMP0069)
  cmake_policy(SET CMP0069 NEW)
endif()

project(VitroMesh VERSION 0.2.0 LANGUAGES C CXX)

if(APPLE)
  enable_language(OBJCXX)
elseif(WIN32)
  enable_language(RC)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Release size & performance optimizations across VitroMesh and all static dependencies
if(MSVC)
  # Statically link MSVC C/C++ runtime so VitroMesh.exe runs standalone on fresh Windows 11 machines
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" CACHE STRING "" FORCE)
  add_compile_options($<$<CONFIG:Release>:/O2> $<$<CONFIG:Release>:/Gy> $<$<CONFIG:Release>:/Gw> $<$<CONFIG:Release>:/GL>)
  add_link_options($<$<CONFIG:Release>:/LTCG> $<$<CONFIG:Release>:/OPT:REF> $<$<CONFIG:Release>:/OPT:ICF>)
  set(CMAKE_STATIC_LINKER_FLAGS_RELEASE "${CMAKE_STATIC_LINKER_FLAGS_RELEASE} /LTCG")
elseif(APPLE)
  # High-performance Apple Silicon codegen + ThinLTO + section & dylib dead-stripping
  add_compile_options(
    $<$<CONFIG:Release>:-O3>
    $<$<CONFIG:Release>:-flto=thin>
    $<$<CONFIG:Release>:-ffunction-sections>
    $<$<CONFIG:Release>:-fdata-sections>
    $<$<CONFIG:Release>:-fvisibility=hidden>
    $<$<CONFIG:Release>:-fno-math-errno>
    $<$<CONFIG:Release>:-fno-trapping-math>
    $<$<AND:$<CONFIG:Release>,$<COMPILE_LANGUAGE:CXX,OBJCXX>>:-fvisibility-inlines-hidden>
  )
  if(CMAKE_OSX_ARCHITECTURES STREQUAL "arm64" OR
     (NOT CMAKE_OSX_ARCHITECTURES AND CMAKE_SYSTEM_PROCESSOR MATCHES "arm64|aarch64"))
    add_compile_options($<$<CONFIG:Release>:-mcpu=apple-m1>)
  endif()
  add_link_options(
    $<$<CONFIG:Release>:-flto=thin>
    $<$<CONFIG:Release>:-Wl,-dead_strip>
    $<$<CONFIG:Release>:-Wl,-dead_strip_dylibs>
  )
else()
  add_compile_options(
    $<$<CONFIG:Release>:-O3>
    $<$<CONFIG:Release>:-ffunction-sections>
    $<$<CONFIG:Release>:-fdata-sections>
    $<$<CONFIG:Release>:-fvisibility=hidden>
    $<$<CONFIG:Release>:-fno-math-errno>
    $<$<CONFIG:Release>:-fno-trapping-math>
  )
  add_link_options($<$<CONFIG:Release>:-Wl,--gc-sections>)
endif()

# Configure Polyscope options
set(POLYSCOPE_BACKEND_OPENGL3_GLFW ON CACHE BOOL "" FORCE)
set(POLYSCOPE_BACKEND_OPENGL_MOCK ON CACHE BOOL "" FORCE)
set(POLYSCOPE_BACKEND_OPENGL3_EGL OFF CACHE STRING "" FORCE)

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/deps/polyscope/CMakeLists.txt")
  message(FATAL_ERROR
    "Polyscope submodule not found at deps/polyscope.\n"
    "Please initialize submodules first:\n"
    "  git submodule update --init --recursive")
endif()

add_subdirectory(deps/polyscope)

set(VIEWER_SOURCES
  src/main.cpp
  src/mesh_io.cpp
  src/ui_theme.cpp
  src/ui_icons.cpp
  src/i18n.cpp
  src/settings.cpp
  src/settings_ui.cpp
  src/remote_ssh.cpp
  src/remote_ui.cpp
)

if(APPLE)
  list(APPEND VIEWER_SOURCES
    src/file_dialog_mac.mm
    src/window_chrome_mac.mm
  )
elseif(WIN32)
  list(APPEND VIEWER_SOURCES
    src/file_dialog_win.cpp
    src/window_chrome_win.cpp
    windows/app.rc
  )
else()
  list(APPEND VIEWER_SOURCES
    src/file_dialog_stub.cpp
    src/window_chrome_stub.cpp
  )
endif()

add_executable(VitroMesh ${VIEWER_SOURCES})

target_include_directories(VitroMesh PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${CMAKE_CURRENT_SOURCE_DIR}/deps/polyscope/deps/happly
)

target_compile_definitions(VitroMesh PRIVATE
  VITROMESH_VERSION="${PROJECT_VERSION}"
)

target_link_libraries(VitroMesh PRIVATE polyscope)

if(MSVC)
  target_compile_options(VitroMesh PRIVATE /utf-8)
  target_compile_definitions(VitroMesh PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

if(WIN32)
  target_link_libraries(VitroMesh PRIVATE ole32 shell32 uuid dwmapi)
endif()

if(APPLE)
  target_link_libraries(VitroMesh PRIVATE
    "-framework Cocoa"
    "-framework CoreText"
    "-framework UniformTypeIdentifiers"
  )

  # Strip local/debug symbols in Release builds
  add_custom_command(TARGET VitroMesh POST_BUILD
    COMMAND $<IF:$<CONFIG:Release>,/usr/bin/strip,/usr/bin/true>
            $<$<CONFIG:Release>:-S> $<$<CONFIG:Release>:-x> $<$<CONFIG:Release>:$<TARGET_FILE:VitroMesh>>
    COMMENT "Stripping local and debug symbols from VitroMesh binary"
  )

  # Package standalone macOS .app bundle whenever binary, Info.plist, or AppIcon.icns changes
  set(APP_BUNDLE_DIR "${CMAKE_BINARY_DIR}/VitroMesh.app")
  set(APP_BUNDLE_STAMP "${APP_BUNDLE_DIR}/Contents/_CodeSignature/CodeResources")
  add_custom_command(
    OUTPUT "${APP_BUNDLE_STAMP}"
    DEPENDS VitroMesh
            "${CMAKE_CURRENT_SOURCE_DIR}/macos/Info.plist"
            "${CMAKE_CURRENT_SOURCE_DIR}/macos/AppIcon.icns"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${APP_BUNDLE_DIR}/Contents/MacOS"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${APP_BUNDLE_DIR}/Contents/Resources"
    COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:VitroMesh>" "${APP_BUNDLE_DIR}/Contents/MacOS/VitroMesh"
    COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_SOURCE_DIR}/macos/Info.plist" "${APP_BUNDLE_DIR}/Contents/Info.plist"
    COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_SOURCE_DIR}/macos/AppIcon.icns" "${APP_BUNDLE_DIR}/Contents/Resources/AppIcon.icns"
    COMMAND /usr/bin/codesign --force --deep --sign - "${APP_BUNDLE_DIR}"
    COMMENT "Packaging and ad-hoc signing VitroMesh.app bundle"
  )
  add_custom_target(VitroMeshAppBundle ALL DEPENDS "${APP_BUNDLE_STAMP}")
endif()
