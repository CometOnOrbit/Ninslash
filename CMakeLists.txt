cmake_minimum_required(VERSION 3.11)

file(STRINGS src/game/version.h VERSION_LINE
  LIMIT_COUNT 1
  REGEX GAME_RELEASE_VERSION
)

if(VERSION_LINE MATCHES "\"([0-9]+)\\.([0-9]+)\\.([0-9]+)\"")
  set(VERSION_MAJOR ${CMAKE_MATCH_1})
  set(VERSION_MINOR ${CMAKE_MATCH_2})
  set(VERSION_PATCH ${CMAKE_MATCH_3})
elseif(VERSION_LINE MATCHES "\"([0-9]+)\\.([0-9]+)\"")
  set(VERSION_MAJOR ${CMAKE_MATCH_1})
  set(VERSION_MINOR ${CMAKE_MATCH_2})
  set(VERSION_PATCH "0")
else()
  message(FATAL_ERROR "Couldn't parse version from src/game/version.h")
endif()

if(POLICY CMP0048)
  cmake_policy(SET CMP0048 NEW)
  if(VERSION_PATCH STREQUAL "0")
    project(Ninslash VERSION ${VERSION_MAJOR}.${VERSION_MINOR})
  else()
    project(Ninslash VERSION ${VERSION_MAJOR}.${VERSION_MINOR}.${VERSION_PATCH})
  endif()
else()
  project(Ninslash)
  set(PROJECT_VERSION_MAJOR ${VERSION_MAJOR})
  set(PROJECT_VERSION_MINOR ${VERSION_MINOR})
  set(PROJECT_VERSION_PATCH ${VERSION_PATCH})
  if(VERSION_PATCH STREQUAL "0")
    set(PROJECT_VERSION ${VERSION_MAJOR}.${VERSION_MINOR})
  else()
    set(PROJECT_VERSION ${VERSION_MAJOR}.${VERSION_MINOR}.${VERSION_PATCH})
  endif()
endif()

set(ORIGINAL_CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH})
set(ORIGINAL_CMAKE_REQUIRED_INCLUDES ${CMAKE_REQUIRED_INCLUDES})
set(ORIGINAL_CMAKE_REQUIRED_LIBRARIES ${CMAKE_REQUIRED_LIBRARIES})
set(OWN_CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} ${PROJECT_SOURCE_DIR}/cmake)
set(CMAKE_MODULE_PATH ${OWN_CMAKE_MODULE_PATH})

if(CMAKE_SIZEOF_VOID_P EQUAL 4)
  set(TARGET_BITS "32")
elseif(CMAKE_SIZEOF_VOID_P EQUAL 8)
  set(TARGET_BITS "64")
else()
  message(FATAL_ERROR "Ninslash requires a 32-bit or 64-bit target")
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
  set(TARGET_OS "windows")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(TARGET_OS "linux")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
  set(TARGET_OS "mac")
endif()

include(CheckCCompilerFlag)
include(CheckCXXCompilerFlag)
include(CheckCSourceCompiles)
include(CheckSymbolExists)

# MinGW otherwise routes printf/scanf through the legacy MSVCRT dialect, which
# does not understand the C99 ll length modifier used throughout the codebase.
if(MINGW)
  add_definitions(-D__USE_MINGW_ANSI_STDIO=1)
endif()

check_symbol_exists(__i386 "" TARGET_ARCH_X86_i386)
if(TARGET_ARCH_X86_i386)
  set(TARGET_ARCH x86)
else()
  set(TARGET_ARCH)
endif()

set(AUTO_DEPENDENCIES_DEFAULT OFF)
if(TARGET_OS STREQUAL "windows")
  set(AUTO_DEPENDENCIES_DEFAULT ON)
endif()

option(CLIENT "Compile client" ON)
option(PREFER_BUNDLED_LIBS "Prefer bundled libraries over system libraries" ${AUTO_DEPENDENCIES_DEFAULT})
option(DEV "Don't generate stuff necessary for packaging" OFF)
option(ENABLE_STEAMWORKS "Build optional Steamworks client integration" OFF)
option(ENABLE_STEAM_GAMESERVER "Build optional Steam GameServer registration and auth" OFF)
option(ENABLE_STEAM_LISTEN_SERVER "Build the in-client Steam Relay listen-server support" OFF)
option(ENABLE_LUA_MODS "Build the sandboxed Lua gameplay Mod runtime" ON)
option(NINSLASH_BUILD_TESTS "Build focused release-readiness tests" OFF)
set(STEAMWORKS_SDK_ROOT "" CACHE PATH "Steamworks SDK root containing public/steam and redistributable_bin")
set(STEAM_APP_ID "1812700" CACHE STRING "Steam AppID used by the release build")
set(STEAM_PLAYTEST_APP_ID "1812730" CACHE STRING "Steam Playtest AppID that shares client depots with STEAM_APP_ID")
set(STEAM_GAMESERVER_APP_ID "5016790" CACHE STRING "Steam Dedicated Server Tool AppID")
set(STEAM_WINDOWS_CLIENT_DEPOT_ID "1812702" CACHE STRING "Steam Windows client DepotID")
set(STEAM_LINUX_CLIENT_DEPOT_ID "1812703" CACHE STRING "Steam Linux client DepotID")
set(STEAM_MACOS_CLIENT_DEPOT_ID "1812704" CACHE STRING "Steam macOS client DepotID")
set(STEAM_WINDOWS_SERVER_DEPOT_ID "5016792" CACHE STRING "Steam Windows dedicated server DepotID")
set(STEAM_LINUX_SERVER_DEPOT_ID "5016793" CACHE STRING "Steam Linux dedicated server DepotID")
set(STEAM_MACOS_SERVER_DEPOT_ID "5016794" CACHE STRING "Steam macOS dedicated server DepotID")
set(STEAM_CONTENT_ROOT "${PROJECT_BINARY_DIR}/steam-content" CACHE PATH "Root containing staged Steam depot content")
set(STEAM_BUILD_OUTPUT "${PROJECT_BINARY_DIR}/steam-output" CACHE PATH "SteamPipe build output directory")
set(LUA_MOD_MEMORY_LIMIT "8388608" CACHE STRING "Per-mod Lua memory limit in bytes")
set(LUA_MOD_INSTRUCTION_BUDGET "100000" CACHE STRING "Per-callback Lua instruction budget")

if(ENABLE_STEAMWORKS OR ENABLE_STEAM_GAMESERVER OR ENABLE_STEAM_LISTEN_SERVER)
  if(NOT ENABLE_LUA_MODS)
    message(FATAL_ERROR "Steam builds require ENABLE_LUA_MODS=ON")
  endif()
  if(ENABLE_STEAMWORKS AND NOT CLIENT)
    message(FATAL_ERROR "ENABLE_STEAMWORKS requires CLIENT=ON")
  endif()
  if(NOT STEAMWORKS_SDK_ROOT OR NOT EXISTS "${STEAMWORKS_SDK_ROOT}/public/steam/steam_api.h")
    message(FATAL_ERROR "Set STEAMWORKS_SDK_ROOT to a valid Steamworks SDK directory")
  endif()
  if(STEAM_APP_ID STREQUAL "0" OR STEAM_GAMESERVER_APP_ID STREQUAL "0")
    message(FATAL_ERROR "Steam client and GameServer AppIDs must be valid assigned IDs")
  endif()
endif()

set(STEAMWORKS_WINDOWS_API_DLL)
set(STEAMWORKS_WINDOWS_API_LIBRARY)
set(STEAMWORKS_MINGW_IMPORT_TARGET)
set(STEAMWORKS_LINUX_API)
if(TARGET_OS STREQUAL "windows" AND (ENABLE_STEAMWORKS OR ENABLE_STEAM_GAMESERVER))
  if(TARGET_BITS STREQUAL "32")
    set(STEAMWORKS_WINDOWS_API_BASENAME "steam_api")
    set(STEAMWORKS_WINDOWS_API_DIRECTORY "")
    set(STEAMWORKS_MINGW_TOOL_PREFIX "i686-w64-mingw32")
  elseif(TARGET_BITS STREQUAL "64")
    set(STEAMWORKS_WINDOWS_API_BASENAME "steam_api64")
    set(STEAMWORKS_WINDOWS_API_DIRECTORY "win64")
    set(STEAMWORKS_MINGW_TOOL_PREFIX "x86_64-w64-mingw32")
  else()
    message(FATAL_ERROR "Unsupported Windows target width for Steamworks: ${TARGET_BITS}")
  endif()

  set(STEAMWORKS_WINDOWS_API_DLL "${STEAMWORKS_SDK_ROOT}/redistributable_bin/${STEAMWORKS_WINDOWS_API_DIRECTORY}/${STEAMWORKS_WINDOWS_API_BASENAME}.dll")
  if(NOT EXISTS "${STEAMWORKS_WINDOWS_API_DLL}")
    message(FATAL_ERROR "Steamworks SDK is missing ${STEAMWORKS_WINDOWS_API_DLL}")
  endif()

  if(MINGW)
    find_program(STEAMWORKS_GENDEF_EXECUTABLE NAMES gendef)
    find_program(STEAMWORKS_DLLTOOL_EXECUTABLE NAMES ${STEAMWORKS_MINGW_TOOL_PREFIX}-dlltool dlltool)
    if(NOT STEAMWORKS_GENDEF_EXECUTABLE OR NOT STEAMWORKS_DLLTOOL_EXECUTABLE)
      message(FATAL_ERROR
        "MinGW ${TARGET_BITS}-bit Steam builds require gendef and "
        "${STEAMWORKS_MINGW_TOOL_PREFIX}-dlltool; install the matching "
        "mingw-w64-tools and binutils-mingw-w64 package")
    endif()

    set(STEAMWORKS_MINGW_IMPORT_DIR "${PROJECT_BINARY_DIR}/steamworks-import")
    set(STEAMWORKS_MINGW_IMPORT_DEF "${STEAMWORKS_MINGW_IMPORT_DIR}/${STEAMWORKS_WINDOWS_API_BASENAME}.def")
    set(STEAMWORKS_MINGW_IMPORT_LIBRARY "${STEAMWORKS_MINGW_IMPORT_DIR}/lib${STEAMWORKS_WINDOWS_API_BASENAME}.a")
    add_custom_command(
      OUTPUT "${STEAMWORKS_MINGW_IMPORT_DEF}" "${STEAMWORKS_MINGW_IMPORT_LIBRARY}"
      COMMAND ${CMAKE_COMMAND} -E make_directory "${STEAMWORKS_MINGW_IMPORT_DIR}"
      COMMAND ${CMAKE_COMMAND} -E chdir "${STEAMWORKS_MINGW_IMPORT_DIR}"
        "${STEAMWORKS_GENDEF_EXECUTABLE}" "${STEAMWORKS_WINDOWS_API_DLL}"
      COMMAND "${STEAMWORKS_DLLTOOL_EXECUTABLE}"
        --input-def "${STEAMWORKS_MINGW_IMPORT_DEF}"
        --dllname "${STEAMWORKS_WINDOWS_API_BASENAME}.dll"
        --output-lib "${STEAMWORKS_MINGW_IMPORT_LIBRARY}"
      DEPENDS "${STEAMWORKS_WINDOWS_API_DLL}"
      VERBATIM
    )
    add_custom_target(steamworks_mingw_import
      DEPENDS "${STEAMWORKS_MINGW_IMPORT_LIBRARY}")
    set(STEAMWORKS_WINDOWS_API_LIBRARY "${STEAMWORKS_MINGW_IMPORT_LIBRARY}")
    set(STEAMWORKS_MINGW_IMPORT_TARGET steamworks_mingw_import)
  else()
    set(STEAMWORKS_WINDOWS_API_LIBRARY "${STEAMWORKS_SDK_ROOT}/redistributable_bin/${STEAMWORKS_WINDOWS_API_DIRECTORY}/${STEAMWORKS_WINDOWS_API_BASENAME}.lib")
    if(NOT EXISTS "${STEAMWORKS_WINDOWS_API_LIBRARY}")
      message(FATAL_ERROR "Steamworks SDK is missing ${STEAMWORKS_WINDOWS_API_LIBRARY}")
    endif()
  endif()
endif()
if(TARGET_OS STREQUAL "linux" AND (ENABLE_STEAMWORKS OR ENABLE_STEAM_GAMESERVER))
  if(TARGET_BITS STREQUAL "32")
    set(STEAMWORKS_LINUX_API "${STEAMWORKS_SDK_ROOT}/redistributable_bin/linux32/libsteam_api.so")
  elseif(TARGET_BITS STREQUAL "64")
    set(STEAMWORKS_LINUX_API "${STEAMWORKS_SDK_ROOT}/redistributable_bin/linux64/libsteam_api.so")
  else()
    message(FATAL_ERROR "Unsupported Linux target width for Steamworks: ${TARGET_BITS}")
  endif()
  if(NOT EXISTS "${STEAMWORKS_LINUX_API}")
    message(FATAL_ERROR "Steamworks SDK is missing ${STEAMWORKS_LINUX_API}")
  endif()
endif()

file(GLOB LUA_SOURCES "${PROJECT_SOURCE_DIR}/other/lua/src/*.c")
list(REMOVE_ITEM LUA_SOURCES
  "${PROJECT_SOURCE_DIR}/other/lua/src/lua.c"
  "${PROJECT_SOURCE_DIR}/other/lua/src/luac.c"
  "${PROJECT_SOURCE_DIR}/other/lua/src/onelua.c"
  "${PROJECT_SOURCE_DIR}/other/lua/src/liolib.c"
  "${PROJECT_SOURCE_DIR}/other/lua/src/loslib.c"
  "${PROJECT_SOURCE_DIR}/other/lua/src/loadlib.c"
  "${PROJECT_SOURCE_DIR}/other/lua/src/ldblib.c")
add_library(ninslash-lua STATIC ${LUA_SOURCES})
target_include_directories(ninslash-lua PUBLIC "${PROJECT_SOURCE_DIR}/other/lua/src")
target_compile_definitions(ninslash-lua PRIVATE LUA_COMPAT_5_3)

