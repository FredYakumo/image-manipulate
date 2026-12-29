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
pkg_check_modules(CODECS REQUIRED IMPORTED_TARGET libpng libjpeg libwebp libtiff-4)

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
else()
    target_link_libraries(image_manipulate_core PUBLIC PkgConfig::CODECS)
endif()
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
endif()
