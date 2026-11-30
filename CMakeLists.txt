cmake_minimum_required(VERSION 3.10)
project(BlackHole LANGUAGES CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(OpenGL_GL_PREFERENCE GLVND)

find_package(OpenGL REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(EPOXY REQUIRED IMPORTED_TARGET epoxy)
find_package(glfw3 REQUIRED)
find_package(glm REQUIRED)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS "src/*.cpp")
add_executable(BlackHole ${SOURCES})

target_include_directories(BlackHole PRIVATE include)
target_compile_definitions(BlackHole PRIVATE
    BLACKHOLE_SHADER_DIR="${CMAKE_CURRENT_SOURCE_DIR}/shaders"
    BLACKHOLE_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets"
    GLFW_INCLUDE_NONE)
target_link_libraries(BlackHole PRIVATE
    OpenGL::GL
    PkgConfig::EPOXY
    glfw
    glm::glm)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(BlackHole PRIVATE -Wall -Wextra -Wpedantic)
endif()
