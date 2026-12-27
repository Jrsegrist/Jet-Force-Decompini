# jfg_live.dll: the windowed build's window, renderer and input (stage 3a,
# docs/port.md), built with MSVC for 32-bit Windows (Win32), next to the
# i686 game exe of port/tools/stage2.py, which loads it with --window.
#
#   port/tools/live_build.sh            (from WSL: mirrors this folder, fetches
#                                        RT64, runs this build on the Windows side)
#
# Third-party code, downloaded at configure time into JFG_THIRDPARTY (not in
# the repository): RT64 at the Blast Corps port's pinned commit with this
# port's patches (cmake/rt64_pin.cmake, rt64/patches), and the official DXC
# and SDL2 releases the Blast Corps port pins (SHA-256 checked).
#
# From the Blast Corps port's CMakeLists.txt, bc.exe section
# (github.com/Jrsegrist/Blast-Decorps, blastcorps/port; MIT, by the same author).
#
# Stage 5 (docs/port.md): -DJFG_ARCH=x64 builds it for the x86_64 game exe instead (Visual Studio's amd64
# environment; live_build.sh with ARCH=x64).
cmake_minimum_required(VERSION 3.25)
project(JfgLive LANGUAGES C CXX)

set(JFG_ARCH x86 CACHE STRING "x86 (the 32-bit game exe) or x64 (stage 5's x86_64 exe)")
if(JFG_ARCH STREQUAL "x64")
    set(jfg_bits 8)
else()
    set(jfg_bits 4)
endif()
if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL ${jfg_bits})
    message(FATAL_ERROR "jfg_live builds with MSVC for ${JFG_ARCH} Windows (Visual Studio's ${JFG_ARCH} environment).")
endif()

set(JFG_LIVE ${CMAKE_CURRENT_SOURCE_DIR})
get_filename_component(JFG_PORT "${JFG_LIVE}/.." ABSOLUTE)
set(JFG_THIRDPARTY "${JFG_PORT}/build/thirdparty" CACHE PATH "downloads (RT64, DXC, SDL2)")

include(${JFG_PORT}/cmake/rt64_pin.cmake)
set(JFG_RT64_PATCHES)
foreach(n ${JFG_RT64_PATCH_NAMES})
    list(APPEND JFG_RT64_PATCHES ${JFG_PORT}/rt64/patches/${n})
endforeach()
set(JFG_RT64_SOURCE "${JFG_THIRDPARTY}/rt64" CACHE PATH "RT64 sources (fetched with git when missing)")
# (a tree with a .jfg_dev file is one the patches are being worked on in: left as it is)
if(NOT EXISTS ${JFG_RT64_SOURCE}/.jfg_dev)
    execute_process(COMMAND ${CMAKE_COMMAND} -DDEST=${JFG_RT64_SOURCE} -DCOMMIT=${JFG_RT64_COMMIT}
        "-DPATCHES=${JFG_RT64_PATCHES}" -P ${JFG_PORT}/cmake/fetch_rt64.cmake RESULT_VARIABLE r)
    if(NOT r EQUAL 0)
        message(FATAL_ERROR "RT64 could not be prepared in ${JFG_RT64_SOURCE}")
    endif()
endif()

# the official DXC (Microsoft) and SDL2 (zlib) releases, where RT64 expects its
# contrib copies: the x64 dxc.exe compiles RT64's shaders at build time, the
# x86 libraries and DLLs go with the 32-bit DLL
function(jfg_download name url sha256)
    set(zip ${JFG_THIRDPARTY}/${name}.zip)
    if(NOT EXISTS ${JFG_THIRDPARTY}/${name}/.done)
        file(DOWNLOAD ${url} ${zip} EXPECTED_HASH SHA256=${sha256} SHOW_PROGRESS)
        file(REMOVE_RECURSE ${JFG_THIRDPARTY}/${name})
        file(ARCHIVE_EXTRACT INPUT ${zip} DESTINATION ${JFG_THIRDPARTY}/${name})
        file(TOUCH ${JFG_THIRDPARTY}/${name}/.done)
    endif()
endfunction()
jfg_download(dxc
    https://github.com/microsoft/DirectXShaderCompiler/releases/download/v1.9.2609/dxc_2026_09_29.zip
    ad31b1fc8443175d204f77a611fdb3ef2ec42759bdc2f1167368de24a4a7e7f1)
jfg_download(sdl2 https://github.com/libsdl-org/SDL/releases/download/release-2.26.3/SDL2-devel-2.26.3-VC.zip
    3b561bfcd7676d42f2b84ebde12d7433d176035ed28335c4fb9e554ef2764ec5)
