cmake_minimum_required(VERSION 3.10)
project(xplane_fifo_plugin C)

# Ruta al SDK de X-Plane (ajustar segons la instal·lació)
set(XPLANE_SDK_DIR "/opt/X-Plane 11/SDK/xpsdk" CACHE PATH "Ruta al SDK d'X-Plane")

include_directories(${XPLANE_SDK_DIR}/CHeaders)
link_directories(${XPLANE_SDK_DIR}/Libraries/Linux)

add_library(lin.xpl SHARED m20rpanel.c)
target_link_libraries(lin.xpl XPLM_64)
set_target_properties(lin.xpl PROPERTIES PREFIX "" SUFFIX ".xpl")