# Dispatcher module
target_sources(runtime_core
	PRIVATE
		${CMAKE_CURRENT_LIST_DIR}/dispatcher_center.cpp
		${CMAKE_CURRENT_LIST_DIR}/type_task.cpp

	PRIVATE FILE_SET dispatcher_headers
	TYPE HEADERS
	BASE_DIRS "${PROJECT_CMAKE_DIR}/src"
	FILES
		${CMAKE_CURRENT_LIST_DIR}/dispatcher_center.h
		${CMAKE_CURRENT_LIST_DIR}/type_task.h
		${CMAKE_CURRENT_LIST_DIR}/type_task.inl
)