set(APP_ID ${STEAM_APP_ID})
set(SERVER_TOOL_APP_ID ${STEAM_GAMESERVER_APP_ID})
set(WINDOWS_CLIENT_DEPOT_ID ${STEAM_WINDOWS_CLIENT_DEPOT_ID})
set(LINUX_CLIENT_DEPOT_ID ${STEAM_LINUX_CLIENT_DEPOT_ID})
set(MACOS_CLIENT_DEPOT_ID ${STEAM_MACOS_CLIENT_DEPOT_ID})
set(WINDOWS_SERVER_DEPOT_ID ${STEAM_WINDOWS_SERVER_DEPOT_ID})
set(LINUX_SERVER_DEPOT_ID ${STEAM_LINUX_SERVER_DEPOT_ID})
set(MACOS_SERVER_DEPOT_ID ${STEAM_MACOS_SERVER_DEPOT_ID})
set(VERSION ${PROJECT_VERSION})
set(GIT_COMMIT "local")
set(CLIENT_SET_LIVE "")
set(SERVER_SET_LIVE "")
set(BUILD_OUTPUT ${STEAM_BUILD_OUTPUT})
set(CONTENT_ROOT ${STEAM_CONTENT_ROOT})
set(WINDOWS_CLIENT_ROOT "${STEAM_CONTENT_ROOT}/windows-client")
set(LINUX_CLIENT_ROOT "${STEAM_CONTENT_ROOT}/linux-client")
set(MACOS_CLIENT_ROOT "${STEAM_CONTENT_ROOT}/macos-client")
set(WINDOWS_SERVER_ROOT "${STEAM_CONTENT_ROOT}/windows-server")
set(LINUX_SERVER_ROOT "${STEAM_CONTENT_ROOT}/linux-server")
set(MACOS_SERVER_ROOT "${STEAM_CONTENT_ROOT}/macos-server")
file(MAKE_DIRECTORY "${PROJECT_BINARY_DIR}/steam")
foreach(STEAM_MANIFEST app_build tool_build depot_windows_client depot_linux_client depot_macos_client depot_windows_server depot_linux_server depot_macos_server)
  configure_file("${PROJECT_SOURCE_DIR}/packaging/steam/${STEAM_MANIFEST}.vdf.in" "${PROJECT_BINARY_DIR}/steam/${STEAM_MANIFEST}.vdf" @ONLY)
endforeach()
if(ENABLE_STEAM_LISTEN_SERVER AND (NOT ENABLE_STEAMWORKS OR NOT CLIENT))
  message(FATAL_ERROR "ENABLE_STEAM_LISTEN_SERVER requires ENABLE_STEAMWORKS=ON and CLIENT=ON")
endif()

# Set the default build type to Release
if(NOT(CMAKE_BUILD_TYPE))
  if(DEV)
    set(CMAKE_BUILD_TYPE Release)
  else()
    set(CMAKE_BUILD_TYPE Debug)
  endif()
endif()

set(DBG $<OR:$<CONFIG:Debug>,$<CONFIG:RelWithDebInfo>>)

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  src/game/version.h
)

set(SERVER_EXECUTABLE ninslash_srv CACHE STRING "Name of the built server executable")
set(CLIENT_EXECUTABLE ninslash CACHE STRING "Name of the build client executable")

########################################################################
# Compiler flags
########################################################################

function(add_c_compiler_flag_if_supported VARIABLE FLAG)
  if(ARGC GREATER 2)
    set(CHECKED_FLAG "${ARGV2}")
  else()
    set(CHECKED_FLAG "${FLAG}")
  endif()
  string(REGEX REPLACE "[^A-Za-z0-9]" "_" CONFIG_VARIABLE "FLAG_SUPPORTED${CHECKED_FLAG}")
  check_c_compiler_flag("${CHECKED_FLAG}" ${CONFIG_VARIABLE})
  if(${CONFIG_VARIABLE})
    if(${VARIABLE})
      set("${VARIABLE}" "${${VARIABLE}};${FLAG}" PARENT_SCOPE)
    else()
      set("${VARIABLE}" "${FLAG}" PARENT_SCOPE)
    endif()
  endif()
endfunction()

if(NOT MSVC)
  # Protect the stack pointer.
  # -fstack-protector-all doesn't work on MinGW.
  add_c_compiler_flag_if_supported(OUR_FLAGS -fstack-protector-all)

  # Inaccurate floating point numbers cause problems on mingw-w64-gcc when
  # compiling for x86, might cause problems elsewhere. So don't store floats
  # in registers but keep them at higher accuracy.

  if(TARGET_ARCH STREQUAL "x86")
    add_c_compiler_flag_if_supported(OUR_FLAGS -ffloat-store)

    # Older x86 MinGW toolchains cannot emit _mm_pause without SSE2 enabled.
    # Keep the probe compile-only so this also works when cross-compiling.
    check_c_source_compiles("#include <immintrin.h>\nint main(void) { _mm_pause(); return 0; }" MM_PAUSE_WORKS_WITHOUT_MSSE2)
    if(NOT MM_PAUSE_WORKS_WITHOUT_MSSE2)
      add_c_compiler_flag_if_supported(OUR_FLAGS -msse2)
    endif()
  endif()

  if(TARGET_OS STREQUAL "mac")
    add_c_compiler_flag_if_supported(OUR_FLAGS -stdlib=libc++)
    # Apple marks the whole OpenGL framework deprecated; don't fail the build on that.
    add_c_compiler_flag_if_supported(OUR_FLAGS_OWN -Wno-deprecated-declarations)
  endif()

  add_c_compiler_flag_if_supported(OUR_FLAGS_OWN -Wall)
  if(CMAKE_VERSION VERSION_GREATER 3.3 OR CMAKE_VERSION VERSION_EQUAL 3.3)
    add_c_compiler_flag_if_supported(OUR_FLAGS_OWN
      $<$<COMPILE_LANGUAGE:C>:-Wdeclaration-after-statement>
      -Wdeclaration-after-statement
    )
  endif()
  add_c_compiler_flag_if_supported(OUR_FLAGS_OWN -Wextra)
  add_c_compiler_flag_if_supported(OUR_FLAGS_OWN -Wno-unused-parameter)
  add_c_compiler_flag_if_supported(OUR_FLAGS_OWN -Wno-missing-field-initializers)
  add_c_compiler_flag_if_supported(OUR_FLAGS_OWN -Wformat=2) # Warn about format strings.
  add_c_compiler_flag_if_supported(OUR_FLAGS_DEP -Wno-implicit-function-declaration)
  add_c_compiler_flag_if_supported(OUR_FLAGS_OWN -Wno-deprecated-copy)
  add_c_compiler_flag_if_supported(OUR_FLAGS_OWN -Wno-ignored-qualifiers)
  add_c_compiler_flag_if_supported(OUR_FLAGS_OWN -Wno-format-nonliteral)
  add_c_compiler_flag_if_supported(OUR_FLAGS_OWN -Wno-return-local-addr)
  add_c_compiler_flag_if_supported(OUR_FLAGS_OWN -Wno-implicit-fallthrough)
  add_c_compiler_flag_if_supported(OUR_FLAGS_OWN -Wno-cast-function-type)
  # TODO: Remove this....
endif()

if(NOT MSVC)
  check_c_compiler_flag("-O2;-Wp,-Werror;-D_FORTIFY_SOURCE=2" DEFINE_FORTIFY_SOURCE) # Some distributions define _FORTIFY_SOURCE by themselves.
endif()

########################################################################
# COMMON FUNCTIONS
########################################################################

function(set_glob VAR GLOBBING EXTS DIRECTORY) # ...
  set(GLOBS)
  foreach(ext ${EXTS})
    list(APPEND GLOBS "${DIRECTORY}/*.${ext}")
  endforeach()
  file(${GLOBBING} GLOB_RESULT ${GLOBS})
  list(SORT GLOB_RESULT)
  set(${VAR} ${GLOB_RESULT} PARENT_SCOPE)
endfunction()

function(set_src VAR GLOBBING DIRECTORY) # ...
  set_glob(${VAR} ${GLOBBING} "c;cpp;h" ${DIRECTORY} ${ARGN})
  set(${VAR} ${${VAR}} PARENT_SCOPE)
endfunction()

########################################################################
# INITIALIZE TARGET LISTS
########################################################################

set(TARGETS_OWN)
set(TARGETS_DEP ninslash-lua)

set(TARGETS_LINK) # Targets with a linking stage.

########################################################################
# DEPENDENCIES
########################################################################

function(set_extra_dirs_lib VARIABLE NAME)
  set("PATHS_${VARIABLE}_LIBDIR" PARENT_SCOPE)
  set("HINTS_${VARIABLE}_LIBDIR" PARENT_SCOPE)
  if(PREFER_BUNDLED_LIBS)
    set(TYPE HINTS)
  else()
    set(TYPE PATHS)
  endif()
  if(TARGET_BITS AND TARGET_OS)
    set(DIR "other/${NAME}/${TARGET_OS}/lib${TARGET_BITS}")
    set("${TYPE}_${VARIABLE}_LIBDIR" "${DIR}" PARENT_SCOPE)
    set("EXTRA_${VARIABLE}_LIBDIR" "${DIR}" PARENT_SCOPE)
  endif()
endfunction()

function(set_extra_dirs_include VARIABLE NAME LIBRARY)
  set("PATHS_${VARIABLE}_INCLUDEDIR" PARENT_SCOPE)
  set("HINTS_${VARIABLE}_INCLUDEDIR" PARENT_SCOPE)
  is_bundled(IS_BUNDLED "${LIBRARY}")
  if(IS_BUNDLED)
    set("HINTS_${VARIABLE}_INCLUDEDIR" "other/${NAME}/include" "other/${NAME}/include/${TARGET_OS}" PARENT_SCOPE)
  endif()
endfunction()

if(CMAKE_CROSSCOMPILING)
  set(CROSSCOMPILING_NO_CMAKE_SYSTEM_PATH NO_CMAKE_SYSTEM_PATH)
else()
  set(CROSSCOMPILING_NO_CMAKE_SYSTEM_PATH)
endif()

function(is_bundled VARIABLE PATH)
  if(PATH)
    string(FIND "${PATH}" "${PROJECT_SOURCE_DIR}" LOCAL_PATH_POS)
    if(LOCAL_PATH_POS EQUAL 0 AND TARGET_BITS AND TARGET_OS)
      set("${VARIABLE}" ON PARENT_SCOPE)
    else()
      set("${VARIABLE}" OFF PARENT_SCOPE)
    endif()
  else()
    set("${VARIABLE}" OFF PARENT_SCOPE)
  endif()
endfunction()

if(NOT CMAKE_CROSSCOMPILING)
  # Check for PkgConfig once so all the other `find_package` calls can do it
  # quietly.
  find_package(PkgConfig)
endif()
find_package(ZLIB)
find_package(Freetype)
find_package(Git)
find_package(Pnglite)
find_package(JPEG)
find_package(Python3)
find_package(SDL3)
find_package(Threads)
find_package(Wavpack)
find_package(GLEW)

if(TARGET_OS AND TARGET_OS STREQUAL "mac")
  find_program(DMG dmg)
  find_program(HFSPLUS hfsplus)
  find_program(NEWFS_HFS newfs_hfs)
  if(DMG AND HFSPLUS AND NEWFS_HFS)
    set(DMGTOOLS_FOUND ON)
  else()
    set(DMGTOOLS_FOUND OFF)
  endif()

  find_program(HDIUTIL hdiutil)
endif()

message(STATUS "******** Ninslash ********")
message(STATUS "Target OS: ${TARGET_OS} ${TARGET_BITS}bit")
message(STATUS "Compiler: ${CMAKE_CXX_COMPILER}")
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")

message(STATUS "Dependencies:")
function(show_dependency_status OUTPUT_NAME NAME)
  if(${NAME}_FOUND)
    if(${NAME}_BUNDLED)
      message(STATUS " * ${OUTPUT_NAME} not found (using bundled version)")
    else()
      message(STATUS " * ${OUTPUT_NAME} found")
    endif()
  else()
    message(STATUS " * ${OUTPUT_NAME} not found")
  endif()
endfunction()

if(TARGET_OS AND TARGET_OS STREQUAL "mac")
  show_dependency_status("Dmg tools" DMGTOOLS)
endif()

if(TARGET_OS AND TARGET_OS STREQUAL "mac")
  show_dependency_status("Hdiutil" HDIUTIL)
endif()

show_dependency_status("Freetype" FREETYPE)
show_dependency_status("Pnglite" PNGLITE)
show_dependency_status("JPEG" JPEG)
show_dependency_status("Python3" PYTHON3)
show_dependency_status("SDL3" SDL3)
show_dependency_status("Wavpack" WAVPACK)
show_dependency_status("Zlib" ZLIB)
show_dependency_status("GLEW" GLEW)

if(NOT(PYTHON3_FOUND))
  message(SEND_ERROR "You must install Python3 to compile Ninslash")
endif()

if(CLIENT AND NOT(FREETYPE_FOUND))
  message(SEND_ERROR "You must install Freetype to compile the Ninslash client")
endif()

if(CLIENT AND NOT(SDL3_FOUND))
  message(SEND_ERROR "You must install SDL3 to compile the Ninslash client")
endif()

if(CLIENT AND NOT(GLEW_FOUND))
  message(SEND_ERROR "You must install GLEW to compile the Ninslash client")
endif()

if(TARGET_OS STREQUAL "windows")
  set(PLATFORM_CLIENT)
  set(PLATFORM_CLIENT_LIBS opengl32 glu32 winmm comdlg32 ole32 shell32 userenv)
  set(PLATFORM_LIBS ws2_32) # Windows sockets
elseif(TARGET_OS STREQUAL "mac")
  find_library(COCOA Cocoa)
  find_library(OPENGL OpenGL)
  find_library(COREFOUNDATION CoreFoundation)
  # SDL3 on macOS uses a normal main(); no Cocoa SDLmain shim required.
  set(PLATFORM_CLIENT)
  set(PLATFORM_CLIENT_LIBS ${COCOA} ${OPENGL})
  set(PLATFORM_LIBS ${COREFOUNDATION})
