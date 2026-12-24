# LVGL is cloned by the Makefile. Its own build files need Kconfig options that lv_conf.h replaces.
file(GLOB_RECURSE sources lvgl/src/*.c)
idf_component_register(SRCS memory.c ${sources} INCLUDE_DIRS lvgl ../.. PRIV_REQUIRES esp_timer)
target_compile_definitions(${COMPONENT_LIB} PUBLIC LV_CONF_INCLUDE_SIMPLE LV_LVGL_H_INCLUDE_SIMPLE)
target_compile_options(${COMPONENT_LIB} PRIVATE -O2 -w)