set(JFG_DXC ${JFG_THIRDPARTY}/dxc)
set(JFG_SDL2 ${JFG_THIRDPARTY}/sdl2/SDL2-2.26.3)
set(rt64c ${JFG_RT64_SOURCE}/src/contrib)
file(COPY ${JFG_DXC}/bin/x64/dxc.exe ${JFG_DXC}/bin/x64/dxcompiler.dll ${JFG_DXC}/bin/x64/dxil.dll
    DESTINATION ${rt64c}/dxc/bin/x64)
file(COPY ${JFG_DXC}/lib/${JFG_ARCH}/dxcompiler.lib DESTINATION ${rt64c}/dxc/lib/${JFG_ARCH})
file(COPY ${JFG_DXC}/inc/ DESTINATION ${rt64c}/dxc/inc)
file(COPY ${JFG_SDL2}/include/ DESTINATION ${rt64c}/mupen64plus-win32-deps/SDL2-2.26.3/include)
file(COPY ${JFG_SDL2}/lib/${JFG_ARCH}/ DESTINATION ${rt64c}/mupen64plus-win32-deps/SDL2-2.26.3/lib/${JFG_ARCH})

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(RT64_STATIC ON CACHE BOOL "" FORCE)
set(RT64_NATIVE_HOST_LAYOUT ON CACHE BOOL "" FORCE)
set(RT64_WIN_ARCH ${JFG_ARCH} CACHE STRING "" FORCE)
# (ImGui's D3D12 back end packs a 64-bit descriptor handle into ImTextureID, a
# pointer by default: 64 bits on 32-bit Windows too, as Blast Corps' 32-bit build had it)
add_compile_definitions(ImTextureID=ImU64)
# (binary folder "r": RT64's zstd objects sit deep below it, and object paths must stay under 250 characters)
set(CMAKE_ASM_COMPILE_OBJECT "<CMAKE_ASM_COMPILER> /nologo /c <DEFINES> <INCLUDES> <FLAGS> /Fo<OBJECT> <SOURCE>")
add_subdirectory(${JFG_RT64_SOURCE} r EXCLUDE_FROM_ALL)

add_library(jfg_live SHARED ${JFG_LIVE}/live_rt64.cpp ${JFG_LIVE}/live_audio.cpp ${JFG_LIVE}/live_play.cpp ${JFG_LIVE}/live_controls.cpp)
add_dependencies(jfg_live rt64)
target_compile_features(jfg_live PRIVATE cxx_std_17)
target_compile_definitions(jfg_live PRIVATE RT64_NATIVE_HOST_LAYOUT SDL_MAIN_HANDLED HLSL_CPU NOMINMAX
    _WIN32_WINNT=0x0A00 WINVER=0x0A00 _CRT_SECURE_NO_WARNINGS)
target_compile_options(jfg_live PRIVATE /EHsc /W3 /wd4244 /wd4267 /wd4996)
target_include_directories(jfg_live PRIVATE ${JFG_LIVE})
target_include_directories(jfg_live SYSTEM PRIVATE ${JFG_SDL2}/include
    ${JFG_RT64_SOURCE}/src ${rt64c} ${rt64c}/plume ${rt64c}/imgui ${rt64c}/hlslpp/include ${rt64c}/dxc/inc
    ${CMAKE_BINARY_DIR}/src ${rt64c}/plume/contrib/volk ${rt64c}/plume/contrib/Vulkan-Headers/include
    ${rt64c}/plume/contrib/VulkanMemoryAllocator/include ${rt64c}/plume/contrib/D3D12MemoryAllocator/include)
target_link_directories(jfg_live PRIVATE ${JFG_SDL2}/lib/${JFG_ARCH})
# a link map (jfg_live.map): the fault reporter prints DLL offsets
target_link_options(jfg_live PRIVATE /MAP:$<TARGET_FILE_DIR:jfg_live>/jfg_live.map)
target_link_libraries(jfg_live PRIVATE rt64 ${JFG_SDL2}/lib/${JFG_ARCH}/SDL2.lib d3d12 dxgi dxguid shcore dwmapi
    imm32 version setupapi winmm)
# the run-time DLLs next to it
add_custom_command(TARGET jfg_live POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${JFG_SDL2}/lib/${JFG_ARCH}/SDL2.dll
        ${JFG_DXC}/bin/${JFG_ARCH}/dxcompiler.dll ${JFG_DXC}/bin/${JFG_ARCH}/dxil.dll $<TARGET_FILE_DIR:jfg_live>
    VERBATIM)
