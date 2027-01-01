cmake_minimum_required(VERSION 3.16)
if(NOT DEFINED ENV{VITASDK})
  message(FATAL_ERROR "Set VITASDK to the VitaSDK folder")
endif()
set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
project(VitaColors C)
include("${VITASDK}/share/vita.cmake" REQUIRED)
add_compile_options(-O2 -Wall -Wextra -std=gnu11 -fno-strict-aliasing)

file(GLOB VITA2D third_party/vita2d/*.c third_party/vita2d/*.o)
set_source_files_properties(${VITA2D} PROPERTIES COMPILE_OPTIONS "-O3;-w")

# The app before the plugin: the plugin's CONFIG would otherwise be used for both.
add_executable(app app/main.c app/ui.c app/draw.c app/taiconfig.c app/picture.c third_party/qrcodegen.c
  app/gpu_vita.c ${VITA2D})
target_link_libraries(app taihen_stub SceCtrl_stub SceDisplay_stub SceTouch_stub SceIofilemgr_stub
  SceSysmem_stub SceKernelThreadMgr_stub SceProcessmgr_stub ScePower_stub SceLibKernel_stub
  SceGxm_stub SceCommonDialog_stub SceAppMgr_stub SceSysmodule_stub m)
set_source_files_properties(app/draw.c PROPERTIES COMPILE_OPTIONS "-O3;-ffast-math")
# UNSAFE: the app writes to ur0:tai and ur0:data.
vita_create_self(eboot.bin app UNSAFE)

add_executable(vitacolours plugin/main.c plugin/home.c plugin/paf.c)
target_compile_options(vitacolours PRIVATE -fno-builtin)
target_link_options(vitacolours PRIVATE -nostartfiles -nostdlib)
# Weak: at the plugin's start, Settings may not have a library loaded yet.
target_link_libraries(vitacolours taihen_stub SceLibKernel_stub_weak SceIofilemgr_stub_weak
  SceKernelModulemgr_stub_weak SceSysmem_stub_weak
  SceKernelThreadMgr_stub_weak gcc)
vita_create_self(vitacolours.suprx vitacolours CONFIG ${CMAKE_SOURCE_DIR}/plugin/vitacolours.yml UNSAFE)

vita_create_vpk(VitaColors.vpk VCOL00001 eboot.bin
  VERSION 01.00
  NAME "Vita Colors"
  FILE ${CMAKE_BINARY_DIR}/vitacolours.suprx vitacolours.suprx
  FILE app/art/star.png ours.png
  FILE app/art/heart.png heart.png
  FILE app/art/heart-left.png heart-left.png
  FILE app/art/heart-pair.png heart-pair.png
  FILE app/art/heart-ring.png heart-ring.png
  FILE app/art/heart-chrome.png heart-chrome.png
  FILE app/art/heart-sticker.png heart-sticker.png
  FILE app/art/planet.png planet.png
  FILE app/art/sparkles.png sparkles.png
  FILE LICENSE LICENSE.txt
  FILE THIRD_PARTY.md THIRD_PARTY.txt
  FILE app/sce_sys/icon0.png sce_sys/icon0.png
  FILE app/sce_sys/livearea/contents/bg.png sce_sys/livearea/contents/bg.png
  FILE app/sce_sys/livearea/contents/startup.png sce_sys/livearea/contents/startup.png
  FILE app/sce_sys/livearea/contents/template.xml sce_sys/livearea/contents/template.xml)
add_dependencies(VitaColors.vpk-vpk vitacolours.suprx-self)
