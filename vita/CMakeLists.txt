# PS Vita build (vitasdk). From the repo root: cmake -S vita -B build-vita && cmake --build build-vita
cmake_minimum_required(VERSION 3.16)
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
endif()
project(PSPFL_Vita C)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

set(VITA_APP_NAME "PSP-FL")
set(VITA_TITLEID "PSFL00001")
set(VITA_VERSION "01.10")
get_filename_component(ROOT "${CMAKE_SOURCE_DIR}/.." ABSOLUTE)

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -O2 -std=gnu11 -Wall -Wno-format-truncation")
file(GLOB SRC ${ROOT}/src/core/*.c ${ROOT}/src/syrum/*.c ${ROOT}/src/ui/*.c)
add_executable(pspfl ${SRC} ${ROOT}/src/plat/plat_vita.c)
target_include_directories(pspfl PRIVATE ${ROOT}/src/plat ${ROOT}/src/core ${ROOT}/src/syrum ${ROOT}/src/ui)
target_link_libraries(pspfl
  SceDisplay_stub SceCtrl_stub SceTouch_stub SceAudio_stub ScePower_stub SceSysmodule_stub
  SceNet_stub SceNetCtl_stub SceLibKernel_stub m pthread)

vita_create_self(eboot.bin pspfl UNSAFE)

file(GLOB_RECURSE DATA RELATIVE ${ROOT}/data ${ROOT}/data/PSPFL/*)
set(DATA_ARGS "")
foreach(f ${DATA})
  list(APPEND DATA_ARGS FILE ${ROOT}/data/${f} ${f})
endforeach()

vita_create_vpk(PSP-FL.vpk ${VITA_TITLEID} eboot.bin
  VERSION ${VITA_VERSION}
  NAME ${VITA_APP_NAME}
  FILE ${CMAKE_SOURCE_DIR}/sce_sys/icon0.png sce_sys/icon0.png
  FILE ${CMAKE_SOURCE_DIR}/sce_sys/livearea/contents/bg.png sce_sys/livearea/contents/bg.png
  FILE ${CMAKE_SOURCE_DIR}/sce_sys/livearea/contents/startup.png sce_sys/livearea/contents/startup.png
  FILE ${CMAKE_SOURCE_DIR}/sce_sys/livearea/contents/template.xml sce_sys/livearea/contents/template.xml
  ${DATA_ARGS}
)
