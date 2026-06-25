target_sources(runtime_core
	PRIVATE
		${CMAKE_CURRENT_LIST_DIR}/rw_thread_mutex.cpp
		${CMAKE_CURRENT_LIST_DIR}/spin_lock.cpp
		${CMAKE_CURRENT_LIST_DIR}/thread_mutex.cpp
	PRIVATE
		FILE_SET mutex_headers TYPE HEADERS
		BASE_DIRS "${PROJECT_CMAKE_DIR}/src"
		FILES
			${CMAKE_CURRENT_LIST_DIR}/guard.h
			${CMAKE_CURRENT_LIST_DIR}/guard.inl
			${CMAKE_CURRENT_LIST_DIR}/null_mutex.h
			${CMAKE_CURRENT_LIST_DIR}/null_mutex.inl
			${CMAKE_CURRENT_LIST_DIR}/rw_thread_mutex.h
			${CMAKE_CURRENT_LIST_DIR}/rw_thread_mutex.inl
			${CMAKE_CURRENT_LIST_DIR}/spin_lock.h
			${CMAKE_CURRENT_LIST_DIR}/spin_lock.inl
			${CMAKE_CURRENT_LIST_DIR}/thread_mutex.h
			${CMAKE_CURRENT_LIST_DIR}/thread_mutex.inl
)