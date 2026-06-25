# Operating system interface module
target_sources(runtime_core
	PRIVATE
		${CMAKE_CURRENT_LIST_DIR}/os_file.cpp
		${CMAKE_CURRENT_LIST_DIR}/os_signal.cpp
		${CMAKE_CURRENT_LIST_DIR}/os_socket.cpp
		${CMAKE_CURRENT_LIST_DIR}/os_thread.cpp
		${CMAKE_CURRENT_LIST_DIR}/os_time.cpp
		${CMAKE_CURRENT_LIST_DIR}/os_timer_handle.cpp

	PRIVATE FILE_SET os_headers
	TYPE HEADERS
	BASE_DIRS "${PROJECT_CMAKE_DIR}/src"
	FILES
		${CMAKE_CURRENT_LIST_DIR}/os_def.h
		${CMAKE_CURRENT_LIST_DIR}/os_file.h
		${CMAKE_CURRENT_LIST_DIR}/os_file.inl
		${CMAKE_CURRENT_LIST_DIR}/os_last_error.h
		${CMAKE_CURRENT_LIST_DIR}/os_last_error.inl
		${CMAKE_CURRENT_LIST_DIR}/os_signal.h
		${CMAKE_CURRENT_LIST_DIR}/os_socket.h
		${CMAKE_CURRENT_LIST_DIR}/os_socket.inl
		${CMAKE_CURRENT_LIST_DIR}/os_thread.h
		${CMAKE_CURRENT_LIST_DIR}/os_time.h
		${CMAKE_CURRENT_LIST_DIR}/os_time.inl
		${CMAKE_CURRENT_LIST_DIR}/os_timer_handle.h
)
