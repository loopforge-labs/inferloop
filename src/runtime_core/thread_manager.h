// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <functional>
#include <memory>
#include <unordered_set>

#include "runtime_core/comm_def.h"

#include "runtime_core/export.h"

#include "runtime_core/os/os_thread.h"
#include "runtime_core/mutex/thread_mutex.h"

namespace runtime
{
    /**
     * @class ThreadManager
     * @brief Thread management singleton for the retained Linux runtime
     *
     * Provides thread creation, naming, affinity setting, and lifecycle management.
     * Thread-safe for all public methods unless otherwise noted.
     */
    class RUNTIME_CORE_EXPORT ThreadManager
    {
    public:
        // ====================================================================
        // Type Definitions
        // ====================================================================
        using thread_handle = pthread_t;
        using stack_size_type = std::size_t;

        using ThreadFunc = std::function<void(void*)>;

        // ====================================================================
        // Nested Types
        // ====================================================================

        /**
         * @brief Thread startup data passed to thread entry point
         */
        struct SThreadData
        {
            std::function<void(void*)> func;
            void* args;

            SThreadData(std::function<void(void*)> f, void* a) noexcept
                : func(std::move(f)), args(a)
            {
            }
        };

        /**
         * @brief Thread join policy for created threads
         */
        enum class ThreadJoinPolicy
        {
            kJoinable,
            kDetached
        };

        /**
         * @class ThreadHandle
         * @brief RAII wrapper for pthread handles
         * 
         * Automatically joins and cleans up thread resources on destruction.
         * Supports move semantics for ownership transfer.
         * 
         * @warning Destructor performs blocking Join(). If the thread is stuck or 
         *          takes long to complete, destruction will block indefinitely.
         *          Best practice: explicitly call Join() or Detach() before destruction.
         * 
         * @example
         *   ThreadHandle handle;
         *   CreateThread(handle.getRef(), ...);
         *   // ... thread runs ...
         *   handle.Join(); // Explicit join recommended
         *   // Automatically joined and cleaned up when handle goes out of scope
         */
        class RUNTIME_CORE_EXPORT ThreadHandle
        {
        public:
            ThreadHandle() noexcept;
            explicit ThreadHandle(thread_handle h) noexcept;
            ~ThreadHandle() noexcept;

            // Move semantics (transfer ownership)
            ThreadHandle(ThreadHandle&& other) noexcept;
            ThreadHandle& operator=(ThreadHandle&& other) noexcept;

            // Delete copy semantics (prevent double-join)
            ThreadHandle(const ThreadHandle&) = delete;
            ThreadHandle& operator=(const ThreadHandle&) = delete;

            /**
             * @brief Joins the thread and waits for completion
             * @return 0 on success, -1 on failure
             * @note After successful join, the handle becomes invalid
             */
            [[nodiscard]] std::int32_t Join() noexcept;

            /**
             * @brief Detaches the thread (no longer managed by this handle)
             * @note After detach, the handle becomes invalid
             */
            void Detach() noexcept;

            /**
             * @brief Checks if the handle is valid (not joined/detached)
             */
            [[nodiscard]] bool isValid() const noexcept;

            /**
             * @brief Gets the raw handle value (for reading only)
             */
            [[nodiscard]] thread_handle Get() const noexcept;

            /**
             * @brief Gets a reference to the handle (for writing, e.g., CreateThread)
             */
            [[nodiscard]] thread_handle& getRef() noexcept;

            /**
             * @brief Swaps contents with another ThreadHandle
             */
            void swap(ThreadHandle& other) noexcept;

            /**
             * @brief ADL-friendly swap
             */
            friend void swap(ThreadHandle& a, ThreadHandle& b) noexcept
            {
                a.swap(b);
            }

        private:
            thread_handle m_handle;
        };

        // ====================================================================
        // Constants
        // ====================================================================
        static constexpr stack_size_type kMinStackSize = 8 * 1024 * 1024;

        // ====================================================================
        // Public Interface
        // ====================================================================

        ~ThreadManager() noexcept = default;

        /**
         * @brief Gets the singleton instance
         * @return Reference to the thread manager instance
         */
        [[nodiscard]] static ThreadManager& Instance() noexcept;

        /**
         * @brief Creates a new thread
         * @param h Output parameter for the thread handle
         * @param func Thread function to execute
         * @param args Arguments to pass to the thread function
         * @param stackSize Stack size for the new thread
         * @param stat Join policy (default: detached)
         * @return 0 on success, -1 on failure
         */
        [[nodiscard]] static std::int32_t CreateThread(
            thread_handle& h,
            ThreadFunc func,
            void* args,
            stack_size_type stackSize,
            ThreadJoinPolicy stat = ThreadJoinPolicy::kDetached) noexcept;

        /**
         * @brief Sets CPU affinity for the current thread
         * @note Thread-safe. Assigns CPUs in round-robin fashion.
         */
    void setAffinity() noexcept;

        /**
         * @brief Unregisters a thread from affinity tracking
         * @param threadID Thread ID to unregister
         */
    void UnregisterThread(runtime::socket::thread_type threadID) noexcept;

    /**
     * @brief Sets the name of the current thread for debugging purposes
     * @param name Thread name (will be truncated to Linux limits if necessary)
     * @note Linux limit: 15 characters plus the null terminator
     */
    static void setCurrentThreadName(const char* name) noexcept;

    /**
     * @brief Waits for a thread to complete and cleans up its resources
     * @param h Thread handle to wait for (will be set to invalid after completion)
     * @return 0 on success, -1 on failure
     * @note This is a blocking call. The handle will be invalidated after successful join.
     */
        [[nodiscard]] static std::int32_t JoinAndCloseThread(thread_handle& h) noexcept;

    private:
        // ====================================================================
        // Private (Singleton pattern)
        // ====================================================================

        ThreadManager() noexcept;
        ThreadManager(const ThreadManager&) = delete;
        ThreadManager& operator=(const ThreadManager&) = delete;

        /**
         * @brief Initializes the thread manager
         * @note Called automatically by constructor
         */
        void Init() noexcept;

        // ====================================================================
        // Retained Linux implementation
        // ====================================================================
        static void* ThreadProc(void* param) noexcept;
        static std::int32_t ConfigurePosixAttributes(
            pthread_attr_t& attr,
            stack_size_type& stackSize,
            ThreadJoinPolicy policy) noexcept;
        static std::int32_t CreateThreadInternal(
            thread_handle& handle,
            stack_size_type& stackSize,
            ThreadJoinPolicy policy,
            std::unique_ptr<SThreadData>& threadData) noexcept;

        // ====================================================================
        // Member Variables
        // ====================================================================

        std::int32_t m_processors = 0;
        std::int32_t m_curProcessorsNo = 0;

        std::unordered_set<runtime::socket::thread_type> m_affinitySet;  ///< O(1) lookup for thread IDs
        ThreadMutex m_mutex;
    };
} // namespace runtime
