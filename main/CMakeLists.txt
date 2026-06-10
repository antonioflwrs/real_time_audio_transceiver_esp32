file(GLOB_RECURSE SOURCES main.c)
idf_component_register(SRCS ${SOURCES}
                    INCLUDE_DIRS .
                    REQUIRES logger audio wifi web_server tcp_server i2cdev)

set(COMPONENT_ADD_INCLUDEDIRS .)
