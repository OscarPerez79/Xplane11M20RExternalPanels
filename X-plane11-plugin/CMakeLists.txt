cmake_minimum_required(VERSION 3.10)
project(xplane_fifo_plugin C)

set(XPLANE_SDK_DIR "/opt/xplane/X-Plane 11/SDK/xpsdk" CACHE PATH "Ruta al SDK d'X-Plane")

add_library(lin.xpl SHARED m20rpanel.c)
target_compile_definitions(lin.xpl PRIVATE 
    LIN=1 
    IBM=0 
    APL=0 
    XPLM200=1 
    XPLM210=1
)

target_include_directories(lin.xpl PRIVATE
    "${XPLANE_SDK_DIR}/CHeaders"
    "${XPLANE_SDK_DIR}/CHeaders/XPLM"
    "${XPLANE_SDK_DIR}/CHeaders/Widgets"
)

target_compile_definitions(lin.xpl PRIVATE LIN=1 IBM=0 APL=0)

set_target_properties(lin.xpl PROPERTIES PREFIX "" SUFFIX ".xpl")