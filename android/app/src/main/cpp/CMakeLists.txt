
cmake_minimum_required(VERSION 3.30)
project(cdzhades C CXX)
set(SDL3_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../../../../thirdparty/SDL3-3.4.14")
set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory("${SDL3_SRC}" "${CMAKE_CURRENT_BINARY_DIR}/SDL3")
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(CHDR_WANT_TESTS OFF CACHE BOOL "" FORCE)
# CRC16 por hunk LIGADO: no host o disco inteiro (243482 hunks) passa com
# CRC on, entao ele nao era o falso positivo suspeito na rodada 3 (o erro
# no aparelho, hunk 185328, e decompression error com CRC ja desligado).
# Com CRC, decode silenciosamente errado vira erro detectavel e o
# reopen+retry do chd_disc.c pode curar; sem CRC, dado corrupto entra no jogo.
set(CHDR_VERIFY_BLOCK_CRC ON CACHE BOOL "" FORCE)
add_subdirectory(libchdr EXCLUDE_FROM_ALL)
# libchdr e deps (lzma/miniz/zstd) fora do -O3 do Release: o hunk 185328
# (cdlz, complen 9302) decodifica perfeito no host x86 (gcc/clang -O3,
# ASan/UBSan limpos, disco inteiro byte a byte) e falha deterministicamente
# no arm64. Os codecs novos tem loops de match-copy com overlap e codigo
# que assume aliasing frouxo; -O2 -fno-strict-aliasing -fno-vectorize e o
# mesmo regime conservador do target main, custo desprezivel (decode de
# poucos KB por hunk, range coder escalar de qualquer jeito).
foreach(_chdr_target chdr-static chdr-lzma miniz zstd)
  if(TARGET ${_chdr_target})
    target_compile_options(${_chdr_target} PRIVATE
      -O2 -fno-strict-aliasing -fno-vectorize -fno-slp-vectorize)
  endif()
endforeach()
set(UPSTREAM "${CMAKE_CURRENT_SOURCE_DIR}/upstream")
file(GLOB RECOMP ${UPSTREAM}/generated/recomp/*.c)
file(GLOB VU ${UPSTREAM}/generated/vu/*.c)
file(GLOB_RECURSE PORT ${UPSTREAM}/port/*.c)
list(FILTER PORT EXCLUDE REGEX "port/win/")
add_library(main SHARED ${RECOMP} ${VU} ${PORT})
target_include_directories(main PRIVATE ${UPSTREAM}/port/runtime ${UPSTREAM}/port/kernel ${UPSTREAM}/port/iop ${UPSTREAM}/port/gs ${UPSTREAM}/port/hle ${UPSTREAM}/generated/recomp ${CMAKE_CURRENT_SOURCE_DIR}/shaders)
target_compile_options(main PRIVATE -O2 -fno-strict-aliasing -ffp-contract=off -w)
# recomp gerado em -O1 como upstream
set_source_files_properties(${RECOMP} PROPERTIES COMPILE_OPTIONS "-O1")
target_link_libraries(main PRIVATE SDL3::SDL3 chdr-static vulkan log android m dl)
