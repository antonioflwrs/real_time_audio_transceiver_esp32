file(GLOB_RECURSE SOURCES  *.c)
idf_component_register(
    SRCS ${SOURCES}
    INCLUDE_DIRS .
	REQUIRES driver i2cdev es8388 stflash udp_client udp_server tcp_server command logger wifi
)