else()
  set(PLATFORM_CLIENT)
  set(PLATFORM_CLIENT_LIBS GL GLU X11)
  if(TARGET_OS STREQUAL "linux")
    set(PLATFORM_LIBS rt) # clock_gettime for glibc < 2.17
  else()
    set(PLATFORM_LIBS)
  endif()
endif()

########################################################################
# DEPENDENCY COMPILATION
########################################################################

set_src(DEP_JSON_SRC GLOB src/engine/external/json-parser json.c json.h)
add_library(json EXCLUDE_FROM_ALL OBJECT ${DEP_JSON_SRC})

list(APPEND TARGETS_DEP json)
set(DEP_JSON $<TARGET_OBJECTS:json>)

########################################################################
# COPY DATA AND DLLS
########################################################################

file(COPY data DESTINATION .)
set(COPY_FILES
  ${FREETYPE_COPY_FILES}
  ${SDL3_COPY_FILES}
  autoexec.cfg
  autoexec_client.cfg
  storage.cfg
)
file(COPY ${COPY_FILES} DESTINATION .)

########################################################################
# CODE GENERATION
########################################################################

function(chash output_file)
  add_custom_command(OUTPUT ${output_file}
    COMMAND ${Python3_EXECUTABLE} scripts/cmd5.py ${ARGN}
      > "${PROJECT_BINARY_DIR}/${output_file}"
    DEPENDS scripts/cmd5.py ${ARGN}
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
  )
endfunction()

function(generate_source output_file script_parameter)
  add_custom_command(OUTPUT ${output_file}
    COMMAND ${Python3_EXECUTABLE} datasrc/compile.py ${script_parameter}
      > "${PROJECT_BINARY_DIR}/${output_file}"
    DEPENDS
      datasrc/compile.py
      datasrc/content.py
      datasrc/datatypes.py
      datasrc/network.py
      datasrc/weapon_types.py
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
  )
endfunction()

file(MAKE_DIRECTORY "${PROJECT_BINARY_DIR}/src/generated/")
chash("src/generated/nethash.cpp"
  "src/engine/shared/protocol.h"
  "${PROJECT_BINARY_DIR}/src/generated/protocol.h"
  "src/game/tuning.h"
  "src/game/gamecore.cpp"
)
generate_source("src/generated/game_data.cpp" "game_content_source")
generate_source("src/generated/game_data.h" "game_content_header")
generate_source("src/generated/protocol.cpp" "network_source")
generate_source("src/generated/protocol.h" "network_header")
file(STRINGS "${PROJECT_SOURCE_DIR}/data/weapons/official_manifest.txt" OFFICIAL_WEAPON_FILES)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${PROJECT_SOURCE_DIR}/data/weapons/official_manifest.txt")
list(TRANSFORM OFFICIAL_WEAPON_FILES PREPEND "data/weapons/")
add_custom_command(OUTPUT "${PROJECT_BINARY_DIR}/src/generated/weapon_dsl.inc"
  COMMAND ${Python3_EXECUTABLE} scripts/embed_binary.py
    --normalize-lf
    data/weapons/weapon_dsl.lua
    gs_aWeaponDslLua
    > "${PROJECT_BINARY_DIR}/src/generated/weapon_dsl.inc"
  DEPENDS scripts/embed_binary.py data/weapons/weapon_dsl.lua
  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
)
add_custom_command(OUTPUT "${PROJECT_BINARY_DIR}/src/generated/official_weapons.inc"
  COMMAND ${Python3_EXECUTABLE} scripts/embed_binary.py
    --normalize-lf
    @data/weapons/official_manifest.txt
    gs_aOfficialWeaponsLua
    > "${PROJECT_BINARY_DIR}/src/generated/official_weapons.inc"
  DEPENDS scripts/embed_binary.py data/weapons/official_manifest.txt ${OFFICIAL_WEAPON_FILES}
  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
)
add_custom_command(OUTPUT "${PROJECT_BINARY_DIR}/src/generated/pve_cards.inc"
  COMMAND ${Python3_EXECUTABLE} scripts/embed_binary.py
    data/pve/pve_cards.json
    gs_aPveCardsJson
    > "${PROJECT_BINARY_DIR}/src/generated/pve_cards.inc"
  DEPENDS scripts/embed_binary.py data/pve/pve_cards.json
  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
)
add_custom_command(OUTPUT "${PROJECT_BINARY_DIR}/src/generated/pve_contracts.inc"
  COMMAND ${Python3_EXECUTABLE} scripts/embed_binary.py
    data/pve/pve_contracts.json
    gs_aPveContractsJson
    > "${PROJECT_BINARY_DIR}/src/generated/pve_contracts.inc"
  DEPENDS scripts/embed_binary.py data/pve/pve_contracts.json
  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
)


########################################################################
# SHARED
########################################################################

# Sources
set_src(BASE GLOB_RECURSE src/base
  tl/algorithm.h
  tl/allocator.h
  tl/array.h
  tl/base.h
  tl/range.h
  tl/sorted_array.h
  tl/string.h
  tl/threading.h 
  detect.h
  math.h
  deterministic_random.h
  system.c
  system.h
  vmath.h
)

set_src(ENGINE_INTERFACE GLOB src/engine
  client.h
  config.h
  console.h
  demo.h
  editor.h
  engine.h
  friends.h
  gamepad.h
  graphics.h
  input.h
  kernel.h
  keys.h
  localization.h
  listen_server.h
  map.h
  masterserver.h
  platform_auth.h
  platform_services.h
  platform_transport.h
  message.h
  server.h
  serverbrowser.h
  sound.h
  storage.h
  textrender.h
)

set_src(ENGINE_SHARED GLOB src/engine/shared
  compression.cpp
  compression.h
  config_variables.h
  config.cpp
  config.h
  console.cpp
  console.h
  datafile.cpp
  datafile.h
  demo.cpp
  demo.h
  econ.cpp
  econ.h
  engine.cpp
  filecollection.cpp
  filecollection.h
  huffman.cpp
  huffman.h
  jobs.cpp
  jobs.h
  kernel.cpp
  linereader.cpp
  linereader.h
  map.cpp
  mapchecker.cpp
  mapchecker.h
  mapchunk.cpp
  mapchunk.h
  mappath.cpp
  mappath.h
  masterserver.cpp
  memheap.cpp
  memheap.h
  message.h
  netban.cpp
  netban.h
  network_client.cpp
  network_conn.cpp
  network_console_conn.cpp
  network_console.cpp
  network_server.cpp
  network.cpp
  network.h
  content_manifest.cpp
  content_manifest.h
  content_publish.cpp
  content_publish.h
  community_challenge.cpp
  community_challenge.h
  room_preset.cpp
  room_preset.h
  mod_api.cpp
  mod_api.h
  packer.cpp
  packer.h
  ringbuffer.cpp
  ringbuffer.h
  snapshot.cpp
  snapshot.h
  storage.cpp
  stream.cpp
  stream.h
)
set_src(MINIZIP_SRC GLOB src/engine/external/minizip
  ioapi.c
  ioapi.h
  unzip.c
  unzip.h
)
list(APPEND ENGINE_SHARED ${MINIZIP_SRC})
list(REMOVE_ITEM ENGINE_SHARED "${PROJECT_SOURCE_DIR}/src/engine/shared/mod_runtime.cpp" "src/engine/shared/mod_runtime.cpp")

set(ENGINE_GENERATED_SHARED src/generated/protocol.cpp src/generated/protocol.h)

set_src(GAME_SHARED GLOB src/game
  astar.cpp
  buildables.h
  collision.cpp
  collision.h
  gamevote.h
  gamecore.cpp
  gamecore.h
  layers.cpp
  layers.h
  localization.cpp
  localization.h
  mapitems.h
  pathfinding.cpp
  pathfinding.h
  tuning.h
  variables.h
  version.h
  voting.h
)
set_src(GAME_SHARED_WEAPONS GLOB src/game/weapons)
set_src(GAME_SHARED_PVE GLOB src/game/pve)
set_src(GAME_SHARED_CHALLENGE GLOB src/game/challenge)
list(APPEND GAME_SHARED ${GAME_SHARED_WEAPONS} ${GAME_SHARED_PVE} ${GAME_SHARED_CHALLENGE})

set(GAME_GENERATED_SHARED
  src/generated/nethash.cpp
  src/generated/protocol.h
  src/generated/game_data.cpp
  src/generated/game_data.h
  ${PROJECT_BINARY_DIR}/src/generated/official_weapons.inc
  ${PROJECT_BINARY_DIR}/src/generated/weapon_dsl.inc
  ${PROJECT_BINARY_DIR}/src/generated/pve_cards.inc
  ${PROJECT_BINARY_DIR}/src/generated/pve_contracts.inc
)

set(DEPS ${DEP_JSON} ${ZLIB_DEP})

# Libraries
set(LIBS
  ${CMAKE_THREAD_LIBS_INIT}
  ${ZLIB_LIBRARIES}
  ${PLATFORM_LIBS}
  ninslash-lua
)

# Targets
add_library(engine-shared EXCLUDE_FROM_ALL OBJECT ${ENGINE_INTERFACE} ${ENGINE_SHARED} ${ENGINE_GENERATED_SHARED} ${BASE})
target_compile_definitions(engine-shared PRIVATE NOUNCRYPT)
if(ENABLE_LUA_MODS)
  target_compile_definitions(engine-shared PRIVATE CONF_LUA_MOD_API)
endif()
add_library(game-shared EXCLUDE_FROM_ALL OBJECT ${GAME_SHARED} ${GAME_GENERATED_SHARED})
target_compile_definitions(game-shared PRIVATE CONF_LUA_WEAPONS)
target_link_libraries(game-shared PUBLIC ninslash-lua)
list(APPEND TARGETS_OWN engine-shared game-shared)

