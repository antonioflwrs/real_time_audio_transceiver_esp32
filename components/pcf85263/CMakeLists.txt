idf_component_register(
    SRCS "pcf85263.c"
    INCLUDE_DIRS .
    REQUIRES i2cdev log
)
