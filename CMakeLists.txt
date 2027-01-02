cmake_minimum_required(VERSION 3.20)
project(OM3D)

# CPP setup
set(CMAKE_CXX_STANDARD 17)
if(MSVC)
    set(COMPILE_OPTIONS /permissive- /W3 -D_CRT_SECURE_NO_DEPRECATE /Zc:preprocessor /wd5105)
else()
    set(EXTRA_WARNINGS -Wfloat-conversion)
    set(COMPILE_OPTIONS -pedantic -Wall -Wextra ${EXTRA_WARNINGS})
endif()


# setup external libraries
# CMake >= 4 refuses subprojects declaring cmake_minimum_required < 3.5 (e.g. glm)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
add_subdirectory(external/glfw)
add_subdirectory(external/glm)

include_directories(external/glfw/include)
include_directories(external/glad/include)
include_directories(external/glm)
include_directories(external)

include_directories(${OM3D_SOURCE_DIR}/src)


file(GLOB_RECURSE SOURCE_FILES
    "src/*.h"
    "src/*.cpp"
)

file(GLOB_RECURSE EXTERNAL_FILES
    "external/glad/*.c"
    "external/glad/*.h"
    "external/imgui/*.cpp"
    "external/imgui/*.h"
)

# Shader files
file(GLOB_RECURSE SHADER_FILES
    "shaders/*.frag"
    "shaders/*.vert"
    "shaders/*.geom"
    "shaders/*.comp"
    "shaders/*.glsl"
)



add_executable(OM3D ${SOURCE_FILES} ${EXTERNAL_FILES} ${SHADER_FILES})
target_link_libraries(OM3D glfw)
target_compile_options(OM3D PUBLIC ${COMPILE_OPTIONS})
target_compile_definitions(OM3D PRIVATE OM3D_ROOT="${CMAKE_SOURCE_DIR}/")
