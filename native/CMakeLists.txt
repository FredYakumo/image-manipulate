cmake_minimum_required(VERSION 3.20)

if(WIN32 AND NOT CMAKE_TOOLCHAIN_FILE AND NOT DEFINED ENV{CMAKE_TOOLCHAIN_FILE})
    set(VCPKG_ROOT "$ENV{VCPKG_ROOT}")
    if(NOT VCPKG_ROOT)
        execute_process(
            COMMAND "$ENV{ProgramFiles\(x86\)}/Microsoft Visual Studio/Installer/vswhere.exe"
                -latest -prerelease -products * -requires Microsoft.VisualStudio.Component.Vcpkg
                -property installationPath
            OUTPUT_VARIABLE VS_DIR OUTPUT_STRIP_TRAILING_WHITESPACE
        )
        set(VCPKG_ROOT "${VS_DIR}/VC/vcpkg")
    endif()
    file(TO_CMAKE_PATH "${VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake" CMAKE_TOOLCHAIN_FILE)
    if(NOT EXISTS "${CMAKE_TOOLCHAIN_FILE}")
        message(FATAL_ERROR "Install the Visual Studio vcpkg component or set VCPKG_ROOT")
    endif()
    set(VCPKG_TARGET_TRIPLET "${NODE_ARCH}-windows-static-md" CACHE STRING "vcpkg triplet")
endif()

project(image_manipulate_native LANGUAGES C CXX)

if(MSVC AND VCPKG_TARGET_TRIPLET MATCHES "-static-md$")
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS deployment version")
endif()

if(WIN32)
    find_package(PNG REQUIRED)
    find_package(JPEG REQUIRED)
    find_package(WebP CONFIG REQUIRED)
    find_package(TIFF REQUIRED)
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(CODECS REQUIRED IMPORTED_TARGET libpng libjpeg libwebp libtiff-4)
endif()

# Locate node-addon-api headers relative to project root
execute_process(
    COMMAND node -p "require('node-addon-api').include"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.."
    OUTPUT_VARIABLE NODE_ADDON_API_DIR
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE NAPI_RESULT
)
if(NOT NAPI_RESULT EQUAL 0)
    set(NODE_ADDON_API_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../node_modules/node-addon-api")
else()
    string(REPLACE "\"" "" NODE_ADDON_API_DIR "${NODE_ADDON_API_DIR}")
endif()

# Pure C++23 core library (no Electron / napi_env dependency)
set(CORE_SOURCES
    src/utils/byte_utils.cpp
    src/utils/math_utils.cpp
    src/utils/path_utils.cpp
    src/image/image_codec.cpp
    src/image/exif_service.cpp
    src/canvas/canvas_engine.cpp
)

add_library(image_manipulate_core STATIC ${CORE_SOURCES})
target_include_directories(image_manipulate_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
if(APPLE)
    # Keep Homebrew paths out of distributed binaries.
    target_include_directories(image_manipulate_core PUBLIC ${CODECS_STATIC_INCLUDE_DIRS})
    list(REMOVE_DUPLICATES CODECS_STATIC_LIBRARIES)
    foreach(lib IN LISTS CODECS_STATIC_LIBRARIES)
        if(lib MATCHES "^(z|pthread|m)$")
            target_link_libraries(image_manipulate_core PUBLIC ${lib})
        else()
            find_file(CODEC_${lib} NAMES lib${lib}.a HINTS ${CODECS_STATIC_LIBRARY_DIRS} REQUIRED)
            target_link_libraries(image_manipulate_core PUBLIC "${CODEC_${lib}}")
        endif()
    endforeach()
elseif(WIN32)
    target_link_libraries(image_manipulate_core PUBLIC PNG::PNG JPEG::JPEG WebP::webp TIFF::TIFF)
else()
    target_link_libraries(image_manipulate_core PUBLIC PkgConfig::CODECS)
endif()
if(MSVC)
    target_compile_options(image_manipulate_core PUBLIC /utf-8 /EHsc)
else()
    target_compile_options(image_manipulate_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Node-API addon shared library (.node)
add_library(${PROJECT_NAME} SHARED
    bindings/addon.cpp
    ${CMAKE_JS_SRC}
)
set_target_properties(${PROJECT_NAME} PROPERTIES
    PREFIX ""
    SUFFIX ".node"
)
target_include_directories(${PROJECT_NAME} PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_JS_INC}"
    "${NODE_ADDON_API_DIR}"
)
target_compile_definitions(${PROJECT_NAME} PRIVATE
    NAPI_VERSION=8
    NAPI_CPP_EXCEPTIONS
)
target_link_libraries(${PROJECT_NAME} PRIVATE
    image_manipulate_core
    ${CMAKE_JS_LIB}
)

if(APPLE)
    target_link_options(${PROJECT_NAME} PRIVATE "-undefined" "dynamic_lookup")
endif()
