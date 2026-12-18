cmake_minimum_required(VERSION 3.24)
project(KetchupPatchDependencies LANGUAGES C CXX)

include(FetchContent)
set(FETCHCONTENT_UPDATES_DISCONNECTED ON)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:DebugDLL>")
set(XD3_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(XD3_ARMOR OFF CACHE BOOL "" FORCE)
set(XD3_SECONDARY_FGK ON CACHE BOOL "" FORCE)
set(XD3_LIB_LZMA ON CACHE BOOL "" FORCE)
set(XD3_LZMA_FETCH ON CACHE BOOL "" FORCE)
set(XD3_LZMA_TAG "4b73f2ec19a99ef465282fbce633e8deb33691b3" CACHE STRING "" FORCE)
foreach(tool XZ_TOOL_XZ XZ_TOOL_XZDEC XZ_TOOL_LZMADEC XZ_TOOL_LZMAINFO XZ_DOC XZ_NLS)
    set(${tool} OFF CACHE BOOL "" FORCE)
endforeach()
set(SQUIRREL_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../src/extern/squirrel")
add_executable(test_ketchup_asset_vm "../../tests/test_ketchup_asset_vm.cpp")
foreach(name sqapi sqbaselib sqclass sqcompiler sqdebug sqfuncstate sqlexer sqobject sqstate sqtable sqvm)
    target_sources(test_ketchup_asset_vm PRIVATE "${SQUIRREL_ROOT}/squirrel/${name}.cpp")
endforeach()
target_include_directories(test_ketchup_asset_vm PRIVATE "../.." "${SQUIRREL_ROOT}/include" "${SQUIRREL_ROOT}/squirrel")
target_compile_features(test_ketchup_asset_vm PRIVATE cxx_std_20)
target_link_libraries(test_ketchup_asset_vm PRIVATE ketchup_core)
FetchContent_Declare(liblzma
    GIT_REPOSITORY https://github.com/tukaani-project/xz.git
    GIT_TAG 4b73f2ec19a99ef465282fbce633e8deb33691b3
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/liblzma")

FetchContent_Declare(xdelta
    GIT_REPOSITORY https://github.com/jmacd/xdelta.git
    GIT_TAG 5f8f5a553181c139d91b0289c009e5c276c5318c
    SOURCE_SUBDIR ketchup-populate-only)
FetchContent_MakeAvailable(xdelta)

set(ZLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(zlib
    GIT_REPOSITORY https://github.com/madler/zlib.git
    GIT_TAG 925af44f3cde53c6b076611c297850091b5dc7bb)
FetchContent_MakeAvailable(zlib)
set_target_properties(zlibstatic PROPERTIES
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/lib"
    OUTPUT_NAME zlib DEBUG_POSTFIX "")

# Bound secondary-decoder dictionaries too: upstream uses an unlimited liblzma decoder.
set(bounded "${CMAKE_CURRENT_BINARY_DIR}/bounded-xdelta")
file(COPY "${xdelta_SOURCE_DIR}/xdelta3/" DESTINATION "${bounded}" PATTERN "xdelta3-lzma.h" EXCLUDE)
file(READ "${xdelta_SOURCE_DIR}/xdelta3/xdelta3-lzma.h" lzma_decoder)
string(FIND "${lzma_decoder}" "UINT64_MAX, LZMA_TELL_NO_CHECK" limit_position)
if(limit_position LESS 0)
    message(FATAL_ERROR "Pinned xdelta3 liblzma memory-limit patch no longer applies")
endif()
string(REPLACE "UINT64_MAX, LZMA_TELL_NO_CHECK"
    "(UINT64_C(128) << 20), LZMA_TELL_NO_CHECK" lzma_decoder "${lzma_decoder}")
file(CONFIGURE OUTPUT "${bounded}/xdelta3-lzma.h" CONTENT "${lzma_decoder}" @ONLY)
# Observe validated COPY instructions without changing decoding or checksum defaults.
file(READ "${xdelta_SOURCE_DIR}/xdelta3/xdelta3.h" copy_header)
set(copy_header_needle "struct _xd3_stream {")
string(FIND "${copy_header}" "${copy_header_needle}" copy_header_position)
file(READ "${xdelta_SOURCE_DIR}/xdelta3/xdelta3-decode.h" copy_decoder)
set(copy_decoder_needle "  stream->dec_position += inst->size;")
string(FIND "${copy_decoder}" "${copy_decoder_needle}" copy_decoder_position)
if(copy_header_position LESS 0 OR copy_decoder_position LESS 0)
    message(FATAL_ERROR "Pinned xdelta3 source-copy observer patch no longer applies")
endif()
string(REPLACE "${copy_header_needle}" "struct _xd3_stream {
  int (*source_copy)(void *, xoff_t, xoff_t, usize_t, int);
  void *source_copy_opaque;" copy_header "${copy_header}")
string(REPLACE "${copy_decoder_needle}" "
  if (stream->source_copy && inst->type >= XD3_CPY &&
      !(stream->dec_win_ind & VCD_TARGET)) {
    ret = stream->source_copy(stream->source_copy_opaque,
      stream->dec_winstart + stream->dec_position - stream->dec_cpylen,
      inst->addr < stream->dec_cpylen ? stream->dec_cpyoff + inst->addr :
        stream->dec_winstart + inst->addr - stream->dec_cpylen,
      inst->size, inst->addr >= stream->dec_cpylen);
    if (ret) { stream->msg = \"source-copy observer rejected instruction\"; return ret; }
  }
${copy_decoder_needle}" copy_decoder "${copy_decoder}")
file(CONFIGURE OUTPUT "${bounded}/xdelta3.h" CONTENT "${copy_header}" @ONLY)
file(CONFIGURE OUTPUT "${bounded}/xdelta3-decode.h" CONTENT "${copy_decoder}" @ONLY)
add_subdirectory("${bounded}" xdelta)

add_library(ketchup_delta STATIC ../../src/ketchup/core/ketchup_xdelta.cpp ../../src/ketchup/core/ketchup_archive.cpp)
# Sources include one another by bare file name, as the Visual Studio project does.
target_include_directories(ketchup_delta PUBLIC
    ../../src
    ../../src/ketchup/core
    ../../src/ketchup/psx
    ../../src/ketchup/backends
    ../../src/ketchup/generated
    ../../src/m2fix
    ../../src/bindings
    ../../src/games
    ../../src/machines
    ../../src/modules
    ../../src/games/mgs1
    ../../src/games/mgs1/generated
    ../../src/extern/json/include)
target_compile_features(ketchup_delta PRIVATE cxx_std_20)
target_compile_options(ketchup_delta PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/W4;/WX>)
target_link_libraries(ketchup_delta PUBLIC xdelta3::xdelta3 zlibstatic)
add_library(ketchup_core STATIC
    ../../src/ketchup/core/ketchup_manifest.cpp
    ../../src/ketchup/core/ketchup_package.cpp
    ../../src/ketchup/psx/ketchup_package_psx.cpp
    ../../src/ketchup/psx/ketchup_recipe.cpp
    ../../src/ketchup/psx/ketchup_recipe_psx.cpp
    ../../src/ketchup/core/ketchup_cache.cpp
    ../../src/ketchup/psx/ketchup_legacy.cpp
    ../../src/ketchup/backends/ketchup_arcade_regions.cpp
    ../../src/ketchup/core/ketchup_native_bindings.cpp)
target_compile_features(ketchup_core PRIVATE cxx_std_20)
target_compile_options(ketchup_core PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/W4;/WX>)
target_link_libraries(ketchup_core PUBLIC ketchup_delta)
set_target_properties(ketchup_core PROPERTIES
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/lib")
foreach(target ketchup_delta xdelta3lib liblzma)
    set_target_properties(${target} PROPERTIES
        ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/lib")
endforeach()
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/licenses")
configure_file("${zlib_SOURCE_DIR}/LICENSE"
    "${CMAKE_CURRENT_BINARY_DIR}/licenses/zlib-LICENSE.txt" COPYONLY)
FetchContent_GetProperties(liblzma)
configure_file("${xdelta_SOURCE_DIR}/xdelta3/LICENSE"
    "${CMAKE_CURRENT_BINARY_DIR}/licenses/xdelta3-LICENSE.txt" COPYONLY)
configure_file("${liblzma_SOURCE_DIR}/COPYING"
    "${CMAKE_CURRENT_BINARY_DIR}/licenses/xz-COPYING.txt" COPYONLY)
configure_file("${liblzma_SOURCE_DIR}/COPYING.0BSD"
    "${CMAKE_CURRENT_BINARY_DIR}/licenses/xz-0BSD.txt" COPYONLY)

option(KETCHUP_BUILD_CHECKS "Build patch-format tests and the authoring CLI" OFF)
if(KETCHUP_BUILD_CHECKS)
    enable_testing()
    add_test(NAME test_ketchup_asset_vm COMMAND $<TARGET_FILE:test_ketchup_asset_vm>)
    foreach(name test_ketchup_delta test_ketchup_copy_image test_ketchup_package test_ketchup_legacy test_ketchup_rom test_ketchup_nes test_ketchup_anniversary test_ketchup_contra test_ketchup_namco1 test_ketchup_namco2 test_ketchup_gradius test_ketchup_gdarius test_ketchup_advance test_ketchup_night_strikers test_ketchup_ds test_ketchup_archive test_ketchup_assets test_ketchup_rayz test_ketchup_native_bindings test_ketchup_mgs1_text)
        add_executable(${name} "../../tests/${name}.cpp")
        target_compile_features(${name} PRIVATE cxx_std_20)
        target_compile_options(${name} PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/W4;/WX>)
        target_link_libraries(${name} PRIVATE ketchup_core)
        add_test(NAME ${name} COMMAND $<TARGET_FILE:${name}>)
    endforeach()
    foreach(name test_ketchup_growth test_ketchup_inventory test_ketchup_official_ram test_ketchup_png test_ketchup_recipe test_ketchup_resource test_ketchup_sector test_ketchup_source test_ketchup_stage test_ram_patch test_sq_dispatch_gate)
        add_executable(${name} "../../tests/${name}.cpp")
        target_compile_features(${name} PRIVATE cxx_std_20)
        target_link_libraries(${name} PRIVATE ketchup_core)
        add_test(NAME ${name} COMMAND $<TARGET_FILE:${name}>)
    endforeach()
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(FETCHCONTENT_SOURCE_DIR_ZYDIS "${CMAKE_CURRENT_SOURCE_DIR}/../../src/extern/zydis")
        FetchContent_Declare(Zydis
            SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../src/extern/zydis"
            BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/zydis")
        add_subdirectory("../../src/extern/safetyhook" safetyhook)
        target_link_libraries(test_ketchup_ds PRIVATE safetyhook::safetyhook)
        add_executable(ketchup_native_probe ../native-bindings/probe.cpp)
        target_include_directories(ketchup_native_probe PRIVATE "../../src/extern/json/include")
        target_compile_features(ketchup_native_probe PRIVATE cxx_std_20)
        target_link_libraries(ketchup_native_probe PRIVATE Zydis)
        add_executable(ketchup_native_verify ../native-bindings/verify.cpp)
        target_compile_features(ketchup_native_verify PRIVATE cxx_std_20)
        target_link_libraries(ketchup_native_verify PRIVATE ketchup_core Zydis)
    endif()
    add_executable(ketchup_prepare_stage ../ketchup_prepare_stage.cpp)
    target_compile_features(ketchup_prepare_stage PRIVATE cxx_std_20)
    target_compile_options(ketchup_prepare_stage PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/W4;/WX>)
    target_link_libraries(ketchup_prepare_stage PRIVATE ketchup_core)
endif()
