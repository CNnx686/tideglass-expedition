cmake_minimum_required(VERSION 3.24)
project(Tideglass LANGUAGES C CXX)

# On Windows the console and system code pages can differ. Read the exact
# prefix MSVC sends to Ninja so a header edit always recompiles its callers.
if(MSVC AND CMAKE_GENERATOR MATCHES "Ninja")
    set(probe_dir "${CMAKE_BINARY_DIR}/CMakeFiles")
    file(CONFIGURE OUTPUT "${probe_dir}/tideglass_probe.h" CONTENT "// probe")
    file(CONFIGURE OUTPUT "${probe_dir}/tideglass_probe.cpp" CONTENT "#include \"tideglass_probe.h\"")
    execute_process(COMMAND "${CMAKE_CXX_COMPILER}" /nologo /Zs /showIncludes
        "${probe_dir}/tideglass_probe.cpp" OUTPUT_VARIABLE includes ENCODING NONE
        COMMAND_ERROR_IS_FATAL ANY)
    if(includes MATCHES "[\r\n]([^\r\n]+) [A-Za-z]:[^\r\n]*tideglass_probe[.]h")
        set(CMAKE_CL_SHOWINCLUDES_PREFIX "${CMAKE_MATCH_1}")
    endif()
endif()

option(TIDEGLASS_BUILD_GAME "Build the Cocos2d-x Windows desktop game" ON)
include(CTest)

add_library(tide_rules domain/Combat.cpp)
target_include_directories(tide_rules PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(tide_rules PUBLIC cxx_std_17)
if(MSVC)
    target_compile_options(tide_rules PUBLIC /utf-8)
endif()

if(WIN32)
    add_library(tide_room net/Room.cpp)
    target_link_libraries(tide_room PUBLIC tide_rules ws2_32)
endif()

if(BUILD_TESTING)
    add_executable(core_tests tests/core_tests.cpp)
    target_link_libraries(core_tests PRIVATE tide_rules)
    add_test(NAME battle_rules COMMAND core_tests)
    if(WIN32)
        add_executable(room_tests tests/room_tests.cpp)
        target_link_libraries(room_tests PRIVATE tide_room)
        add_test(NAME lan_pair COMMAND room_tests)
        set_tests_properties(lan_pair PROPERTIES TIMEOUT 60)
    endif()
endif()

if(NOT TIDEGLASS_BUILD_GAME)
    return()
endif()
if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "Cocos2d-x 4.0 ships x86 Windows libraries. Use scripts/build.ps1 or an MSVC Win32 build.")
endif()

if(NOT TARGET cocos2d)
    set(COCOS2DX_ROOT_PATH "$ENV{COCOS2DX_ROOT}" CACHE PATH "Extracted official Cocos2d-x 4.0 SDK")
    if(NOT COCOS2DX_ROOT_PATH)
        include(FetchContent)
        FetchContent_Declare(cocos_sdk
            URL https://digitalocean.cocos2d-x.org/Cocos2D-X/cocos2d-x-4.0.zip
            URL_HASH SHA256=08cb55b7f3f545c4515f608b4576e99e8457d27e6d0b5b50ccbc01acc6f61b37
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
            SOURCE_SUBDIR engine-added-explicitly)
        FetchContent_MakeAvailable(cocos_sdk)
        set(COCOS2DX_ROOT_PATH "${cocos_sdk_SOURCE_DIR}")
    endif()
    if(NOT EXISTS "${COCOS2DX_ROOT_PATH}/external/win32-specific/gles/prebuilt/glew32.dll")
        message(FATAL_ERROR "Set COCOS2DX_ROOT_PATH to the complete Cocos2d-x 4.0 SDK including its external libraries.")
    endif()
    list(PREPEND CMAKE_MODULE_PATH "${COCOS2DX_ROOT_PATH}/cmake/Modules")
    include(CocosBuildSet)
    add_subdirectory("${COCOS2DX_ROOT_PATH}/cocos" "${ENGINE_BINARY_PATH}/cocos/core")
    # The SDK's hand-written PCH flags do not express the build order to Ninja.
    set_property(TARGET cocos2d PROPERTY COMPILE_FLAGS "")
    set_source_files_properties("${COCOS2DX_ROOT_PATH}/cocos/precheader.cpp"
        DIRECTORY "${COCOS2DX_ROOT_PATH}/cocos" PROPERTIES COMPILE_FLAGS "")
    set_property(TARGET cocos2d PROPERTY INTERFACE_SOURCES "")
    target_precompile_headers(cocos2d PRIVATE
        "$<$<COMPILE_LANGUAGE:CXX>:${COCOS2DX_ROOT_PATH}/cocos/precheader.h>")
endif()

add_executable(Tideglass WIN32 app/Main.cpp app/Atlas.cpp)
target_link_libraries(Tideglass PRIVATE tide_room cocos2d)
set(external_win32 "${COCOS2DX_ROOT_PATH}/external/win32-specific")
set(game_dlls
    "${external_win32}/gles/prebuilt/glew32.dll"
    "${external_win32}/zlib/prebuilt/zlib1.dll")
add_custom_command(TARGET Tideglass POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${game_dlls} "$<TARGET_FILE_DIR:Tideglass>"
    VERBATIM)

set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ".")
include(InstallRequiredSystemLibraries)
install(TARGETS Tideglass RUNTIME DESTINATION ".")
install(FILES ${game_dlls} README.md DESTINATION ".")
install(DIRECTORY docs/ DESTINATION docs FILES_MATCHING PATTERN "*.md" PATTERN "*.png")
install(DIRECTORY "${COCOS2DX_ROOT_PATH}/licenses/" DESTINATION licenses/cocos2d-x)
install(FILES third_party/NOTICE.md third_party/LICENSE_GLEW.txt DESTINATION licenses)
