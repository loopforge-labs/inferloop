target_sources(runtime_core
	PRIVATE
		${CMAKE_CURRENT_LIST_DIR}/gateway_service_msg.cpp
	PRIVATE FILE_SET gateway_headers
	TYPE HEADERS
	BASE_DIRS "${PROJECT_CMAKE_DIR}/src"
	FILES
		${CMAKE_CURRENT_LIST_DIR}/gateway_service.h
		${CMAKE_CURRENT_LIST_DIR}/gateway_service.inl
		${CMAKE_CURRENT_LIST_DIR}/gateway_service_msg.h
		${CMAKE_CURRENT_LIST_DIR}/gateway_service_msg.inl
)
