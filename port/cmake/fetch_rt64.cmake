# cmake -DDEST=DIR [-DCOMMIT=SHA -DPATCHES=a.patch;b.patch] -P fetch_rt64.cmake
#
# RT64 (github.com/rt64/rt64, MIT) at COMMIT with its submodules and the
# port's patches (port/rt64/patches) into DEST, for the windowed build
# (port/live/CMakeLists.txt).  Without COMMIT, the commit and patches come
# from rt64_pin.cmake (port/tools/live_build.sh runs it that way from WSL, so
# the Windows side needs no git).  Any later run with the same commit and
# patches does nothing.  The DXC and SDL2 submodules are not fetched: the
# build puts the official releases in their place.
#
# From the Blast Corps port (github.com/Jrsegrist/Blast-Decorps,
# blastcorps/port/cmake/fetch_rt64.cmake; MIT, by the same author).
cmake_minimum_required(VERSION 3.20)
if(NOT DEFINED COMMIT)
    include(${CMAKE_CURRENT_LIST_DIR}/rt64_pin.cmake)
    set(COMMIT ${JFG_RT64_COMMIT})
    set(PATCHES)
    foreach(n ${JFG_RT64_PATCH_NAMES})
        list(APPEND PATCHES ${CMAKE_CURRENT_LIST_DIR}/../rt64/patches/${n})
    endforeach()
endif()
set(skip src/contrib/dxc src/contrib/mupen64plus-win32-deps)
set(stamp "${COMMIT}")
foreach(p ${PATCHES})
    file(SHA1 ${p} h)
    string(APPEND stamp " ${h}")
endforeach()
if(EXISTS ${DEST}/.jfg_stamp)
    file(READ ${DEST}/.jfg_stamp old)
    if(old STREQUAL stamp)
        return()
    endif()
endif()
find_package(Git REQUIRED)
# The same tree from any git: no CRLF conversion, symlinks as small files,
# long paths allowed (Git for Windows' defaults differ).
function(git)
    execute_process(COMMAND ${GIT_EXECUTABLE} -c core.longpaths=true -c core.autocrlf=false
        -c core.symlinks=false ${ARGN} RESULT_VARIABLE r)
    if(NOT r EQUAL 0)
        message(FATAL_ERROR "fetch_rt64: git ${ARGN} failed")
    endif()
endfunction()
message(STATUS "RT64: preparing ${DEST} at ${COMMIT} + patches")
if(NOT EXISTS ${DEST}/.git)
    git(clone -q --no-checkout https://github.com/rt64/rt64.git ${DEST})
endif()
execute_process(COMMAND ${GIT_EXECUTABLE} -C ${DEST} cat-file -e ${COMMIT}^{commit} RESULT_VARIABLE have)
if(NOT have EQUAL 0)
    git(-C ${DEST} fetch -q origin)
endif()
git(-C ${DEST} checkout -q -f --detach ${COMMIT})
git(-C ${DEST} clean -q -fdx)
# every submodule (gitlink) but the skipped ones, recursively
execute_process(COMMAND ${GIT_EXECUTABLE} -C ${DEST} ls-files -s OUTPUT_VARIABLE lines OUTPUT_STRIP_TRAILING_WHITESPACE)
string(REPLACE "\n" ";" lines "${lines}")
set(paths)
foreach(l ${lines})
    if(l MATCHES "^160000 [0-9a-f]+ [0-9]+\t(.*)$")
        if(NOT CMAKE_MATCH_1 IN_LIST skip)
            list(APPEND paths ${CMAKE_MATCH_1})
        endif()
    endif()
endforeach()
git(-C ${DEST} submodule -q sync --recursive)
git(-C ${DEST} submodule update -q --init --recursive -f -- ${paths})
git(-C ${DEST} submodule -q foreach --recursive "git reset -q --hard && git clean -q -fdx")
foreach(p ${PATCHES})
    git(-C ${DEST} apply --whitespace=nowarn ${p})
endforeach()
file(WRITE ${DEST}/.jfg_stamp "${stamp}")