if(NINSLASH_BUILD_TESTS)
  add_executable(ninslash_test_industrial_boss tests/industrial_boss.cpp "${PROJECT_BINARY_DIR}/src/generated/protocol.h")
  target_include_directories(ninslash_test_industrial_boss PRIVATE ${PROJECT_BINARY_DIR}/src ${PROJECT_SOURCE_DIR}/src)
  add_test(NAME industrial_boss COMMAND ninslash_test_industrial_boss)
  add_executable(ninslash_test_skitter_matriarch tests/skitter_matriarch.cpp "${PROJECT_BINARY_DIR}/src/generated/protocol.h")
  target_include_directories(ninslash_test_skitter_matriarch PRIVATE ${PROJECT_BINARY_DIR}/src ${PROJECT_SOURCE_DIR}/src)
  add_test(NAME skitter_matriarch COMMAND ninslash_test_skitter_matriarch)
  add_executable(ninslash_test_boss_v5 tests/boss_v5.cpp "${PROJECT_BINARY_DIR}/src/generated/protocol.h")
  target_include_directories(ninslash_test_boss_v5 PRIVATE ${PROJECT_BINARY_DIR}/src ${PROJECT_SOURCE_DIR}/src)
  add_test(NAME boss_v5 COMMAND ninslash_test_boss_v5)
  add_executable(ninslash_test_mech_worm tests/mech_worm.cpp "${PROJECT_BINARY_DIR}/src/generated/protocol.h")
  target_include_directories(ninslash_test_mech_worm PRIVATE ${PROJECT_BINARY_DIR}/src ${PROJECT_SOURCE_DIR}/src)
  add_test(NAME mech_worm COMMAND ninslash_test_mech_worm)
  add_executable(ninslash_test_flail tests/flail.cpp)
  target_include_directories(ninslash_test_flail PRIVATE ${PROJECT_SOURCE_DIR}/src)
  add_test(NAME flail COMMAND ninslash_test_flail)
  add_executable(ninslash_test_scissors tests/scissors.cpp)
  target_include_directories(ninslash_test_scissors PRIVATE ${PROJECT_SOURCE_DIR}/src)
  add_test(NAME scissors COMMAND ninslash_test_scissors)
  add_executable(ninslash_test_tee_enemy tests/tee_enemy.cpp "${PROJECT_BINARY_DIR}/src/generated/protocol.h")
  target_include_directories(ninslash_test_tee_enemy PRIVATE ${PROJECT_BINARY_DIR}/src ${PROJECT_SOURCE_DIR}/src)
  add_test(NAME tee_enemy COMMAND ninslash_test_tee_enemy)
  add_executable(ninslash_test_special_weapons tests/special_weapons.cpp)
  target_include_directories(ninslash_test_special_weapons PRIVATE ${PROJECT_SOURCE_DIR}/src)
  add_test(NAME special_weapons COMMAND ninslash_test_special_weapons)

  enable_testing()
  set(NINSLASH_TEST_TARGETS ninslash_test_industrial_boss ninslash_test_skitter_matriarch ninslash_test_boss_v5 ninslash_test_mech_worm ninslash_test_flail ninslash_test_scissors ninslash_test_tee_enemy ninslash_test_special_weapons)
  add_executable(ninslash_weapon_balance
    tools/weapon_balance.cpp
    $<TARGET_OBJECTS:game-shared>
    $<TARGET_OBJECTS:engine-shared>
    $<TARGET_OBJECTS:json>
  )
  target_include_directories(ninslash_weapon_balance PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_weapon_balance ${LIBS})
  add_executable(ninslash_test_weapon_lua
    tests/weapon_lua.cpp
    $<TARGET_OBJECTS:game-shared>
    $<TARGET_OBJECTS:engine-shared>
    $<TARGET_OBJECTS:json>
  )
  target_include_directories(ninslash_test_weapon_lua PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_weapon_lua ${LIBS})
  add_test(NAME weapon_lua COMMAND ninslash_test_weapon_lua)
  list(APPEND NINSLASH_TEST_TARGETS ninslash_test_weapon_lua)
  add_executable(ninslash_test_invasion_skin_profiles
    tests/invasion_skin_profiles.cpp
    src/game/server/ai/inv/invasion_profile.cpp
    $<TARGET_OBJECTS:game-shared>
    $<TARGET_OBJECTS:engine-shared>
    $<TARGET_OBJECTS:json>
  )
  target_include_directories(ninslash_test_invasion_skin_profiles PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_invasion_skin_profiles ${LIBS})
  add_test(NAME invasion_skin_profiles COMMAND ninslash_test_invasion_skin_profiles)
  list(APPEND NINSLASH_TEST_TARGETS ninslash_test_invasion_skin_profiles)
  add_executable(ninslash_test_npc_slots
    tests/npc_slots.cpp
  )
  target_include_directories(ninslash_test_npc_slots PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  add_test(NAME npc_slots COMMAND ninslash_test_npc_slots)
  list(APPEND NINSLASH_TEST_TARGETS ninslash_test_npc_slots)
  add_executable(ninslash_test_objective_stand
    tests/objective_stand.cpp
  )
  add_test(NAME objective_stand COMMAND ninslash_test_objective_stand)
  list(APPEND NINSLASH_TEST_TARGETS ninslash_test_objective_stand)
  add_executable(ninslash_test_droid_control
    tests/droid_control.cpp
  )
  target_include_directories(ninslash_test_droid_control PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  add_test(NAME droid_control COMMAND ninslash_test_droid_control)
  list(APPEND NINSLASH_TEST_TARGETS ninslash_test_droid_control)
  add_executable(ninslash_test_droid_animation
    tests/droid_animation.cpp
    src/base/system.c
    "${PROJECT_BINARY_DIR}/src/generated/protocol.h"
  )
  target_include_directories(ninslash_test_droid_animation PRIVATE ${PROJECT_BINARY_DIR}/src ${PROJECT_SOURCE_DIR}/src)
  target_link_libraries(ninslash_test_droid_animation ${CMAKE_THREAD_LIBS_INIT} ${PLATFORM_LIBS})
  add_test(NAME droid_animation COMMAND ninslash_test_droid_animation)
  list(APPEND NINSLASH_TEST_TARGETS ninslash_test_droid_animation)
  add_executable(ninslash_test_foundry_warden_boss
    tests/foundry_warden.cpp
    "${PROJECT_BINARY_DIR}/src/generated/protocol.h"
  )
  target_include_directories(ninslash_test_foundry_warden_boss PRIVATE ${PROJECT_BINARY_DIR}/src ${PROJECT_SOURCE_DIR}/src)
  add_test(NAME foundry_warden_boss COMMAND ninslash_test_foundry_warden_boss)
  list(APPEND NINSLASH_TEST_TARGETS ninslash_test_foundry_warden_boss)
  add_executable(ninslash_test_foundry_warden
    design/foundry-warden/validate_native.cpp
    src/game/client/spine.cpp
    src/base/system.c
    src/engine/shared/config.cpp
    src/engine/shared/linereader.cpp
    src/engine/shared/stream.cpp
    "${PROJECT_BINARY_DIR}/src/generated/protocol.h"
    $<TARGET_OBJECTS:json>
  )
  target_include_directories(ninslash_test_foundry_warden PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_foundry_warden ${CMAKE_THREAD_LIBS_INIT} ${PLATFORM_LIBS})
  add_test(NAME foundry_warden_assets COMMAND ninslash_test_foundry_warden
    "${PROJECT_SOURCE_DIR}/data/anim/foundry_warden" warden-motion-v2)
  set_tests_properties(foundry_warden_assets PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
  add_test(NAME abyss_angler_assets COMMAND ninslash_test_foundry_warden
    "${PROJECT_SOURCE_DIR}/data/anim/abyss_angler" abyss-angler 9)
  set_tests_properties(abyss_angler_assets PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
  add_test(NAME rail_reaper_assets COMMAND ninslash_test_foundry_warden "${PROJECT_SOURCE_DIR}/data/anim/rail_reaper" rail-reaper 12)
  add_test(NAME skitter_matriarch_assets COMMAND ninslash_test_foundry_warden "${PROJECT_SOURCE_DIR}/data/anim/skitter_matriarch" skitter-matriarch 1)
  set_tests_properties(skitter_matriarch_assets PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
  set_tests_properties(rail_reaper_assets PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
  add_test(NAME bastion_strider_assets COMMAND ninslash_test_foundry_warden "${PROJECT_SOURCE_DIR}/data/anim/bastion_strider" bastion-strider 1)
  set_tests_properties(bastion_strider_assets PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
  add_test(NAME storm_seraph_assets COMMAND ninslash_test_foundry_warden "${PROJECT_SOURCE_DIR}/data/anim/storm_seraph" storm-seraph 1)
  set_tests_properties(storm_seraph_assets PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
  add_test(NAME siege_monolith_assets COMMAND ninslash_test_foundry_warden "${PROJECT_SOURCE_DIR}/data/anim/siege_monolith" siege-monolith 1)
  set_tests_properties(siege_monolith_assets PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
  list(APPEND NINSLASH_TEST_TARGETS ninslash_test_foundry_warden)
  add_executable(ninslash_test_abyss_angler
    tests/abyss_angler.cpp
    "${PROJECT_BINARY_DIR}/src/generated/protocol.h"
  )
  target_include_directories(ninslash_test_abyss_angler PRIVATE ${PROJECT_BINARY_DIR}/src ${PROJECT_SOURCE_DIR}/src)
  add_test(NAME abyss_angler_boss COMMAND ninslash_test_abyss_angler)
  list(APPEND NINSLASH_TEST_TARGETS ninslash_test_abyss_angler)
  add_executable(ninslash_test_weapon_lua_components
    tests/weapon_lua_components.cpp
    src/generated/game_data.h
    "${PROJECT_BINARY_DIR}/src/generated/weapon_dsl.inc"
    "${PROJECT_BINARY_DIR}/src/generated/official_weapons.inc"
    $<TARGET_OBJECTS:engine-shared>
    $<TARGET_OBJECTS:json>
  )
  # This target includes weapon_lua.cpp directly for isolated fault injection.
  # Prefer CMake's generated embeds over source-tree embeds left by Bam.
  target_include_directories(ninslash_test_weapon_lua_components BEFORE PRIVATE ${PROJECT_BINARY_DIR}/src ${PROJECT_SOURCE_DIR}/src)
  target_link_libraries(ninslash_test_weapon_lua_components ${LIBS})
  add_test(NAME weapon_lua_components COMMAND ninslash_test_weapon_lua_components)
  list(APPEND NINSLASH_TEST_TARGETS ninslash_test_weapon_lua_components)
  add_executable(ninslash_test_weapon_content_hash
    tests/weapon_content_hash.cpp
    $<TARGET_OBJECTS:game-shared>
    $<TARGET_OBJECTS:engine-shared>
    $<TARGET_OBJECTS:json>
  )
  target_include_directories(ninslash_test_weapon_content_hash PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_weapon_content_hash ${LIBS})
  add_test(NAME weapon_content_hash
    COMMAND ${Python3_EXECUTABLE} scripts/check_official_weapon_hash.py $<TARGET_FILE:ninslash_test_weapon_content_hash>)
  set_tests_properties(weapon_content_hash PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
  list(APPEND NINSLASH_TEST_TARGETS ninslash_test_weapon_content_hash)
  add_executable(ninslash_test_weapon_packages
    tests/weapon_packages.cpp
    $<TARGET_OBJECTS:game-shared>
    $<TARGET_OBJECTS:engine-shared>
    $<TARGET_OBJECTS:json>
  )
  target_include_directories(ninslash_test_weapon_packages PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_weapon_packages ${LIBS})
  add_test(NAME weapon_packages COMMAND ninslash_test_weapon_packages)
  set_tests_properties(weapon_packages PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
  list(APPEND NINSLASH_TEST_TARGETS ninslash_test_weapon_packages)
  add_executable(ninslash_test_weapon_script_runtime
    tests/weapon_script_runtime.cpp
    $<TARGET_OBJECTS:game-shared>
    $<TARGET_OBJECTS:engine-shared>
    $<TARGET_OBJECTS:json>
  )
  target_include_directories(ninslash_test_weapon_script_runtime PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_weapon_script_runtime ${LIBS})
  add_test(NAME weapon_script_runtime COMMAND ninslash_test_weapon_script_runtime)
  list(APPEND NINSLASH_TEST_TARGETS ninslash_test_weapon_script_runtime)

  add_executable(ninslash_test_challenge_script_runtime
    tests/challenge_script_runtime.cpp
    $<TARGET_OBJECTS:game-shared>
    $<TARGET_OBJECTS:engine-shared>
    $<TARGET_OBJECTS:json>
  )
  target_include_directories(ninslash_test_challenge_script_runtime PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_challenge_script_runtime ${LIBS})
  add_test(NAME challenge_script_runtime COMMAND ninslash_test_challenge_script_runtime)
  list(APPEND NINSLASH_TEST_TARGETS ninslash_test_challenge_script_runtime)
  add_executable(ninslash_test_weapon_presentation_runtime tests/weapon_presentation_runtime.cpp $<TARGET_OBJECTS:game-shared> $<TARGET_OBJECTS:engine-shared> $<TARGET_OBJECTS:json>)
  target_include_directories(ninslash_test_weapon_presentation_runtime PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_weapon_presentation_runtime ${LIBS})
  add_test(NAME weapon_presentation_runtime COMMAND ninslash_test_weapon_presentation_runtime)
	add_test(NAME weapon_float_literals
		COMMAND ${Python3_EXECUTABLE} scripts/normalize_weapon_floats.py)
	set_tests_properties(weapon_float_literals PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
	add_test(NAME weapon_lua_format
		COMMAND ${Python3_EXECUTABLE} scripts/format_weapon_lua.py)
	set_tests_properties(weapon_lua_format PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
	add_test(NAME weapon_visual_baseline
		COMMAND ${Python3_EXECUTABLE} scripts/export_legacy_weapon_visuals.py)
	set_tests_properties(weapon_visual_baseline PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
	add_test(NAME steam_platform_render
		COMMAND ${Python3_EXECUTABLE} tests/check_steam_platform_render.py)
	set_tests_properties(steam_platform_render PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
	if(UNIX)
		add_test(NAME steam_password_prompt
			COMMAND ${Python3_EXECUTABLE} tests/check_steam_password_prompt.py)
		set_tests_properties(steam_password_prompt PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
	endif()
  list(APPEND NINSLASH_TEST_TARGETS ninslash_test_weapon_presentation_runtime)
  add_executable(ninslash_test_input_processing tests/input_processing.cpp)
  target_include_directories(ninslash_test_input_processing PRIVATE ${PROJECT_SOURCE_DIR}/src)
  add_test(NAME input_processing COMMAND ninslash_test_input_processing)
  list(APPEND NINSLASH_TEST_TARGETS ninslash_test_input_processing)
  add_executable(ninslash_test_sound_mix tests/sound_mix.cpp)
  target_include_directories(ninslash_test_sound_mix PRIVATE ${PROJECT_SOURCE_DIR}/src)
  add_test(NAME sound_mix COMMAND ninslash_test_sound_mix)
  list(APPEND NINSLASH_TEST_TARGETS ninslash_test_sound_mix)
  add_executable(ninslash_test_deterministic_random tests/deterministic_random.cpp)
  target_include_directories(ninslash_test_deterministic_random PRIVATE ${PROJECT_SOURCE_DIR}/src)
  add_test(NAME deterministic_random COMMAND ninslash_test_deterministic_random)
  list(APPEND NINSLASH_TEST_TARGETS ninslash_test_deterministic_random)
  add_executable(ninslash_test_pve_definitions
    tests/pve_definitions.cpp
    src/game/pve/pve_roguelite.cpp
    "${PROJECT_BINARY_DIR}/src/generated/pve_cards.inc"
    "${PROJECT_BINARY_DIR}/src/generated/pve_contracts.inc"
    $<TARGET_OBJECTS:engine-shared>
    $<TARGET_OBJECTS:json>
  )
  target_include_directories(ninslash_test_pve_definitions PRIVATE
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_BINARY_DIR}/src
  )
  target_link_libraries(ninslash_test_pve_definitions ${LIBS})
  add_test(NAME pve_definitions COMMAND ninslash_test_pve_definitions)
  add_executable(ninslash_test_pve_replay_rules
    tests/pve_replay_rules.cpp
    src/game/pve/pve_roguelite.cpp
    "${PROJECT_BINARY_DIR}/src/generated/pve_cards.inc"
    "${PROJECT_BINARY_DIR}/src/generated/pve_contracts.inc"
    $<TARGET_OBJECTS:engine-shared>
    $<TARGET_OBJECTS:json>
  )
  target_include_directories(ninslash_test_pve_replay_rules PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_pve_replay_rules ${LIBS})
  add_test(NAME pve_replay_rules COMMAND ninslash_test_pve_replay_rules)
  list(APPEND NINSLASH_TEST_TARGETS ninslash_test_pve_replay_rules)
  add_executable(ninslash_test_pve_progress
    tests/pve_progress_storage.cpp
    src/game/client/pve_progress_storage.cpp
    $<TARGET_OBJECTS:engine-shared>
    $<TARGET_OBJECTS:json>
  )
  target_include_directories(ninslash_test_pve_progress PRIVATE
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_BINARY_DIR}/src
  )
  target_link_libraries(ninslash_test_pve_progress ${LIBS})
  file(MAKE_DIRECTORY "${PROJECT_BINARY_DIR}/test-home")
  add_test(NAME pve_progress_storage COMMAND ninslash_test_pve_progress)
  set_tests_properties(pve_progress_storage PROPERTIES
    ENVIRONMENT "HOME=${PROJECT_BINARY_DIR}/test-home"
  )
  add_executable(ninslash_test_expedition_save
    tests/expedition_save.cpp
    src/game/pve/expedition_save.cpp
    $<TARGET_OBJECTS:engine-shared>
    $<TARGET_OBJECTS:json>
  )
  target_include_directories(ninslash_test_expedition_save PRIVATE
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_BINARY_DIR}/src
  )
  target_link_libraries(ninslash_test_expedition_save ${LIBS})
  add_test(NAME expedition_save COMMAND ninslash_test_expedition_save)
  set_tests_properties(expedition_save PROPERTIES
    ENVIRONMENT "HOME=${PROJECT_BINARY_DIR}/test-home"
  )
  list(APPEND NINSLASH_TEST_TARGETS ninslash_test_expedition_save)
  add_executable(ninslash_test_content_manifest
    tests/content_manifest.cpp
    $<TARGET_OBJECTS:engine-shared>
    $<TARGET_OBJECTS:json>
  )
  target_include_directories(ninslash_test_content_manifest PRIVATE ${PROJECT_SOURCE_DIR}/src)
  if(ENABLE_LUA_MODS)
    target_compile_definitions(ninslash_test_content_manifest PRIVATE CONF_LUA_MOD_API)
  endif()
  target_link_libraries(ninslash_test_content_manifest ${LIBS})
  add_test(NAME content_manifest COMMAND ninslash_test_content_manifest)
  add_executable(ninslash_test_network_transport
    tests/network_transport.cpp
    $<TARGET_OBJECTS:engine-shared>
    $<TARGET_OBJECTS:json>
  )
  target_include_directories(ninslash_test_network_transport PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_network_transport ${LIBS})
  add_test(NAME network_transport COMMAND ninslash_test_network_transport)
  add_executable(ninslash_test_memory_thread_safety
    tests/memory_thread_safety.cpp
    $<TARGET_OBJECTS:engine-shared>
    $<TARGET_OBJECTS:json>
  )
  target_include_directories(ninslash_test_memory_thread_safety PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_memory_thread_safety ${LIBS})
  add_test(NAME memory_thread_safety COMMAND ninslash_test_memory_thread_safety)
  add_executable(ninslash_test_platform_event_queue
    tests/platform_event_queue.cpp
    $<TARGET_OBJECTS:engine-shared>
    $<TARGET_OBJECTS:json>
  )
  target_include_directories(ninslash_test_platform_event_queue PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_platform_event_queue ${LIBS})
  add_test(NAME platform_event_queue COMMAND ninslash_test_platform_event_queue)
  add_executable(ninslash_test_platform_server_metadata tests/platform_server_metadata.cpp $<TARGET_OBJECTS:engine-shared> $<TARGET_OBJECTS:json>)
  target_include_directories(ninslash_test_platform_server_metadata PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_platform_server_metadata ${LIBS})
  add_test(NAME platform_server_metadata COMMAND ninslash_test_platform_server_metadata)
  add_executable(ninslash_test_platform_auth_policy tests/platform_auth_policy.cpp)
  target_include_directories(ninslash_test_platform_auth_policy PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  add_test(NAME platform_auth_policy COMMAND ninslash_test_platform_auth_policy)
  add_executable(ninslash_test_invasion_map_bands tests/invasion_map_bands.cpp)
  target_include_directories(ninslash_test_invasion_map_bands PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  add_test(NAME invasion_map_bands COMMAND ninslash_test_invasion_map_bands)
  add_executable(ninslash_test_cloud_profile_policy tests/cloud_profile_policy.cpp)
  target_include_directories(ninslash_test_cloud_profile_policy PRIVATE ${PROJECT_SOURCE_DIR}/src)
  add_test(NAME cloud_profile_policy COMMAND ninslash_test_cloud_profile_policy)
  list(APPEND NINSLASH_TEST_TARGETS ninslash_test_cloud_profile_policy)
  add_executable(ninslash_test_cloud_profile_storage
    tests/cloud_profile_storage.cpp
    src/game/client/cloud_profile.cpp
    $<TARGET_OBJECTS:engine-shared>
    $<TARGET_OBJECTS:json>
  )
  target_include_directories(ninslash_test_cloud_profile_storage PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_cloud_profile_storage ${LIBS})
  add_test(NAME cloud_profile_storage COMMAND ninslash_test_cloud_profile_storage)
  list(APPEND NINSLASH_TEST_TARGETS ninslash_test_cloud_profile_storage)

  add_executable(ninslash_test_room_creation tests/room_creation.cpp $<TARGET_OBJECTS:engine-shared> $<TARGET_OBJECTS:json>)
  target_include_directories(ninslash_test_room_creation PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_room_creation ${LIBS})
  add_test(NAME room_creation COMMAND ninslash_test_room_creation)
  set_tests_properties(room_creation PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")

  add_executable(ninslash_test_gamevote tests/gamevote.cpp $<TARGET_OBJECTS:engine-shared> $<TARGET_OBJECTS:json>)
  target_include_directories(ninslash_test_gamevote PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_gamevote ${LIBS})
  add_test(NAME gamevote COMMAND ninslash_test_gamevote)
  set_tests_properties(gamevote PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")

  add_executable(ninslash_test_inventory_logic tests/inventory_logic.cpp)
  target_include_directories(ninslash_test_inventory_logic PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_inventory_logic ${LIBS})
  add_test(NAME inventory_logic COMMAND ninslash_test_inventory_logic)
  set_tests_properties(inventory_logic PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")

  add_executable(ninslash_test_build_placement_logic tests/build_placement_logic.cpp)
  target_include_directories(ninslash_test_build_placement_logic PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_build_placement_logic ${LIBS})
  add_test(NAME build_placement_logic COMMAND ninslash_test_build_placement_logic)

  add_executable(ninslash_test_menu_home tests/menu_home.cpp)
  target_include_directories(ninslash_test_menu_home PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  add_test(NAME menu_home COMMAND ninslash_test_menu_home)

  add_executable(ninslash_test_ui_clip tests/ui_clip.cpp)
  target_include_directories(ninslash_test_ui_clip PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  add_test(NAME ui_clip COMMAND ninslash_test_ui_clip)

  add_executable(ninslash_test_menu_expedition tests/menu_expedition.cpp)
  target_include_directories(ninslash_test_menu_expedition PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  add_test(NAME menu_expedition COMMAND ninslash_test_menu_expedition)

  add_executable(ninslash_test_tutorial_state tests/tutorial_state.cpp)
  target_include_directories(ninslash_test_tutorial_state PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  add_test(NAME tutorial_state COMMAND ninslash_test_tutorial_state)

  add_executable(ninslash_test_tutorial_controller_type tests/tutorial_controller_type.cpp)
  target_include_directories(ninslash_test_tutorial_controller_type PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  add_test(NAME tutorial_controller_type COMMAND ninslash_test_tutorial_controller_type)

  add_executable(ninslash_test_listen_server_entity_names tests/listen_server_entity_names.cpp $<TARGET_OBJECTS:engine-shared> $<TARGET_OBJECTS:json>)
  target_include_directories(ninslash_test_listen_server_entity_names PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_listen_server_entity_names ${LIBS})
  add_test(NAME listen_server_entity_names COMMAND ninslash_test_listen_server_entity_names)
  add_executable(ninslash_test_platform_ban tests/platform_ban.cpp src/engine/server/platform_ban.cpp $<TARGET_OBJECTS:engine-shared> $<TARGET_OBJECTS:json>)
  target_include_directories(ninslash_test_platform_ban PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_platform_ban ${LIBS})
  file(MAKE_DIRECTORY "${PROJECT_BINARY_DIR}/platform-ban-test-home")
  add_test(NAME platform_ban COMMAND ninslash_test_platform_ban)
  set_tests_properties(platform_ban PROPERTIES ENVIRONMENT "HOME=${PROJECT_BINARY_DIR}/platform-ban-test-home")
  add_executable(ninslash_test_sha256 tests/sha256.cpp $<TARGET_OBJECTS:engine-shared> $<TARGET_OBJECTS:json>)
  target_include_directories(ninslash_test_sha256 PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_sha256 ${LIBS})
  add_test(NAME sha256 COMMAND ninslash_test_sha256)
  add_executable(ninslash_test_mapchunk tests/mapchunk.cpp $<TARGET_OBJECTS:engine-shared> $<TARGET_OBJECTS:json>)
  target_include_directories(ninslash_test_mapchunk PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_mapchunk ${LIBS})
  add_test(NAME mapchunk COMMAND ninslash_test_mapchunk)
  add_executable(ninslash_test_roam_mapgen tests/roam_mapgen.cpp $<TARGET_OBJECTS:engine-shared> $<TARGET_OBJECTS:json>)
  target_include_directories(ninslash_test_roam_mapgen PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_roam_mapgen ${LIBS})
  add_test(NAME roam_mapgen COMMAND ninslash_test_roam_mapgen)
  add_executable(ninslash_test_content_package tests/content_package.cpp $<TARGET_OBJECTS:engine-shared> $<TARGET_OBJECTS:json>)
  target_include_directories(ninslash_test_content_package PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_content_package ${LIBS})
  add_test(NAME content_package COMMAND ninslash_test_content_package)
  set(CONTENT_IMPORT_FIXTURES "${PROJECT_BINARY_DIR}/content-import-fixtures")
  add_custom_command(
    OUTPUT "${CONTENT_IMPORT_FIXTURES}/friendly.zip"
    COMMAND ${Python3_EXECUTABLE} tests/create_content_import_fixtures.py examples/workshop_weapon "${CONTENT_IMPORT_FIXTURES}"
    DEPENDS tests/create_content_import_fixtures.py
      examples/workshop_weapon/ninslash_content.json
      examples/workshop_weapon/plasma.weapon.lua
      examples/workshop_weapon/plasma.weapon_runtime.lua
      examples/workshop_weapon/plasma.weapon_presentation.lua
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
  )
  add_custom_target(ninslash_content_import_fixtures DEPENDS "${CONTENT_IMPORT_FIXTURES}/friendly.zip")
  add_executable(ninslash_test_content_package_import tests/content_package_import.cpp $<TARGET_OBJECTS:engine-shared> $<TARGET_OBJECTS:json>)
  # version.h includes generated/nethash.cpp; wait for its owning target on clean builds.
  add_dependencies(ninslash_test_content_package_import ninslash_content_import_fixtures game-shared)
  target_include_directories(ninslash_test_content_package_import PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_content_package_import ${LIBS})
  add_test(NAME content_package_import COMMAND ninslash_test_content_package_import "${CONTENT_IMPORT_FIXTURES}")
  add_executable(ninslash_test_server_mod_manager
    tests/server_mod_manager.cpp
    src/engine/server/server_mod_manager.cpp
    $<TARGET_OBJECTS:game-shared>
    $<TARGET_OBJECTS:engine-shared>
    $<TARGET_OBJECTS:json>
  )
  add_dependencies(ninslash_test_server_mod_manager ninslash_content_import_fixtures)
  target_include_directories(ninslash_test_server_mod_manager PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_server_mod_manager ${LIBS})
  add_test(NAME server_mod_manager COMMAND ninslash_test_server_mod_manager "${CONTENT_IMPORT_FIXTURES}")
  list(APPEND NINSLASH_TEST_TARGETS ninslash_test_server_mod_manager)
  add_executable(ninslash_test_content_collection tests/content_collection.cpp $<TARGET_OBJECTS:engine-shared> $<TARGET_OBJECTS:json>)
  target_include_directories(ninslash_test_content_collection PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_content_collection ${LIBS})
  add_test(NAME content_collection COMMAND ninslash_test_content_collection)
  add_executable(ninslash_test_community_challenge tests/community_challenge.cpp $<TARGET_OBJECTS:engine-shared> $<TARGET_OBJECTS:json>)
  target_include_directories(ninslash_test_community_challenge PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_community_challenge ${LIBS})
  add_test(NAME community_challenge COMMAND ninslash_test_community_challenge)
  add_executable(ninslash_test_room_preset tests/room_preset.cpp $<TARGET_OBJECTS:engine-shared> $<TARGET_OBJECTS:json>)
  target_include_directories(ninslash_test_room_preset PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_room_preset ${LIBS})
  add_test(NAME room_preset COMMAND ninslash_test_room_preset)
  add_executable(ninslash_test_content_publish tests/content_publish.cpp $<TARGET_OBJECTS:engine-shared> $<TARGET_OBJECTS:json>)
  target_include_directories(ninslash_test_content_publish PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
  target_link_libraries(ninslash_test_content_publish ${LIBS})
  add_test(NAME content_publish COMMAND ninslash_test_content_publish)
  if(ENABLE_LUA_MODS)
    add_executable(ninslash_test_lua_mod_runtime
      tests/lua_mod_runtime.cpp
      src/engine/shared/mod_runtime.cpp
      $<TARGET_OBJECTS:engine-shared>
      $<TARGET_OBJECTS:json>
    )
    target_compile_definitions(ninslash_test_lua_mod_runtime PRIVATE CONF_LUA_MODS LUA_MOD_MEMORY_LIMIT=${LUA_MOD_MEMORY_LIMIT} LUA_MOD_INSTRUCTION_BUDGET=${LUA_MOD_INSTRUCTION_BUDGET})
    target_include_directories(ninslash_test_lua_mod_runtime PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
    target_link_libraries(ninslash_test_lua_mod_runtime ninslash-lua ${LIBS})
    add_test(NAME lua_mod_runtime COMMAND ninslash_test_lua_mod_runtime)
    add_executable(ninslash_test_mod_server_runtime
      tests/mod_server_runtime.cpp
      src/engine/server/mod_server.cpp
      src/engine/shared/mod_runtime.cpp
      $<TARGET_OBJECTS:game-shared>
      $<TARGET_OBJECTS:engine-shared>
      $<TARGET_OBJECTS:json>
    )
    target_compile_definitions(ninslash_test_mod_server_runtime PRIVATE CONF_LUA_MODS LUA_MOD_MEMORY_LIMIT=${LUA_MOD_MEMORY_LIMIT} LUA_MOD_INSTRUCTION_BUDGET=${LUA_MOD_INSTRUCTION_BUDGET})
    target_include_directories(ninslash_test_mod_server_runtime PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
    target_link_libraries(ninslash_test_mod_server_runtime ninslash-lua ${LIBS})
    add_test(NAME mod_server_runtime COMMAND ninslash_test_mod_server_runtime)
    list(APPEND NINSLASH_TEST_TARGETS ninslash_test_lua_mod_runtime ninslash_test_mod_server_runtime)
  endif()
  list(APPEND NINSLASH_TEST_TARGETS
    ninslash_test_pve_progress
    ninslash_test_content_manifest
    ninslash_test_network_transport
    ninslash_test_memory_thread_safety
    ninslash_test_platform_event_queue
    ninslash_test_platform_server_metadata
    ninslash_test_platform_auth_policy
    ninslash_test_invasion_map_bands
    ninslash_test_platform_ban
    ninslash_test_sha256
    ninslash_test_content_package
    ninslash_test_content_collection
    ninslash_test_community_challenge
    ninslash_test_room_preset
    ninslash_test_content_publish
  )
  # Test executables consuming engine-shared also need the bundled compression
  # objects on Windows (system ZLIB_LIBRARIES is empty in that configuration).
  get_property(LOCAL_TEST_TARGETS DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
  foreach(TEST_BINARY IN LISTS LOCAL_TEST_TARGETS)
    if(TEST_BINARY MATCHES "^ninslash_(test_|weapon_balance)")
      get_target_property(TEST_SOURCES ${TEST_BINARY} SOURCES)
      if(ZLIB_DEP AND NOT "${TEST_SOURCES}" MATCHES "TARGET_OBJECTS:zlib")
        target_sources(${TEST_BINARY} PRIVATE ${ZLIB_DEP})
      endif()
      if(MINGW)
        target_link_libraries(${TEST_BINARY} -static)
      endif()
    endif()
  endforeach()
  # These focused tests use assert() for both checks and fixture operations.
  # Keep assertions active even when the test build itself is Release.
  foreach(TEST_TARGET IN LISTS NINSLASH_TEST_TARGETS)
    if(MSVC)
      target_compile_options(${TEST_TARGET} PRIVATE /UNDEBUG)
    else()
      target_compile_options(${TEST_TARGET} PRIVATE -UNDEBUG)
    endif()
  endforeach()
endif()

########################################################################
# CLIENT
########################################################################

if(CLIENT)
  # Sources
  set_src(ENGINE_CLIENT GLOB src/engine/client
    backend_sdl.cpp
    backend_sdl.h
    client.cpp
    client.h
    friends.cpp
    friends.h
    gamepad.cpp
    gamepad.h
    glshader.cpp
    glshader.h
    graphics_threaded.cpp
    graphics_threaded.h
    input.cpp
    input.h
    keynames.h
    platform_services.cpp
    serverbrowser.cpp
    serverbrowser.h
    sound.cpp
    sound.h
    text.cpp
    video.cpp
    video.h
  )
  set_src(GAME_CLIENT GLOB_RECURSE src/game/client 
    components/ball.cpp
    components/ball.h
    components/binds.cpp
    components/binds.h
    components/block.cpp
    components/block.h
    components/blood.cpp
    components/blood.h
    components/brains.cpp
    components/brains.h
    components/broadcast.cpp
    components/broadcast.h
    components/buildings.cpp
    components/buildings.h
    components/buildings2.cpp
    components/buildings2.h
    components/build_placement.cpp
    components/build_placement.h
    components/build_placement_logic.h
    components/camera.cpp
    components/camera.h
    components/cbelt.cpp
    components/cbelt.h
    components/chat.cpp
    components/chat.h
    components/console.cpp
    components/console.h
    components/controls.cpp
    components/controls.h
    components/countryflags.cpp
    components/countryflags.h
    components/damageind.cpp
    components/damageind.h
    components/debughud.cpp
    components/debughud.h
    components/droids.cpp
    components/droids.h
    components/effects.cpp
    components/effects.h
    components/flow.cpp
    components/flow.h
    components/fluid.cpp
    components/fluid.h
    components/gamevote.cpp
    components/gamevote.h
    components/guts.cpp
    components/guts.h
    components/hud.cpp
    components/hud.h
    components/inventory.cpp
    components/inventory.h
    components/items.cpp
    components/items.h
    components/killmessages.cpp
    components/killmessages.h
    components/light.cpp
    components/light.h
    components/mapimages.cpp
    components/mapimages.h
    components/maplayers.cpp
    components/maplayers.h
    components/menus_browser.cpp
    components/menus_demo.cpp
    components/menus_ingame.cpp
    components/menus_settings.cpp
    components/menus.cpp
    components/menus.h
    components/motd.cpp
    components/motd.h
    components/nameplates.cpp
    components/nameplates.h
    components/particles.cpp
    components/particles.h
    components/picker.cpp
    components/picker.h
    components/players.cpp
    components/players.h
    components/pve_roguelite.cpp
    components/pve_roguelite.h
    cloud_profile.cpp
    cloud_profile.h
    weapon_resources.cpp
    weapon_resources.h
    pve_progress_storage.cpp
    pve_progress_storage.h
    local_game_modes.h
    room_creation.h
    components/radar.cpp
    components/radar.h
    components/scoreboard.cpp
    components/scoreboard.h
    components/skins.cpp
    components/skins.h
    components/sounds.cpp
    components/sounds.h
    components/spark.cpp
    components/spark.h
    components/spectator.cpp
    components/spectator.h
    components/splatter.cpp
    components/splatter.h
    components/tracer.cpp
    components/tracer.h
    components/voting.cpp
    components/voting.h
    components/weapons.cpp
    components/weapons.h
    customstuff/droidanim.cpp
    customstuff/droidanim.h
    customstuff/playerinfo.cpp
    customstuff/playerinfo.h
    animdata.cpp
    animdata.h
    component.h
    customstuff.cpp
    customstuff.h
    gameclient.cpp
    gameclient.h
    lineinput.cpp
    lineinput.h
    render_anim.inl
    render_map.cpp
    render.cpp
    render.h
    skelebank.cpp
    skelebank.h
    spine.cpp
    spine.h
    ui.cpp
    ui.h
    ui_scrollregion.cpp
    ui_scrollregion.h
  )
  set_src(GAME_EDITOR GLOB src/game/editor
    auto_map.cpp
    auto_map.h
    editor.cpp
    editor.h
    generator.cpp
    generator.h
    io.cpp
    layer_game.cpp
    layer_quads.cpp
    layer_tiles.cpp
    popups.cpp
    room.cpp
    room.h
  )

  set(CLIENT_SRC ${ENGINE_CLIENT} ${PLATFORM_CLIENT} ${GAME_CLIENT} ${GAME_EDITOR})

  set(DEPS_CLIENT ${DEPS} ${GLEW_DEP} ${PNGLITE_DEP} ${WAVPACK_DEP})

  # Libraries
  set(LIBS_CLIENT
    ${LIBS}
    ${FREETYPE_LIBRARIES}
    ${PNGLITE_LIBRARIES}
    ${SDL3_LIBRARIES}
    ${WAVPACK_LIBRARIES}
    ${PLATFORM_CLIENT_LIBS}
    ${GLEW_LIBRARIES}
  )

  if(TARGET_OS STREQUAL "windows")
    set(CLIENT_ICON "other/icons/${CLIENT_EXECUTABLE}.rc")
  else()
    unset(CLIENT_ICON)
  endif()

  # Target
  set(TARGET_CLIENT ${CLIENT_EXECUTABLE})

  set(TARGET_CLIENT_SOURCES ${CLIENT_SRC})

  if(DEFINED CLIENT_ICON AND CLIENT_ICON)
    list(APPEND TARGET_CLIENT_SOURCES ${CLIENT_ICON})
  endif()

  if(DEFINED CLIENT_MANIFEST AND CLIENT_MANIFEST)
    list(APPEND TARGET_CLIENT_SOURCES ${CLIENT_MANIFEST})
  endif()

  if(DEFINED DEPS_CLIENT AND DEPS_CLIENT)
    list(APPEND TARGET_CLIENT_SOURCES ${DEPS_CLIENT})
  endif()

  list(APPEND TARGET_CLIENT_SOURCES
    $<TARGET_OBJECTS:engine-shared>
    $<TARGET_OBJECTS:game-shared>
  )

  list(REMOVE_ITEM TARGET_CLIENT_SOURCES "")

  add_executable(${TARGET_CLIENT} ${TARGET_CLIENT_SOURCES})
  target_link_libraries(${TARGET_CLIENT} ${LIBS_CLIENT})
  if(TARGET_OS STREQUAL "windows")
    set_target_properties(${TARGET_CLIENT} PROPERTIES WIN32_EXECUTABLE TRUE)
  endif()

  if(JPEG_FOUND)
    target_compile_definitions(${TARGET_CLIENT} PRIVATE CONF_JPEG)
    target_include_directories(${TARGET_CLIENT} PRIVATE ${JPEG_INCLUDE_DIRS})
    target_link_libraries(${TARGET_CLIENT} ${JPEG_LIBRARIES})
  endif()

  if(ENABLE_STEAMWORKS)
    target_compile_definitions(${TARGET_CLIENT} PRIVATE
      CONF_STEAMWORKS
      STEAM_APP_ID=${STEAM_APP_ID}
      STEAM_PLAYTEST_APP_ID=${STEAM_PLAYTEST_APP_ID}
      STEAM_GAMESERVER_APP_ID=${STEAM_GAMESERVER_APP_ID})
    target_include_directories(${TARGET_CLIENT} PRIVATE "${STEAMWORKS_SDK_ROOT}/public/steam")
    if(TARGET_OS STREQUAL "windows")
      if(STEAMWORKS_MINGW_IMPORT_TARGET)
        add_dependencies(${TARGET_CLIENT} ${STEAMWORKS_MINGW_IMPORT_TARGET})
      endif()
      target_link_libraries(${TARGET_CLIENT} "${STEAMWORKS_WINDOWS_API_LIBRARY}")
      add_custom_command(TARGET ${TARGET_CLIENT} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
          "${STEAMWORKS_WINDOWS_API_DLL}"
          "$<TARGET_FILE_DIR:${TARGET_CLIENT}>")
    elseif(TARGET_OS STREQUAL "linux")
      target_link_libraries(${TARGET_CLIENT} "${STEAMWORKS_LINUX_API}")
      set_target_properties(${TARGET_CLIENT} PROPERTIES BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "\$ORIGIN")
      add_custom_command(TARGET ${TARGET_CLIENT} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
          "${STEAMWORKS_LINUX_API}"
          "$<TARGET_FILE_DIR:${TARGET_CLIENT}>")
    elseif(TARGET_OS STREQUAL "mac")
      target_link_libraries(${TARGET_CLIENT} "${STEAMWORKS_SDK_ROOT}/redistributable_bin/osx/libsteam_api.dylib")
      set_target_properties(${TARGET_CLIENT} PROPERTIES BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "@loader_path")
      add_custom_command(TARGET ${TARGET_CLIENT} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
          "${STEAMWORKS_SDK_ROOT}/redistributable_bin/osx/libsteam_api.dylib"
          "$<TARGET_FILE_DIR:${TARGET_CLIENT}>")
    else()
      message(FATAL_ERROR "Steamworks release integration is supported only on Windows, Linux and macOS")
    endif()
  endif()

  if(ENABLE_STEAM_LISTEN_SERVER)
    target_compile_definitions(${TARGET_CLIENT} PRIVATE CONF_STEAM_LISTEN_SERVER)
  endif()

  if(TARGET_OS STREQUAL "windows")
    foreach(copy_file ${FREETYPE_COPY_FILES} ${SDL3_COPY_FILES})
      add_custom_command(TARGET ${TARGET_CLIENT} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
          "${PROJECT_SOURCE_DIR}/${copy_file}"
          "$<TARGET_FILE_DIR:${TARGET_CLIENT}>"
      )
    endforeach()
  endif()

  target_include_directories(${TARGET_CLIENT} PRIVATE
    ${FREETYPE_INCLUDE_DIRS}
    ${PNGLITE_INCLUDE_DIRS}
    ${SDL3_INCLUDE_DIRS}
    ${WAVPACK_INCLUDE_DIRS}
    ${GLEW_INCLUDE_DIRS}
  )

  set(PARAMS "${WAVPACK_INCLUDE_DIRS};${WAVPACK_INCLUDE_DIRS}")
  if(NOT(WAVPACK_OPEN_FILE_INPUT_EX_PARAMS STREQUAL PARAMS))
    unset(WAVPACK_OPEN_FILE_INPUT_EX CACHE)
  endif()
  set(WAVPACK_OPEN_FILE_INPUT_EX_PARAMS "${PARAMS}" CACHE INTERNAL "")

  set(CMAKE_REQUIRED_INCLUDES ${ORIGINAL_CMAKE_REQUIRED_INCLUDES} ${WAVPACK_INCLUDE_DIRS})
  set(CMAKE_REQUIRED_LIBRARIES ${ORIGINAL_CMAKE_REQUIRED_LIBRARIES} ${WAVPACK_LIBRARIES})
  check_symbol_exists(WavpackOpenFileInputEx wavpack.h WAVPACK_OPEN_FILE_INPUT_EX)
  set(CMAKE_REQUIRED_INCLUDES ${ORIGINAL_CMAKE_REQUIRED_INCLUDES})
  set(CMAKE_REQUIRED_LIBRARIES ${ORIGINAL_CMAKE_REQUIRED_LIBRARIES})

  if(WAVPACK_OPEN_FILE_INPUT_EX)
    target_compile_definitions(${TARGET_CLIENT} PRIVATE CONF_WAVPACK_OPEN_FILE_INPUT_EX)
  endif()

  list(APPEND TARGETS_OWN ${TARGET_CLIENT})
  list(APPEND TARGETS_LINK ${TARGET_CLIENT})
endif()

########################################################################
# SERVER
########################################################################

# Sources
set_src(ENGINE_SERVER GLOB src/engine/server
	localization.cpp
	localization.h
	mod_server.cpp
	mod_server.h
	register.cpp
	register.h
	server_mod_manager.cpp
	server_mod_manager.h
  server.cpp
  server.h
  platform_gameserver.cpp
  platform_gameserver.h
  platform_ban.cpp
  platform_ban.h
)

set_src(GAME_SERVER GLOB_RECURSE src/game/server
  ai/def/def_alien1_ai.cpp
  ai/def/def_alien1_ai.h
  ai/def/def_alien2_ai.cpp  ai/def/def_alien2_ai.h
  ai/def/def_bunny1_ai.cpp
  ai/def/def_bunny1_ai.h
  ai/def/def_bunny2_ai.cpp
  ai/def/def_bunny2_ai.h
  ai/def/def_pyro1_ai.cpp
  ai/def/def_pyro1_ai.h
  ai/def/def_pyro2_ai.cpp
  ai/def/def_pyro2_ai.h
  ai/def/def_robot1_ai.cpp
  ai/def/def_robot1_ai.h
  ai/def/def_robot2_ai.cpp
  ai/def/def_robot2_ai.h
  ai/def/def_robot3_ai.cpp
  ai/def/def_robot3_ai.h
  ai/ball_ai.cpp
  ai/ball_ai.h
  ai/base_ai.cpp
  ai/base_ai.h
  ai/ctf_ai.cpp
  ai/ctf_ai.h
  ai/def_ai.cpp
  ai/def_ai.h
  ai/dm_ai.cpp
  ai/dm_ai.h
  ai/roam_ai.cpp
  ai/roam_ai.h
  ai/tdm_ai.cpp
  ai/tdm_ai.h
  ai/texas_ai.cpp
  ai/texas_ai.h
  entities/ball.cpp
  entities/boomerang.cpp
  entities/harpoon.cpp
  entities/sawblade.cpp
  entities/ball.h
  entities/block.cpp
  entities/block.h
  entities/building.cpp
  entities/building.h
  entities/character.cpp
  entities/character.h
  entities/deathray.cpp
  entities/deathray.h
  entities/droid_bosscrawler.cpp
  entities/droid_bosscrawler.h
  entities/droid_bossstar.cpp
  entities/droid_bossstar.h
  entities/droid_bosswalker.cpp
  entities/droid_bosswalker.h
  entities/droid_bosssplitter.cpp
  entities/droid_bosssplitter.h
  entities/droid_foundrywarden.cpp
  entities/droid_foundrywarden.h
  entities/droid_abyssangler.cpp
  entities/droid_abyssangler.h
  entities/droid_industrial.cpp
  entities/droid_industrial.h
  entities/droid_crawler.cpp
  entities/droid_crawler.h
  entities/droid_cyclonecrawler.cpp
  entities/droid_cyclonecrawler.h
  entities/droid_kamikazestar.cpp
  entities/droid_kamikazestar.h
  entities/droid_mendercrawler.cpp
  entities/droid_mendercrawler.h
  entities/droid_railstar.cpp
  entities/droid_railstar.h
  entities/droid_siegebreakercrawler.cpp
  entities/droid_siegebreakercrawler.h
  entities/droid_splitcrawler.cpp
  entities/droid_splitcrawler.h
  entities/droid_stalkercrawler.cpp
  entities/droid_stalkercrawler.h
  entities/droid_star.cpp
  entities/droid_star.h
  entities/droid_tee.cpp
  entities/droid_tee.h
  entities/droid_tempeststar.cpp
  entities/droid_tempeststar.h
  entities/droid_teslastar.cpp
  entities/droid_teslastar.h
  entities/droid_walker.cpp
  entities/droid_walker.h
  entities/droid.cpp
  entities/droid.h
  bosspool.cpp
  bosspool.h
  entities/electro.cpp
  entities/electro.h
  entities/electrowall.cpp
  entities/electrowall.h
  entities/flag.cpp
  entities/flag.h
  entities/laser.cpp
  entities/laser.h
  entities/laserfail.cpp
  entities/laserfail.h
  entities/lightning.cpp
  entities/lightning.h
  entities/pickup.cpp
  entities/pickup.h
  entities/powerupper.cpp
  entities/powerupper.h
  entities/projectile.cpp
  entities/projectile.h
  entities/pve_drone.cpp
  entities/pve_drone.h
  entities/pve_drone_pulse.cpp
  entities/pve_drone_pulse.h
  entities/radar.cpp
  entities/radar.h
  entities/shop.cpp
  entities/shop.h
  entities/staticlaser.cpp
  entities/staticlaser.h
  entities/teslacoil.cpp
  entities/teslacoil.h
  entities/turret.cpp
  entities/turret.h
  entities/weapon.cpp
  entities/weapon.h
  entities/weapon_behavior.cpp
  entities/weapon_behavior.h
  gamemodes/ball.cpp
  gamemodes/ball.h
  gamemodes/base.cpp
  gamemodes/base.h
  gamemodes/cs.cpp
  gamemodes/cs.h
  gamemodes/ctf.cpp
  gamemodes/ctf.h
  gamemodes/dm.cpp
  gamemodes/dm.h
  gamemodes/horde.cpp
  gamemodes/horde.h
  gamemodes/extract.cpp
  gamemodes/extract.h
  gamemodes/invasion.cpp
  gamemodes/invasion.h
  gamemodes/roam.cpp
  gamemodes/roam.h
  gamemodes/tdm.cpp
  gamemodes/tdm.h
  gamemodes/tutorial.cpp
  gamemodes/tutorial.h
  gamemodes/texasrun.cpp
  gamemodes/texasrun.h
  mapgen/gen_layer.cpp
  mapgen/gen_layer.h
  mapgen/maze.cpp
  mapgen/maze.h
  mapgen/room.cpp
  mapgen/room.h
  ai_protocol.h
  ai.cpp
  ai.h
  aiskin.h
  blockentities.cpp
  blockentities.h  
  entity.cpp
  entity.h
  eventhandler.cpp
  eventhandler.h
  gamecontext.cpp
  gamecontext.h
  gamecontroller.cpp
  gamecontroller.h
  gamevote.h
  gameworld.cpp
  gameworld.h
  mapgen.cpp
  mapgen.h
  player.cpp
  player.h
  playerdata.cpp
  playerdata.h
  pve_director.cpp
  pve_director.h
  tutorial_director.cpp
  tutorial_director.h
)
# Explicitly listed: GLOB_RECURSE does not pick up newly added files without a
# fresh configure, which silently dropped challenge_variant.cpp from some
# builds (undefined reference to ApplyChallengeVariants).
list(APPEND GAME_SERVER src/game/server/challenge_variant.cpp)

set(SERVER_SRC ${ENGINE_SERVER} ${GAME_SERVER})
if(TARGET_OS STREQUAL "windows")
  set(SERVER_ICON "other/icons/${SERVER_EXECUTABLE}.rc")
else()
  unset(SERVER_ICON)
endif()

# Libraries
set(LIBS_SERVER ${LIBS})

# Target
set(TARGET_SERVER ${SERVER_EXECUTABLE})

set(TARGET_SERVER_SOURCES ${SERVER_SRC})

if(DEFINED DEPS AND DEPS)
  list(APPEND TARGET_SERVER_SOURCES ${DEPS})
endif()

if(DEFINED SERVER_ICON AND SERVER_ICON)
  list(APPEND TARGET_SERVER_SOURCES ${SERVER_ICON})
endif()

list(APPEND TARGET_SERVER_SOURCES
  $<TARGET_OBJECTS:engine-shared>
  $<TARGET_OBJECTS:game-shared>
)

list(REMOVE_ITEM TARGET_SERVER_SOURCES "")

add_executable(${TARGET_SERVER} ${TARGET_SERVER_SOURCES})
target_link_libraries(${TARGET_SERVER} ${LIBS_SERVER})
if(ENABLE_LUA_MODS)
  target_sources(${TARGET_SERVER} PRIVATE src/engine/shared/mod_runtime.cpp)
  target_compile_definitions(${TARGET_SERVER} PRIVATE CONF_LUA_MODS LUA_MOD_MEMORY_LIMIT=${LUA_MOD_MEMORY_LIMIT} LUA_MOD_INSTRUCTION_BUDGET=${LUA_MOD_INSTRUCTION_BUDGET})
  target_link_libraries(${TARGET_SERVER} ninslash-lua)
  if(CLIENT AND ENABLE_STEAM_LISTEN_SERVER)
    target_sources(${TARGET_CLIENT} PRIVATE src/engine/shared/mod_runtime.cpp)
    target_compile_definitions(${TARGET_CLIENT} PRIVATE CONF_LUA_MODS LUA_MOD_MEMORY_LIMIT=${LUA_MOD_MEMORY_LIMIT} LUA_MOD_INSTRUCTION_BUDGET=${LUA_MOD_INSTRUCTION_BUDGET})
    target_link_libraries(${TARGET_CLIENT} ninslash-lua)
  endif()
endif()
if(ENABLE_STEAM_GAMESERVER)
  target_compile_definitions(${TARGET_SERVER} PRIVATE CONF_STEAMWORKS_GAMESERVER STEAM_APP_ID=${STEAM_APP_ID} STEAM_GAMESERVER_APP_ID=${STEAM_GAMESERVER_APP_ID})
  target_include_directories(${TARGET_SERVER} PRIVATE "${STEAMWORKS_SDK_ROOT}/public/steam")
  if(TARGET_OS STREQUAL "windows")
    if(STEAMWORKS_MINGW_IMPORT_TARGET)
      add_dependencies(${TARGET_SERVER} ${STEAMWORKS_MINGW_IMPORT_TARGET})
    endif()
    target_link_libraries(${TARGET_SERVER} "${STEAMWORKS_WINDOWS_API_LIBRARY}")
    add_custom_command(TARGET ${TARGET_SERVER} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${STEAMWORKS_WINDOWS_API_DLL}"
        "$<TARGET_FILE_DIR:${TARGET_SERVER}>")
  elseif(TARGET_OS STREQUAL "linux")
    target_link_libraries(${TARGET_SERVER} "${STEAMWORKS_LINUX_API}")
    set_target_properties(${TARGET_SERVER} PROPERTIES BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "\$ORIGIN")
    add_custom_command(TARGET ${TARGET_SERVER} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${STEAMWORKS_LINUX_API}"
        "$<TARGET_FILE_DIR:${TARGET_SERVER}>")
  elseif(TARGET_OS STREQUAL "mac")
    target_link_libraries(${TARGET_SERVER} "${STEAMWORKS_SDK_ROOT}/redistributable_bin/osx/libsteam_api.dylib")
    set_target_properties(${TARGET_SERVER} PROPERTIES BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "@loader_path")
    add_custom_command(TARGET ${TARGET_SERVER} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${STEAMWORKS_SDK_ROOT}/redistributable_bin/osx/libsteam_api.dylib"
        "$<TARGET_FILE_DIR:${TARGET_SERVER}>")
  else()
    message(FATAL_ERROR "Steam GameServer integration is supported only on Windows, Linux and macOS")
  endif()
endif()
list(APPEND TARGETS_OWN ${TARGET_SERVER})
list(APPEND TARGETS_LINK ${TARGET_SERVER})

if(CLIENT AND ENABLE_STEAM_LISTEN_SERVER)
  target_sources(${TARGET_CLIENT} PRIVATE ${ENGINE_SERVER} ${GAME_SERVER})
  target_compile_definitions(${TARGET_CLIENT} PRIVATE CONF_EMBEDDED_SERVER_CORE)
endif()

if(TARGET_OS AND TARGET_OS STREQUAL "mac")
  enable_language(OBJC)
  set(SERVER_LAUNCHER_SRC src/osxlaunch/server.m)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${SERVER_LAUNCHER_SRC}")
    set(TARGET_SERVER_LAUNCHER ${TARGET_SERVER}-Launcher)
    add_executable(${TARGET_SERVER_LAUNCHER} ${SERVER_LAUNCHER_SRC})
    set_source_files_properties(${SERVER_LAUNCHER_SRC} PROPERTIES LANGUAGE OBJC)
    target_link_libraries(${TARGET_SERVER_LAUNCHER} ${COCOA})
    list(APPEND TARGETS_OWN ${TARGET_SERVER_LAUNCHER})
    list(APPEND TARGETS_LINK ${TARGET_SERVER_LAUNCHER})
  endif()
endif()

########################################################################
# VARIOUS TARGETS
########################################################################

set_src(MASTERSRV_SRC GLOB src/mastersrv mastersrv.cpp mastersrv.h)
set_src(VERSIONSRV_SRC GLOB src/versionsrv mapversions.h versionsrv.cpp versionsrv.h)

set(TARGET_MASTERSRV mastersrv)
set(TARGET_VERSIONSRV versionsrv)

add_executable(${TARGET_MASTERSRV} EXCLUDE_FROM_ALL ${MASTERSRV_SRC} $<TARGET_OBJECTS:engine-shared> ${DEPS})
add_executable(${TARGET_VERSIONSRV} EXCLUDE_FROM_ALL ${VERSIONSRV_SRC} $<TARGET_OBJECTS:engine-shared> ${DEPS})

target_link_libraries(${TARGET_MASTERSRV} ${LIBS})
target_link_libraries(${TARGET_VERSIONSRV} ${LIBS})

list(APPEND TARGETS_OWN ${TARGET_MASTERSRV} ${TARGET_VERSIONSRV})
list(APPEND TARGETS_LINK ${TARGET_MASTERSRV} ${TARGET_VERSIONSRV})
########################################################################
# INSTALLATION
########################################################################

function(escape_regex VAR STRING)
  string(REGEX REPLACE "([][^$.+*?|()\\\\])" "\\\\\\1" ESCAPED "${STRING}")
  set(${VAR} ${ESCAPED} PARENT_SCOPE)
endfunction()

function(escape_backslashes VAR STRING)
  string(REGEX REPLACE "\\\\" "\\\\\\\\" ESCAPED "${STRING}")
  set(${VAR} ${ESCAPED} PARENT_SCOPE)
endfunction()

function(max_length VAR)
  set(MAX_LENGTH 0)
  foreach(str ${ARGN})
    string(LENGTH ${str} LENGTH)
    if(LENGTH GREATER MAX_LENGTH)
      set(MAX_LENGTH ${LENGTH})
    endif()
  endforeach()
  set(${VAR} ${MAX_LENGTH} PARENT_SCOPE)
endfunction()

# Tries to generate a list of regex that matches everything except the given
# parameters.
function(regex_inverted VAR)
  max_length(MAX_LENGTH ${ARGN})
  math(EXPR UPPER_BOUND "${MAX_LENGTH}-1")

  set(REMAINING ${ARGN})
  set(RESULT)

  foreach(i RANGE ${UPPER_BOUND})
    set(TEMP ${REMAINING})
    set(REMAINING)
    foreach(str ${TEMP})
      string(LENGTH ${str} LENGTH)
      if(i LESS LENGTH)
        list(APPEND REMAINING ${str})
      endif()
    endforeach()

    set(ADDITIONAL)
    foreach(outer ${REMAINING})
      string(SUBSTRING ${outer} 0 ${i} OUTER_PREFIX)
      set(CHARS "")
      foreach(inner ${REMAINING})
        string(SUBSTRING ${inner} 0 ${i} INNER_PREFIX)
        if(OUTER_PREFIX STREQUAL INNER_PREFIX)
          string(SUBSTRING ${inner} ${i} 1 INNER_NEXT)
          set(CHARS "${CHARS}${INNER_NEXT}")
        endif()
      endforeach()
      escape_regex(OUTER_PREFIX_ESCAPED "${OUTER_PREFIX}")

      list(APPEND ADDITIONAL "${OUTER_PREFIX_ESCAPED}([^${CHARS}]|$)")
    endforeach()
    list(REMOVE_DUPLICATES ADDITIONAL)
    list(APPEND RESULT ${ADDITIONAL})
  endforeach()
  set(${VAR} ${RESULT} PARENT_SCOPE)
endfunction()

set(CPACK_PACKAGE_NAME ${PROJECT_NAME})
set(CPACK_GENERATOR TGZ TXZ)
set(CPACK_ARCHIVE_COMPONENT_INSTALL ON)
set(CPACK_STRIP_FILES TRUE)
set(CPACK_COMPONENTS_ALL portable)
set(CPACK_SOURCE_GENERATOR ZIP TGZ TBZ2 TXZ)
set(CPACK_PACKAGE_VERSION_MAJOR ${PROJECT_VERSION_MAJOR})
set(CPACK_PACKAGE_VERSION_MINOR ${PROJECT_VERSION_MINOR})
set(CPACK_PACKAGE_VERSION_PATCH ${PROJECT_VERSION_PATCH})
if(VERSION_PATCH STREQUAL "0")
  set(CPACK_PACKAGE_VERSION ${CPACK_PACKAGE_VERSION_MAJOR}.${CPACK_PACKAGE_VERSION_MINOR})
else()
  set(CPACK_PACKAGE_VERSION ${CPACK_PACKAGE_VERSION_MAJOR}.${CPACK_PACKAGE_VERSION_MINOR}.${CPACK_PACKAGE_VERSION_PATCH})
endif()
set(CPACK_SYSTEM_NAME ${CMAKE_SYSTEM_NAME})

if(TARGET_OS AND TARGET_BITS)
  if(TARGET_OS STREQUAL "windows")
    set(CPACK_SYSTEM_NAME "win${TARGET_BITS}")
    set(CPACK_GENERATOR ZIP)
  elseif(TARGET_OS STREQUAL "linux")
    # Assuming Intel here.
    if(TARGET_BITS EQUAL 32)
      set(CPACK_SYSTEM_NAME "linux_x86")
    elseif(TARGET_BITS EQUAL 64)
      set(CPACK_SYSTEM_NAME "linux_x86_64")
    endif()
  elseif(TARGET_OS STREQUAL "mac")
    set(CPACK_SYSTEM_NAME "osx")
    set(CPACK_GENERATOR DMG)
  endif()
endif()

set(CPACK_PACKAGE_FILE_NAME ${CPACK_PACKAGE_NAME}-${CPACK_PACKAGE_VERSION}-${CPACK_SYSTEM_NAME})
set(CPACK_ARCHIVE_PORTABLE_FILE_NAME ${CPACK_PACKAGE_FILE_NAME})
set(CPACK_SOURCE_PACKAGE_FILE_NAME ${CPACK_PACKAGE_NAME}-${CPACK_PACKAGE_VERSION}-src)
set(CPACK_SOURCE_FILES
  CMakeLists.txt
  bam.lua
  cmake/
  configure.lua
  data/
  datasrc/
  docs/
  license.txt
  objs/
  other/
  README.md
  README_zh-CN.md
  scripts/
  src/
  storage.cfg
)
set(CPACK_SOURCE_IGNORE_FILES
  "\\\\.o$"
  "\\\\.pyc$"
  "/\\\\.git"
  "/__pycache__/"
)

regex_inverted(CPACK_SOURCE_FILES_INVERTED ${CPACK_SOURCE_FILES})
escape_regex(PROJECT_SOURCE_DIR_ESCAPED ${PROJECT_SOURCE_DIR})

foreach(str ${CPACK_SOURCE_FILES_INVERTED})
  escape_backslashes(STR_ESCAPED "${PROJECT_SOURCE_DIR_ESCAPED}/${str}")
  list(APPEND CPACK_SOURCE_IGNORE_FILES "${STR_ESCAPED}")
endforeach()

set(CMAKE_INSTALL_DEFAULT_COMPONENT_NAME ${PROJECT_NAME})

set(CPACK_TARGETS
  ${TARGET_CLIENT}
  ${TARGET_SERVER}
)
set(CPACK_DIRS data)
set(CPACK_FILES
  license.txt
  THIRD_PARTY_LICENSES.md
  README.md
  README_zh-CN.md
  storage.cfg
  ${COPY_FILES}
)
if(TARGET_OS STREQUAL "windows")
  list(APPEND CPACK_FILES other/config_directory.bat)
endif()

if(NOT DEV)
  install(DIRECTORY data DESTINATION share/${PROJECT_NAME} COMPONENT data)
  install(TARGETS ${TARGET_CLIENT} DESTINATION bin COMPONENT client)
  install(TARGETS ${TARGET_SERVER} DESTINATION bin COMPONENT server)
endif()

if(DEV)
  # Don't generate CPack targets.
elseif(CMAKE_VERSION VERSION_LESS 3.6 OR CMAKE_VERSION VERSION_EQUAL 3.6)
  message(WARNING "Cannot create CPack targets, CMake version too old. Use CMake 3.6 or newer.")
else()
  set(EXTRA_ARGS DESTINATION ${CPACK_PACKAGE_FILE_NAME} COMPONENT portable EXCLUDE_FROM_ALL)
  install(TARGETS ${CPACK_TARGETS} ${EXTRA_ARGS})
  install(DIRECTORY ${CPACK_DIRS} ${EXTRA_ARGS})
  install(FILES ${CPACK_FILES} ${EXTRA_ARGS})
endif()

set(PACKAGE_TARGETS)

foreach(ext zip tar.gz tar.xz)
  set(TAR_MODE c)
  set(TAR_EXTRA_ARGS)
  string(REPLACE . _ EXT_SLUG ${ext})

  set(TMPDIR pack_${CPACK_PACKAGE_FILE_NAME}_${EXT_SLUG}/${CPACK_PACKAGE_FILE_NAME})

  set(COPY_FILE_COMMANDS)
  set(COPY_DIR_COMMANDS)
  set(COPY_TARGET_COMMANDS)
  set(STRIP_TARGET_COMMANDS)
  foreach(file ${CPACK_FILES})
    list(APPEND COPY_FILE_COMMANDS COMMAND ${CMAKE_COMMAND} -E copy ${PROJECT_SOURCE_DIR}/${file} ${TMPDIR}/)
  endforeach()
  foreach(dir ${CPACK_DIRS})
    list(APPEND COPY_DIR_COMMANDS COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/${dir} ${TMPDIR}/${dir})
  endforeach()
  foreach(target ${CPACK_TARGETS})
    list(APPEND COPY_TARGET_COMMANDS COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:${target}> ${TMPDIR}/)
  endforeach()

  if(ext STREQUAL zip)
    set(TAR_EXTRA_ARGS --format=zip)
  elseif(ext STREQUAL tar.gz)
    set(TAR_MODE cz)
  elseif(ext STREQUAL tar.xz)
    set(TAR_MODE cJ)
  endif()
  add_custom_command(OUTPUT ${CPACK_PACKAGE_FILE_NAME}.${ext}
    COMMAND ${CMAKE_COMMAND} -E remove_directory ${TMPDIR}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${TMPDIR}
    ${COPY_FILE_COMMANDS}
    ${COPY_DIR_COMMANDS}
    ${COPY_TARGET_COMMANDS}
    ${STRIP_TARGET_COMMANDS}
    COMMAND ${CMAKE_COMMAND} -E chdir pack_${CPACK_PACKAGE_FILE_NAME}_${EXT_SLUG} ${CMAKE_COMMAND} -E tar ${TAR_MODE} ../${CPACK_PACKAGE_FILE_NAME}.${ext} ${TAR_EXTRA_ARGS} -- ${CPACK_PACKAGE_FILE_NAME}/
    DEPENDS ${CPACK_TARGETS}
  )
  add_custom_target(package_${EXT_SLUG} DEPENDS ${CPACK_PACKAGE_FILE_NAME}.${ext})
  list(APPEND PACKAGE_TARGETS package_${EXT_SLUG})
endforeach()

set(PACKAGE_DEFAULT tar_xz)
if(TARGET_OS STREQUAL "windows")
  set(PACKAGE_DEFAULT zip)
elseif(TARGET_OS STREQUAL "mac")
  set(PACKAGE_DEFAULT dmg)
endif()
add_custom_target(package_default DEPENDS package_${PACKAGE_DEFAULT})

add_custom_target(package_all DEPENDS ${PACKAGE_TARGETS})

# Unset these variables, they might do something in the future of CPack.
unset(CPACK_SOURCE_FILES)
unset(CPACK_SOURCE_FILES_INVERTED)
unset(CPACK_TARGETS)
unset(CPACK_DIRS)
unset(CPACK_FILES)

include(CPack)

########################################################################
# COMPILER-SPECIFICS
########################################################################

# In the future (CMake 3.8.0+), use source_group(TREE ...)
macro(source_group_tree dir)
  file(GLOB ents RELATIVE ${PROJECT_SOURCE_DIR}/${dir} ${PROJECT_SOURCE_DIR}/${dir}/*)
  foreach(ent ${ents})
    if(IS_DIRECTORY ${PROJECT_SOURCE_DIR}/${dir}/${ent})
      source_group_tree(${dir}/${ent})
    else()
      string(REPLACE "/" "\\" group ${dir})
      source_group(${group} FILES ${PROJECT_SOURCE_DIR}/${dir}/${ent})
    endif()
  endforeach()
endmacro()
source_group_tree(src)

set(TARGETS ${TARGETS_OWN} ${TARGETS_DEP})

foreach(target ${TARGETS})
  if(MSVC)
    target_compile_options(${target} PRIVATE $<$<NOT:${DBG}>:/MT> $<${DBG}:/MTd>) # Use static CRT
    target_compile_options(${target} PRIVATE /MP) # Use multiple cores
    target_compile_options(${target} PRIVATE /EHsc) # Only catch C++ exceptions with catch.
    target_compile_options(${target} PRIVATE /GS) # Protect the stack pointer.
    target_compile_options(${target} PRIVATE /utf-8) # Treat source and execution character sets as UTF-8.
    target_compile_options(${target} PRIVATE /wd4996) # Use of non-_s functions.
  endif()
  if(OUR_FLAGS)
    target_compile_options(${target} PRIVATE ${OUR_FLAGS})
  endif()
  if(DEFINE_FORTIFY_SOURCE AND NOT MINGW)
    target_compile_definitions(${target} PRIVATE $<$<NOT:$<CONFIG:Debug>>:_FORTIFY_SOURCE=2>) # Detect some buffer overflows.
  endif()
endforeach()

foreach(target ${TARGETS_LINK})
  if(MSVC)
    set_property(TARGET ${target} APPEND PROPERTY LINK_FLAGS /SAFESEH:NO) # Disable SafeSEH because the shipped libraries don't support it (would cause error LNK2026 otherwise).
  endif()
  if(TARGET_OS STREQUAL "mac")
    target_link_libraries(${target} -stdlib=libc++)
  endif()
  if((MINGW OR TARGET_OS STREQUAL "linux") AND PREFER_BUNDLED_LIBS)
    # Statically link the standard libraries with on MinGW/Linux so we don't
    # have to ship them as DLLs.
    target_link_libraries(${target} -static-libgcc)
    target_link_libraries(${target} -static-libstdc++)
    if(MINGW)
      # Link pthread library statically instead of dynamically.
      # Solution from https://stackoverflow.com/a/28001261.
      target_link_libraries(${target} -Wl,-Bstatic -lstdc++ -lpthread -Wl,-Bdynamic)
    endif()
  endif()

  target_compile_definitions(${target} PRIVATE GLEW_STATIC)
endforeach()

foreach(target ${TARGETS_OWN})
  if(MSVC)
    target_compile_options(${target} PRIVATE /wd4244) # Possible loss of data (float -> int, int -> float, etc.).
    target_compile_options(${target} PRIVATE /wd4267) # Possible loss of data (size_t - int on win64).
    target_compile_options(${target} PRIVATE /wd4800) # Implicit conversion of int to bool.
  endif()
  if(OUR_FLAGS_OWN)
    target_compile_options(${target} PRIVATE ${OUR_FLAGS_OWN})
  endif()
  target_include_directories(${target} PRIVATE ${PROJECT_BINARY_DIR}/src)
  target_include_directories(${target} PRIVATE src)
  target_compile_definitions(${target} PRIVATE $<$<CONFIG:Debug>:CONF_DEBUG>)
  target_include_directories(${target} PRIVATE ${ZLIB_INCLUDE_DIRS})

  set_target_properties(${target} PROPERTIES CXX_STANDARD_REQUIRED ON)
  target_compile_features(${target} PUBLIC cxx_std_17)

endforeach()

foreach(target ${TARGETS_DEP})
  if(MSVC)
    target_compile_options(${target} PRIVATE /W0)
  endif()
  if(OUR_FLAGS_DEP)
    target_compile_options(${target} PRIVATE ${OUR_FLAGS_DEP})
  endif()
endforeach()
