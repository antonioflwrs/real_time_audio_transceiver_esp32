file(GLOB_RECURSE SOURCES *.c)
idf_component_register(SRCS ${SOURCES}
                       INCLUDE_DIRS .
                       REQUIRES esp_wifi pcf85263 ds3231 nspiffs fatfs wifi sdmmc nvs_flash)
