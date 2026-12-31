cmake_minimum_required(VERSION 3.16)
project(VitroMesh LANGUAGES C CXX OBJCXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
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
)

if(APPLE)
  list(APPEND VIEWER_SOURCES src/file_dialog_mac.mm)
else()
  list(APPEND VIEWER_SOURCES src/file_dialog_stub.cpp)
endif()

add_executable(VitroMesh ${VIEWER_SOURCES})

target_include_directories(VitroMesh PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${CMAKE_CURRENT_SOURCE_DIR}/deps/polyscope/deps/happly
)

target_link_libraries(VitroMesh PRIVATE polyscope)

if(APPLE)
  target_link_libraries(VitroMesh PRIVATE
    "-framework Cocoa"
    "-framework UniformTypeIdentifiers"
  )

  # Also package a standalone macOS .app bundle alongside the CLI binary
  set(APP_BUNDLE_DIR "${CMAKE_BINARY_DIR}/VitroMesh.app")
  add_custom_command(TARGET VitroMesh POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${APP_BUNDLE_DIR}/Contents/MacOS"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${APP_BUNDLE_DIR}/Contents/Resources"
    COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:VitroMesh>" "${APP_BUNDLE_DIR}/Contents/MacOS/VitroMesh"
    COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_SOURCE_DIR}/macos/Info.plist" "${APP_BUNDLE_DIR}/Contents/Info.plist"
    COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_SOURCE_DIR}/macos/AppIcon.icns" "${APP_BUNDLE_DIR}/Contents/Resources/AppIcon.icns"
    COMMAND /usr/bin/codesign --force --deep --sign - "${APP_BUNDLE_DIR}"
    COMMENT "Packaging and ad-hoc signing VitroMesh.app bundle"
  )
endif()
