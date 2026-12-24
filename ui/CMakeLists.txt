file(GLOB sources *.c fonts/*.c)
idf_component_register(SRCS ${sources} INCLUDE_DIRS . REQUIRES lvgl)
