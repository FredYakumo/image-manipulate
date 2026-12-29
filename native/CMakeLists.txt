cmake_minimum_required(VERSION 3.20)
project(image_manipulate_native LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS deployment version")
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(PNG REQUIRED IMPORTED_TARGET libpng)
pkg_check_modules(JPEG REQUIRED IMPORTED_TARGET libjpeg)
pkg_check_modules(WEBP REQUIRED IMPORTED_TARGET libwebp)
pkg_check_modules(TIFF REQUIRED IMPORTED_TARGET libtiff-4)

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
target_link_libraries(image_manipulate_core PUBLIC
    PkgConfig::PNG
    PkgConfig::JPEG
    PkgConfig::WEBP
    PkgConfig::TIFF
)
target_compile_options(image_manipulate_core PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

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
    set_target_properties(${PROJECT_NAME} PROPERTIES
        BUILD_RPATH "/opt/homebrew/lib"
        INSTALL_RPATH "@loader_path"
    )
endif()
