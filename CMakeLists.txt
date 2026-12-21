cmake_minimum_required(VERSION 3.16)
project(CgalLab LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# --- GLFW (vendored under third_party) ---
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/glfw)

# --- Dear ImGui (vendored) ---
set(IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui)
add_library(imgui_lib STATIC
  ${IMGUI_DIR}/imgui.cpp
  ${IMGUI_DIR}/imgui_draw.cpp
  ${IMGUI_DIR}/imgui_tables.cpp
  ${IMGUI_DIR}/imgui_widgets.cpp
  ${IMGUI_DIR}/backends/imgui_impl_glfw.cpp
  ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui_lib PUBLIC
  ${IMGUI_DIR}
  ${IMGUI_DIR}/backends
)
target_link_libraries(imgui_lib PUBLIC glfw)
target_compile_definitions(imgui_lib PUBLIC IMGUI_IMPL_OPENGL_LOADER_CUSTOM)
target_include_directories(imgui_lib PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/glad/include
)
if (MSVC)
  target_compile_options(imgui_lib PRIVATE /FIglad/glad.h)
else()
  target_compile_options(imgui_lib PRIVATE -include glad/glad.h)
endif()

# --- CGAL ---
# Path A: vcpkg toolchain (find_package)
# Path B: manual Downloads/cgal_deps (CGAL + Boost headers, Boost multiprecision backend)
set(CGAL_DEPS_ROOT "$ENV{USERPROFILE}/Downloads/cgal_deps" CACHE PATH "Manual CGAL/Boost root")
set(CGAL_MANUAL_DIR "${CGAL_DEPS_ROOT}/CGAL-6.0.1")
set(BOOST_MANUAL_DIR "${CGAL_DEPS_ROOT}/boost_1_86_0")

set(CGAL_LAB_SOURCES
  src/core/MeshSession.cpp
  src/cgal/MeshIO.cpp
  src/cgal/Stats.cpp
  src/cgal/Normals.cpp
  src/cgal/Diagnose.cpp
  src/cgal/Repair.cpp
  src/cgal/Smooth.cpp
  src/cgal/Simplify.cpp
  src/cgal/Remesh.cpp
)

function(cgal_lab_link_cgal target)
  if (TARGET CGAL::CGAL)
    target_link_libraries(${target} PRIVATE CGAL::CGAL)
  else()
    target_include_directories(${target} PRIVATE
      "${CGAL_MANUAL_DIR}/include"
      "${BOOST_MANUAL_DIR}"
    )
    target_compile_definitions(${target} PRIVATE
      CGAL_CMAKE_EXACT_NT_BACKEND=BOOST_BACKEND
      CGAL_DISABLE_GMP=1
    )
  endif()
endfunction()

find_package(CGAL QUIET)
if (NOT CGAL_FOUND)
  if (EXISTS "${CGAL_MANUAL_DIR}/include/CGAL/Surface_mesh.h" AND EXISTS "${BOOST_MANUAL_DIR}/boost/version.hpp")
    message(STATUS "Using manual CGAL/Boost from ${CGAL_DEPS_ROOT}")
    set(CGAL_FOUND TRUE)
    set(CGAL_MANUAL TRUE)
  else()
    message(FATAL_ERROR
      "CGAL not found. Either:\n"
      "  1) vcpkg install cgal:x64-mingw-dynamic  (use build_mingw.bat with vcpkg)\n"
      "  2) unpack CGAL-6.0.1 + boost_1_86_0 under ${CGAL_DEPS_ROOT}")
  endif()
endif()

add_executable(CgalLab
  src/main.cpp
  src/app/Application.cpp
  ${CGAL_LAB_SOURCES}
  src/render/Camera.cpp
  src/render/GlUtils.cpp
  src/render/MeshRenderer.cpp
  third_party/glad/src/glad.c
)

add_executable(CgalLabSmoke
  src/tools/smoke_test.cpp
  ${CGAL_LAB_SOURCES}
)

target_include_directories(CgalLab PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/glad/include
  ${IMGUI_DIR}
  ${IMGUI_DIR}/backends
)

target_include_directories(CgalLabSmoke PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(CgalLab PRIVATE imgui_lib glfw)
cgal_lab_link_cgal(CgalLab)
cgal_lab_link_cgal(CgalLabSmoke)

if (WIN32)
  target_link_libraries(CgalLab PRIVATE opengl32)
elseif (APPLE)
  find_library(COCOA_FRAMEWORK Cocoa)
  find_library(IOKIT_FRAMEWORK IOKit)
  find_library(COREVIDEO_FRAMEWORK CoreVideo)
  target_link_libraries(CgalLab PRIVATE ${COCOA_FRAMEWORK} ${IOKIT_FRAMEWORK} ${COREVIDEO_FRAMEWORK})
else()
  find_package(OpenGL REQUIRED)
  target_link_libraries(CgalLab PRIVATE OpenGL::GL)
endif()

add_custom_command(TARGET CgalLab POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:CgalLab>/assets
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          ${CMAKE_CURRENT_SOURCE_DIR}/assets
          $<TARGET_FILE_DIR:CgalLab>/assets
)

add_custom_command(TARGET CgalLabSmoke POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:CgalLabSmoke>/assets
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          ${CMAKE_CURRENT_SOURCE_DIR}/assets
          $<TARGET_FILE_DIR:CgalLabSmoke>/assets
)
