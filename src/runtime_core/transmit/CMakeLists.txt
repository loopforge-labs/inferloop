# Transmission module
target_sources(runtime_core
	PRIVATE
		${CMAKE_CURRENT_LIST_DIR}/ip_address.cpp

	PRIVATE FILE_SET transmit_headers
	TYPE HEADERS
	BASE_DIRS "${PROJECT_CMAKE_DIR}/src"
	FILES
		${CMAKE_CURRENT_LIST_DIR}/io_handler_base.h
		${CMAKE_CURRENT_LIST_DIR}/io_handler_base.inl
		${CMAKE_CURRENT_LIST_DIR}/ip_address.h
		${CMAKE_CURRENT_LIST_DIR}/ip_address.inl
		${CMAKE_CURRENT_LIST_DIR}/transmit_common.h
)
