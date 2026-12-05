# Cross-Build fuer Windows (64 Bit) mit llvm-mingw.
#   cmake -S . -B build/windows -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86_64.cmake
# Der Compiler wird in toolchains/llvm-mingw/bin erwartet (oder per -DLLVM_MINGW_ROOT=... / im PATH).
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

if(NOT LLVM_MINGW_ROOT)
  set(LLVM_MINGW_ROOT "${CMAKE_CURRENT_LIST_DIR}/../toolchains/llvm-mingw")
endif()
set(CMAKE_TRY_COMPILE_PLATFORM_VARIABLES LLVM_MINGW_ROOT)
get_filename_component(LLVM_MINGW_ROOT "${LLVM_MINGW_ROOT}" REALPATH)
if(EXISTS "${LLVM_MINGW_ROOT}/bin/x86_64-w64-mingw32-clang")
  set(_zs_prefix "${LLVM_MINGW_ROOT}/bin/x86_64-w64-mingw32-")
else()
  set(_zs_prefix "x86_64-w64-mingw32-")
endif()
set(CMAKE_C_COMPILER   "${_zs_prefix}clang")
set(CMAKE_CXX_COMPILER "${_zs_prefix}clang++")
set(CMAKE_RC_COMPILER  "${_zs_prefix}windres")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
