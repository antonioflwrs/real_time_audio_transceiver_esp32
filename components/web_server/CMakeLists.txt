file(GLOB_RECURSE SOURCES *.c)
idf_component_register(SRCS ${SOURCES}
                       INCLUDE_DIRS .
		       REQUIRES esp_http_server wifi logger app_update
                       EMBED_TXTFILES "favicon.ico"
                                   "upload_script.html")
