// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <string>
#include <string_view>
#include <type_traits>

#include <fmt/format.h>
#include "runtime_core/export.h"

namespace runtime
{
    class RuntimeStringView;

    /**
     * @brief Optimized string class with Small String Optimization (SSO)
     *
     * RuntimeString is the project's single owning string type. It keeps small
     * payloads inline and falls back to heap storage for larger values.
     *
     * @note This class is designed for C++17 compatibility and gcc 8.4.0
     * @note Thread safety: Not thread-safe. External synchronization required for concurrent access
     * @note Exception safety: All public APIs are noexcept and report failures via
     *       logging / fallback-to-empty, with one documented exception: at()
     *       throws std::out_of_range to match std::string's bounds-checked
     *       contract. All other accessors (operator[], Front, Back) are noexcept.
     */
    class RUNTIME_CORE_EXPORT RuntimeString
    {
    public:
        /** @brief Special value indicating "not found" or "until end" */
        static constexpr std::size_t npos = static_cast<std::size_t>(-1);

        //-----------------------------------------------------------------
        // Constructor and Destructor
        //-----------------------------------------------------------------

        /**
         * @brief Default constructor - creates empty string
         * @note Uses SSO mode, no heap allocation
         */
        RuntimeString() noexcept;

        /**
         * @brief Copy constructor
         * @param str Source string to copy from
         * @note Preserves storage mode optimization based on string length
         */
        RuntimeString(const RuntimeString& str) noexcept;

        /**
         * @brief Move constructor
         * @param str Source string to move from (left in valid but unspecified state)
         * @note Efficient transfer of heap storage when applicable
         */
        RuntimeString(RuntimeString&& str) noexcept;

        /**
         * @brief Construct from null-terminated C-string
         * @param psz Null-terminated string pointer (may be nullptr)
         * @note If psz is nullptr, creates empty string
         */
        RuntimeString(const char* psz) noexcept;

        /**
         * @brief Construct from single character
         * @param c Character to initialize string with
         * @note Always uses SSO mode for single character
         */
        RuntimeString(char c) noexcept;

        /**
         * @brief Construct from character array with explicit length
         * @param src Character array pointer (may contain null characters)
         * @param len Number of characters to copy
         * @note If src is nullptr and len > 0, creates empty string
         */
        RuntimeString(const char* src, const std::size_t len) noexcept;

        /**
         * @brief Construct string with repeated character
         * @param count Number of characters to repeat
         * @param ch Character to repeat
         * @note If count is 0, creates empty string
         */
        RuntimeString(const std::size_t count, const char ch) noexcept;

        /**
         * @brief Construct from substring of string_view
         * @param sv Source string view
         * @param pos Starting position in sv
         * @param count Number of characters to copy (npos = until end)
         * @note If pos >= sv.size(), creates empty string
         */
        RuntimeString(const std::string_view& sv, const std::size_t pos, const std::size_t count = npos) noexcept;

        /**
         * @brief Construct from std::string
         * @param str Source std::string
         */
        RuntimeString(const std::string& str) noexcept;

        /**
         * @brief Construct from std::string_view
         * @param str Source string view
         */
        RuntimeString(const std::string_view& str) noexcept;

        /**
         * @brief Construct from RuntimeStringView
         * @param view Source string view
         */
        RuntimeString(const RuntimeStringView& view) noexcept;

        /**
         * @brief Destructor - automatically releases any heap-allocated memory
         */
        ~RuntimeString() noexcept;

        //-----------------------------------------------------------------
        // Assignment Operators
        //-----------------------------------------------------------------

        /**
         * @brief Copy assignment operator
         * @param str Source string to copy from
         * @return Reference to this string
         * @note Self-assignment safe
         */
        RuntimeString& operator=(const RuntimeString& str) noexcept;

        /**
         * @brief Move assignment operator
         * @param str Source string to move from
         * @return Reference to this string
         * @note Self-assignment safe, source left in valid state
         */
        RuntimeString& operator=(RuntimeString&& str) noexcept;

        /**
         * @brief Assign from null-terminated C-string
         * @param psz Null-terminated string pointer (may be nullptr)
         * @return Reference to this string
         * @note If psz is nullptr, string becomes empty
         */
        RuntimeString& operator=(const char* psz) noexcept;

        /**
         * @brief Assign from RuntimeStringView
         * @param view Source string view
         * @return Reference to this string
         */
        RuntimeString& operator=(const RuntimeStringView& view) noexcept;

        /**
         * @brief Assign from numeric/boolean value
         * @tparam T Integral type (including bool, char)
         * @param value Numeric value to convert to string
         * @return Reference to this string
         * @note bool converts to "true"/"false", other types use decimal representation
         */
        template <typename T, typename = std::enable_if_t<std::is_integral_v<T>>>
        RuntimeString& operator=(const T value) noexcept;

        /**
         * @brief Assign from float value
         * @param f Float value to convert to string
         * @return Reference to this string
         * @note Uses "%g" format, handles NaN/Infinity specially
         */
        RuntimeString& operator=(const float f) noexcept;

        /**
         * @brief Assign from double value
         * @param f Double value to convert to string
         * @return Reference to this string
         * @note Uses "%g" format, handles NaN/Infinity specially
         */
        RuntimeString& operator=(const double f) noexcept;

        //-----------------------------------------------------------------
        // Append and Concatenation Operations
        //-----------------------------------------------------------------

        /**
         * @brief Create new string by concatenating with another string
         * @param other String to append
         * @return New string containing concatenated result
         * @note Does not modify either operand
         */
        [[nodiscard]] RuntimeString operator+(const RuntimeString& other) const noexcept;

        /**
         * @brief Create new string by concatenating with C-string
         * @param psz Null-terminated string to append (may be nullptr)
         * @return New string containing concatenated result
         * @note If psz is nullptr, returns copy of this string
         */
        [[nodiscard]] RuntimeString operator+(const char* psz) const noexcept;

        /**
         * @brief Append another string to this string
         * @param str String to append
         * @return Reference to this string
         */
        RuntimeString& operator+=(const RuntimeString& str) noexcept;

        /**
         * @brief Append C-string to this string
         * @param psz Null-terminated string to append (may be nullptr)
         * @return Reference to this string
         * @note If psz is nullptr, no operation performed
         */
        RuntimeString& operator+=(const char* psz) noexcept;

        /**
         * @brief Append numeric/boolean value to string
         * @tparam T Integral type (including bool, char)
         * @param value Numeric value to convert and append
         * @return Reference to this string
         * @note bool converts to "true"/"false", other types use decimal representation
         */
        template <typename T, typename = std::enable_if_t<std::is_integral_v<T>>>
        RuntimeString& operator+=(const T value) noexcept;

        /**
         * @brief Append float value to string
         * @param f Float value to convert and append
         * @return Reference to this string
         * @note Uses "%g" format, handles NaN/Infinity specially
         */
        RuntimeString& operator+=(const float f) noexcept;

        /**
         * @brief Append double value to string
         * @param f Double value to convert and append
         * @return Reference to this string
         * @note Uses "%g" format, handles NaN/Infinity specially
         */
        RuntimeString& operator+=(const double f) noexcept;

        /**
         * @brief Append single character (STL compatibility)
         * @param c Character to append
         * @note Equivalent to operator+=(char)
         */
        void push_back(char c) noexcept;

        /**
         * @brief Append null-terminated C-string
         * @param src Null-terminated string to append (may be nullptr)
         * @note If src is nullptr, no operation performed
         */
        void Append(const char* src) noexcept;

        /**
         * @brief Append character array with explicit length
         * @param src Character array pointer
         * @param len Number of characters to append
         * @note If src is nullptr and len > 0, no operation performed
         */
        void Append(const char* src, const std::size_t len) noexcept;

        /**
         * @brief Append path component using the retained Linux path separator
         * @param str Path component to append
         * @note Automatically handles separator normalization and deduplication
         * @note Uses '/' for the retained Linux runtime
         */
        void AppendPath(const RuntimeString& str) noexcept;

        /**
         * @brief Append C-string path component with platform-appropriate separator
         * @param psz Path component to append (may be nullptr)
         * @note If psz is nullptr, appends only separator if string doesn't end with one
         */
        void AppendPath(const char* psz) noexcept;

        /**
         * @brief Format string using printf-style format and arguments
         * @tparam Args Types of format arguments
         * @param format Format string
         * @param args Format arguments
         * @note Uses fmt library for formatting with printf-style call sites
         * @note Clears existing content and replaces with formatted result
         */
        template <typename... Args>
        void Format(const char* format, Args&&... args) noexcept;

        //-----------------------------------------------------------------
        // Element Access and Iteration
        //-----------------------------------------------------------------

        /**
         * @brief Access character at index (mutable, no bounds checking)
         * @param index Character index
         * @return Reference to character at index
         * @note Undefined behavior if index >= size()
         */
        char& operator[](const std::size_t index) noexcept;

        /**
         * @brief Access character at index (immutable, no bounds checking)
         * @param index Character index
         * @return Character at index
         * @note Undefined behavior if index >= size()
         */
        char operator[](const std::size_t index) const noexcept;

        /**
         * @brief Access character at index with bounds checking
         * @param index Character index
         * @return Reference to character at index
         * @throws std::out_of_range if index >= size()
         */
        char& at(const std::size_t index);

        /**
         * @brief Access character at index with bounds checking (immutable)
         * @param index Character index
         * @return Character at index
         * @throws std::out_of_range if index >= size()
         */
        char at(const std::size_t index) const;

        /**
         * @brief Get last character in string
         * @return Last character, or '\\0' if string is empty
         * @note Safe to call on empty strings
         */
        [[nodiscard]] char Back() const noexcept;

        /**
         * @brief Get pointer to string beginning (mutable)
         * @return Pointer to first character
         * @note Legacy method - prefer begin() for STL compatibility
         */
        [[nodiscard]] char* Begin() noexcept;

        /**
         * @brief Get pointer to one-past-end of string (mutable)
         * @return Pointer to one-past-end character
         * @note Legacy method - prefer end() for STL compatibility
         */
        [[nodiscard]] char* End() noexcept;

        /**
         * @brief Iterator type for STL compatibility
         */
        using iterator = char*;

        /**
         * @brief Const iterator type for STL compatibility
         */
        using const_iterator = const char*;

        /**
         * @brief Get iterator to string beginning (mutable)
         * @return Iterator to first character
         */
        [[nodiscard]] iterator begin() noexcept;

        /**
         * @brief Get iterator to string beginning (immutable)
         * @return Const iterator to first character
         */
        [[nodiscard]] const_iterator begin() const noexcept;

        /**
         * @brief Get iterator to one-past-end (mutable)
         * @return Iterator to one-past-end
         */
        [[nodiscard]] iterator end() noexcept;

        /**
         * @brief Get iterator to one-past-end (immutable)
         * @return Const iterator to one-past-end
         */
        [[nodiscard]] const_iterator end() const noexcept;

        //-----------------------------------------------------------------
        // Comparison Operations
        //-----------------------------------------------------------------

        /**
         * @brief Greater-than comparison with another string
         * @param str String to compare with
         * @return true if this string is lexicographically greater than str
         */
        [[nodiscard]] bool operator>(const RuntimeString& str) const noexcept;

        /**
         * @brief Less-than comparison with another string
         * @param str String to compare with
         * @return true if this string is lexicographically less than str
         */
        [[nodiscard]] bool operator<(const RuntimeString& str) const noexcept;

        /**
         * @brief Greater-than-or-equal comparison with another string
         * @param str String to compare with
         * @return true if this string is lexicographically >= str
         */
        [[nodiscard]] bool operator>=(const RuntimeString& str) const noexcept;

        /**
         * @brief Less-than-or-equal comparison with another string
         * @param str String to compare with
         * @return true if this string is lexicographically <= str
         */
        [[nodiscard]] bool operator<=(const RuntimeString& str) const noexcept;

        /**
         * @brief Greater-than comparison with C-string
         * @param psz Null-terminated string to compare with
         * @return true if this string is lexicographically greater than psz
         * @note If psz is nullptr, result depends on whether this string is empty
         */
        [[nodiscard]] bool operator>(const char* psz) const noexcept;

        /**
         * @brief Less-than comparison with C-string
         * @param psz Null-terminated string to compare with
         * @return true if this string is lexicographically less than psz
         * @note If psz is nullptr, result depends on whether this string is empty
         */
        [[nodiscard]] bool operator<(const char* psz) const noexcept;

        /**
         * @brief Inequality comparison with another string
         * @param str String to compare with
         * @return true if strings are not equal
         */
        [[nodiscard]] bool operator!=(const RuntimeString& str) const noexcept;

        /**
         * @brief Equality comparison with another string
         * @param str String to compare with
         * @return true if strings are equal (content and length)
         */
        [[nodiscard]] bool operator==(const RuntimeString& str) const noexcept;

        /**
         * @brief Equality comparison with C-string
         * @param psz Null-terminated string to compare with
         * @return true if strings are equal
         * @note If psz is nullptr, returns true only if this string is empty
         */
        [[nodiscard]] bool operator==(const char* psz) const noexcept;

        /**
         * @brief Equality comparison with single character
         * @param c Character to compare with
         * @return true if string length is 1 and contains only character c
         */
        [[nodiscard]] bool operator==(char c) const noexcept;

        /**
         * @brief Equality comparison with RuntimeStringView
         * @param view String view to compare with
         * @return true if strings are equal
         */
        [[nodiscard]] bool operator==(const RuntimeStringView& view) const noexcept;

        /**
         * @brief Inequality comparison with RuntimeStringView
         * @param view String view to compare with
         * @return true if strings are not equal
         */
        [[nodiscard]] bool operator!=(const RuntimeStringView& view) const noexcept;

        /**
         * @brief Compare string content with character array
         * @param p Character array pointer
         * @param len Length of character array
         * @return true if content and length match exactly
         * @note If p is nullptr, returns true only if len is 0 and string is empty
         */
        [[nodiscard]] bool isEqual(const char* p, const std::size_t len) const noexcept;

        /**
         * @brief Three-way comparison with another string
         * @param other String to compare with
         * @return <0 if this < other, 0 if equal, >0 if this > other
         * @note Uses lexicographic comparison, then length as tiebreaker
         */
        [[nodiscard]] int compare(const RuntimeString& other) const noexcept;

        /**
         * @brief Three-way comparison with C-string
         * @param psz Null-terminated string to compare with
         * @return <0 if this < psz, 0 if equal, >0 if this > psz
         * @note If psz is nullptr, returns >0 if this string is non-empty, 0 if empty
         */
        [[nodiscard]] int compare(const char* psz) const noexcept;

        //-----------------------------------------------------------------
        // String Search Operations
        //-----------------------------------------------------------------

        /**
         * @brief Find last occurrence of character within range [0, pos)
         * @param c Character to search for
         * @param pos Upper bound of search range (exclusive)
         * @return Index of last occurrence, or npos if not found
         * @note If pos > size(), searches entire string
         */
        [[nodiscard]] std::size_t RFind(const char c, const std::size_t pos) const noexcept;

        /**
         * @brief Find last occurrence of character in entire string
         * @param c Character to search for
         * @return Index of last occurrence, or npos if not found
         */
        [[nodiscard]] std::size_t RFind(const char c) const noexcept;

        /**
         * @brief Find first occurrence of character starting from position
         * @param c Character to search for
         * @param pos Starting position for search
         * @return Index of first occurrence at or after pos, or npos if not found
         * @note If pos >= size(), returns npos
         */
        [[nodiscard]] std::size_t Find(const char c, const std::size_t pos = 0) const noexcept;

        /**
         * @brief Find first occurrence of string
         * @param str String to search for
         * @return Index of first occurrence, or npos if not found
         */
        [[nodiscard]] std::size_t Find(const RuntimeString& str) const noexcept;

        /**
         * @brief Find first occurrence of C-string
         * @param psz Null-terminated string to search for
         * @return Index of first occurrence, or npos if not found
         * @note If psz is nullptr, returns npos
         * @note If psz is empty string, returns 0
         */
        [[nodiscard]] std::size_t Find(const char* psz) const noexcept;

        /**
         * @brief Check whether the string starts with the given prefix
         * @param prefix Prefix to check
         * @return true if this string starts with prefix
         */
        [[nodiscard]] bool StartsWith(const RuntimeStringView& prefix) const noexcept;

        /**
         * @brief Check whether the string starts with the given C-string prefix
         * @param psz Null-terminated prefix (may be nullptr => treated as empty)
         * @return true if this string starts with psz
         */
        [[nodiscard]] bool StartsWith(const char* psz) const noexcept;

        /**
         * @brief Check whether the string ends with the given suffix
         * @param suffix Suffix to check
         * @return true if this string ends with suffix
         */
        [[nodiscard]] bool EndsWith(const RuntimeStringView& suffix) const noexcept;

        /**
         * @brief Check whether the string ends with the given C-string suffix
         * @param psz Null-terminated suffix (may be nullptr => treated as empty)
         * @return true if this string ends with psz
         */
        [[nodiscard]] bool EndsWith(const char* psz) const noexcept;

        /**
         * @brief Check whether the string contains the given substring
         * @param needle Substring to search for
         * @return true if substring exists within the string
         */
        [[nodiscard]] bool Contains(const RuntimeStringView& needle) const noexcept;

        /**
         * @brief Check whether the string contains the given C-string substring
         * @param psz Null-terminated substring (may be nullptr => treated as empty)
         * @return true if substring exists within the string
         */
        [[nodiscard]] bool Contains(const char* psz) const noexcept;

        //-----------------------------------------------------------------
        // Substring and View Operations
        //-----------------------------------------------------------------

        /**
         * @brief Create substring from position to end
         * @param off Starting position
         * @return New string containing characters from off to end
         * @note If off >= size(), returns empty string
         */
        [[nodiscard]] RuntimeString Substr(const std::size_t off) const noexcept;

        /**
         * @brief Create substring with specified position and length
         * @param off Starting position
         * @param count Maximum number of characters to include
         * @return New string containing at most count characters from off
         * @note If off >= size(), returns empty string
         * @note Actual length may be less than count if reaching end of string
         */
        [[nodiscard]] RuntimeString Substr(const std::size_t off, const std::size_t count) const noexcept;

        /**
         * @brief Create string view from position to end
         * @param off Starting position
         * @return String view covering characters from off to end
         * @note If off >= size(), returns empty view
         */
        [[nodiscard]] RuntimeStringView StrView(const std::size_t off) const noexcept;

        /**
         * @brief Create string view with specified position and length
         * @param off Starting position
         * @param count Maximum number of characters to include
         * @return String view covering at most count characters from off
         * @note If off >= size(), returns empty view
         */
        [[nodiscard]] RuntimeStringView StrView(const std::size_t off, const std::size_t count) const noexcept;

        /**
         * @brief Check if string is empty
         * @return true if string length is 0
         */
        [[nodiscard]] bool isEmpty() const noexcept;

        /**
         * @brief Check if string is empty (STL compatibility)
         * @return true if string length is 0
         */
        [[nodiscard]] bool empty() const noexcept;

        /**
         * @brief Check if string is not empty
         * @return true if string length > 0
         */
        [[nodiscard]] bool isNotEmpty() const noexcept;

        //-----------------------------------------------------------------
        // String Access Methods
        //-----------------------------------------------------------------

        /**
         * @brief Get string length (STL compatibility)
         * @return Number of characters in string (excluding null terminator)
         */
        [[nodiscard]] std::size_t size() const noexcept;

        /**
         * @brief Get string length (STL compatibility, alias for size())
         * @return Number of characters in string
         */
        [[nodiscard]] std::size_t length() const noexcept;

        /**
         * @brief Get string length
         * @return Number of characters in string (excluding null terminator)
         */
        [[nodiscard]] std::size_t Size() const noexcept;

        /**
         * @brief Get buffer capacity
         * @return Maximum number of characters that can be stored without reallocation
         * @note Does not include space reserved for null terminator
         */
        [[nodiscard]] std::size_t Capacity() const noexcept;

        /**
         * @brief Get null-terminated C-string (immutable)
         * @return Pointer to null-terminated character array
         * @note Always returns valid pointer, never nullptr
         */
        [[nodiscard]] const char* c_str() const noexcept;

        /**
         * @brief Get character array pointer (mutable)
         * @return Pointer to character array
         * @note May or may not be null-terminated depending on usage
         */
        [[nodiscard]] char* data() noexcept;

        /**
         * @brief Get character array pointer (immutable)
         * @return Pointer to character array
         * @note Always null-terminated
         */
        [[nodiscard]] const char* data() const noexcept;

        /**
         * @brief Get character array pointer (mutable)
         * @return Pointer to character array
         * @note Equivalent to data()
         */
        [[nodiscard]] char* Data() noexcept;

        /**
         * @brief Get character array pointer (immutable)
         * @return Pointer to character array
         * @note Equivalent to data()
         */
        [[nodiscard]] const char* Data() const noexcept;

        /**
         * @brief Resize string to specified length
         * @param size New string length
         * @param c Character to fill new positions (if expanding)
         * @note If size < current length, truncates string
         * @note If size > current length, fills new positions with c
         */
        void resize(const std::size_t size, const char c = '\0') noexcept;

        /**
         * @brief Reserve storage capacity
         * @param size Minimum capacity to reserve
         * @note Does not change string content or length
         * @note May allocate more than requested for growth optimization
         */
        void reserve(const std::size_t size) noexcept;

        /**
         * @brief Reduce memory usage by shrinking capacity to fit current size
         * @note May switch from heap to SSO if string is small enough
         * @note No effect if already using optimal storage
         */
        void ShrinkFit() noexcept;

        /**
         * @brief Prepare writable buffer for manual data writing
         * @param capacity Minimum capacity required
         * @return Pointer to writable buffer, or nullptr on allocation failure
         * @note Must call CommitSize() after writing to update string length
         * @note Buffer is guaranteed to have at least capacity writable bytes
         */
        [[nodiscard]] char* PrepareBuffer(const std::size_t capacity) noexcept;

        /**
         * @brief Commit actual written size after manual buffer writing
         * @param actualSize Number of characters actually written to buffer
         * @note Must be called after PrepareBuffer() and manual writing
         * @note Automatically adds null terminator at position actualSize
         */
        void CommitSize(const std::size_t actualSize) noexcept;

        //-----------------------------------------------------------------
        // String Modification Operations
        //-----------------------------------------------------------------

        /**
         * @brief Clear string content (STL compatibility)
         * @note Sets length to 0, may not deallocate memory
         */
        void clear() noexcept;

        /**
         * @brief Clear string content
         * @note Sets length to 0, may not deallocate memory
         */
        void Clear() noexcept;

        /**
         * @brief Assign from null-terminated string
         * @param src Null-terminated string pointer (may be nullptr)
         * @note If src is nullptr, string becomes empty
         */
        void Assign(const char* src) noexcept;
        void assign(const char* src) noexcept;

        /**
         * @brief Assign from character array with specified length
         * @param src Character array pointer
         * @param len Number of characters to copy
         * @note If src is nullptr and len > 0, string becomes empty
         * @note Self-assignment safe
         */
        void Assign(const char* src, const std::size_t len) noexcept;
        void assign(const char* src, const std::size_t len) noexcept;

        /**
         * @brief Remove characters from the beginning of the string
         * @param size Number of characters to remove
         * @note If size >= current length, string becomes empty
         */
        void TrimLeft(const std::size_t size) noexcept;

        /**
         * @brief Remove leading whitespace characters
         * @note Removes spaces, tabs, newlines, carriage returns
         */
        void TrimLeft() noexcept;

        /**
         * @brief Remove characters from the end of the string
         * @param size Number of characters to remove
         * @note If size >= current length, string becomes empty
         */
        void TrimRight(const std::size_t size) noexcept;

        /**
         * @brief Remove trailing whitespace characters
         * @note Removes spaces, tabs, newlines, carriage returns
         */
        void TrimRight() noexcept;

        /**
         * @brief Remove both leading and trailing whitespace
         * @note Equivalent to TrimLeft() followed by TrimRight()
         */
        void Trim() noexcept;

        /**
         * @brief Convert all lowercase letters to uppercase
         * @note Only affects ASCII letters a-z
         */
        void MakeUpper() noexcept;

        /**
         * @brief Convert all uppercase letters to lowercase
         * @note Only affects ASCII letters A-Z
         */
        void MakeLower() noexcept;

        /**
         * @brief Replace substring with another string
         * @param pos Starting position of substring to replace
         * @param count Number of characters to replace
         * @param psz Replacement string (may be nullptr)
         * @note If psz is nullptr, effectively erases the substring
         * @note If pos >= size(), no operation performed
         */
        void replace(const std::size_t pos, const std::size_t count, const char* psz) noexcept;

        /**
         * @brief Insert string at specified position
         * @param pos Position to insert at
         * @param psz String to insert (may be nullptr)
         * @note If psz is nullptr, no operation performed
         * @note If pos > size(), inserts at end
         */
        void insert(const std::size_t pos, const char* psz) noexcept;

        /**
         * @brief Erase characters from the string
         * @param pos Starting position (default: 0)
         * @param count Number of characters to erase (default: npos = all)
         * @note If pos >= size(), no operation performed
         */
        void erase(const std::size_t pos = 0, const std::size_t count = npos) noexcept;

        /**
         * @brief Remove the specified prefix if present
         * @param prefix Prefix to remove when present
         */
        void TrimPrefix(const RuntimeStringView& prefix) noexcept;

        /**
         * @brief Remove the specified suffix if present
         * @param suffix Suffix to remove when present
         */
        void TrimSuffix(const RuntimeStringView& suffix) noexcept;

        /**
         * @brief Replace all occurrences of a substring with another substring
         * @param from Null-terminated substring to be replaced (ignored if null or empty)
         * @param to Null-terminated replacement substring (nullptr treated as empty)
         * @note Safe and simple implementation that rebuilds the string
         */
        void ReplaceAll(const char* from, const char* to) noexcept;

        /**
         * @brief Exchange contents with another string
         * @param other String to swap with
         * @note Efficient operation, no memory copying
         */
        void swap(RuntimeString& other) noexcept;

        //-----------------------------------------------------------------
        // Type Conversion
        //-----------------------------------------------------------------

        /**
         * @brief Convert to std::string_view
         * @return String view referencing this string's content
         * @note Returned view is valid only while this string exists and is not modified
         */
        operator std::string_view() const noexcept;

        /**
         * @brief Convert to std::string
         * @return New std::string containing copy of this string's content
         */
        operator std::string() const;

        /**
         * @brief Check if using heap storage mode
         * @return true if string data is stored on heap, false if using SSO
         * @note Primarily for debugging and optimization analysis
         */
        bool isUsingHeap() const noexcept;

        /**
         * @brief Release heap-allocated memory (if any)
         * @note For internal use only - string becomes invalid after this call
         */
        void Release() noexcept;

    private:
        //-----------------------------------------------------------------
        // Helper Methods
        //-----------------------------------------------------------------

        /**
         * @brief Memory allocation failure handling policy
         *
         * - Constructors: create empty string (SSO mode)
         * - Assignment operators: keep current content unchanged
         * - Append/Insert/Replace: keep current content unchanged
         * - PrepareBuffer: return nullptr
         * - EnsureCapacity: return false
         *
         * All failures are logged via runtime logging macros.
         */

        // Helper function to calculate growth capacity for string buffers
        [[nodiscard]] static std::size_t CalculateGrowthCapacity(
            const std::size_t currentCapacity, const std::size_t requiredCapacity) noexcept;

        // Allocation dispatch helpers.
        [[nodiscard]] void* DoAllocate(std::size_t size) noexcept;
        void DoFree(void* ptr, std::size_t size) noexcept;
        [[nodiscard]] void* DoRealloc(void* ptr, std::size_t oldSize, std::size_t newSize) noexcept;

        // Ensures the string has at least the specified capacity
        [[nodiscard]] bool EnsureCapacity(const std::size_t requiredCapacity, const bool preserveContent) noexcept;

        // Assign a numeric value, converting it to string
        template <typename NUMBER>
        inline void AssignNumber(const NUMBER n) noexcept;

        // Assign a floating-point value, converting it to string
        template <typename FLOAT>
        void AssignFloat(const FLOAT f) noexcept;

        // Append a numeric value, converting it to string
        template <typename NUMBER>
        void AppendNumber(const NUMBER n) noexcept;

        // Append a floating-point value, converting it to string
        template <typename FLOAT>
        void AppendFloat(const FLOAT f) noexcept;

        // Convert floating-point value directly to target buffer
        template <typename FLOAT>
        std::size_t ConvertFloatToBuffer(FLOAT f, char* buffer, std::size_t bufferSize) noexcept;

        // Assign a single-byte value
        template <typename ONE_BYTE_TYPE>
        void AssignOneByteValue(ONE_BYTE_TYPE c) noexcept;

        // Append a single-byte value
        template <typename ONE_BYTE_TYPE>
        void AppendOneByteValue(ONE_BYTE_TYPE c) noexcept;

        // Check if the given pointer range overlaps with current string's data
        [[nodiscard]] bool isSelfReference(const char* ptr, const std::size_t len = 0) const noexcept;

        // Converts a heap-allocated string to use SSO (non-self-reference)
        void RevertToSSONonSelfRef(const char* src, const std::size_t size) noexcept;

        // Converts a heap-allocated string to use SSO (self-reference)
        void RevertToSSOSelfRef(const char* src, const std::size_t size) noexcept;

        // Private helper function for path appending logic
        void AppendPathImpl(const char* ptr, std::size_t len) noexcept;

        // Atomic storage access methods for RuntimeString
        void InitializeEmptySSO() noexcept;
        void InitializeFromSSOStorage(const char* src, std::size_t size) noexcept;
        void InitializeFromHeapStorage(char* ptr, std::size_t capacity, std::size_t size) noexcept;

        char* getSSoPtr() noexcept;
        const char* getSSoPtr() const noexcept;

        char* getHeapPtr() noexcept;
        const char* getHeapPtr() const noexcept;

        void setHeapPtr(char* ptr) noexcept;

        void setHeapCapacity(std::size_t capacity) noexcept;
        std::size_t getHeapCapacity() const noexcept;

        void setSSOSize(std::size_t size) noexcept;
        std::size_t getSSOSize() const noexcept;

        void setHeapSize(std::size_t size) noexcept;
        std::size_t getHeapSize() const noexcept;

        void SwapSSOStorage(RuntimeString& other) noexcept;
        void SwapHeapStorage(RuntimeString& other) noexcept;

    protected:
#if defined(ENABLE_PERFORMANCE_STRING)
        // Performance optimization mode: Use fixed-size SSO buffer
        // In performance-critical scenarios, using a fixed 63-byte size avoids dynamic memory allocation,
        // providing better cache locality and faster string operations
        static constexpr std::size_t SSO_BUFFER_SIZE = 63; // Fixed 63 bytes, can store up to 62 characters (1 byte reserved for size and flags)
#else
        // Memory optimization mode: Automatically calculate optimal SSO buffer size based on platform
        // Calculation formula: pointer size + two size_t sizes - 1 byte (for flag bits)
        // This maximizes the use of union memory space and avoids memory waste
        static constexpr std::size_t SSO_BUFFER_SIZE = sizeof(char*) + 2 * sizeof(std::size_t) - 1;
#endif
        // Heap mode flag bit: 8th bit (0x80) used to distinguish between SSO mode and heap mode
        static constexpr std::uint8_t HEAP_MODE_FLAG = 0x80;
        // SSO size mask: lower 7 bits (0x7F) used to extract string length in SSO mode
        static constexpr std::uint8_t SIZE_MASK = 0x7F;
        // Maximum payload length that fits in SSO (excluding null terminator)
        static constexpr std::size_t SSO_MAX_LENGTH = SSO_BUFFER_SIZE - 1;

        // Capacity growth strategy constants
        static constexpr std::size_t MIN_GROWTH_CAPACITY = 16;      // minimal capacity
        static constexpr std::size_t SMALL_BUFFER_THRESHOLD = 4096; // 4KB threshold
        static constexpr std::size_t GROWTH_FACTOR_SMALL = 2;       // 2x for small buffers
        static constexpr std::size_t GROWTH_FACTOR_LARGE_NUM = 5;   // 1.25x = 5/4 for large buffers
        static constexpr std::size_t GROWTH_FACTOR_LARGE_DEN = 4;
        
        // Float/Double conversion buffer size
        static constexpr std::size_t FLOAT_CONVERSION_BUFFER_SIZE = 32; // Sufficient for any float/double representation

        // Storage union for SSO and heap modes - MUST remain private
        union
        {
            struct
            {
                char m_data[SSO_BUFFER_SIZE];
                unsigned char m_sizeAndFlags;
            } m_sso;

            struct
            {
                char* m_ptr;
                std::size_t m_capacity;
                std::size_t m_size;
            } m_heap;
        };
        
        // Compile-time verification of union layout assumptions
        static_assert(sizeof(decltype(m_sso)) == sizeof(decltype(m_heap)),
                      "SSO and heap structures must have identical size");
        // Note: Union members may have different alignof(), union uses max(alignof(members))
        static_assert(sizeof(decltype(m_sso)) >= sizeof(char*) + 2 * sizeof(std::size_t),
                      "SSO structure must be large enough to hold heap structure");
#ifdef RUNTIME_CORE_LITTLE_ENDIAN
        // Little-endian: m_sizeAndFlags is at the end, overlaps with high byte of m_heap.m_size
        static_assert(offsetof(decltype(m_sso), m_sizeAndFlags) == sizeof(decltype(m_sso)) - 1,
                      "m_sizeAndFlags must be at the last byte of SSO structure");
#else
        // Big-endian: m_sizeAndFlags is at the end, overlaps with low byte of m_heap.m_size
        static_assert(offsetof(decltype(m_sso), m_sizeAndFlags) == sizeof(decltype(m_sso)) - 1,
                      "m_sizeAndFlags must be at the last byte of SSO structure");
#endif
    };
} // namespace runtime

// Standard library specializations must remain in std namespace
namespace std
{
    template <>
    struct hash<runtime::RuntimeString>
    {
        std::size_t operator()(const runtime::RuntimeString& s) const noexcept;
    };
} // namespace std

// fmt support for runtime::RuntimeString
namespace fmt
{
    template <>
    struct formatter<runtime::RuntimeString> : formatter<std::string_view>
    {
        template <typename FormatContext>
        auto format(const runtime::RuntimeString& s, FormatContext& ctx) const
        {
            return formatter<std::string_view>::format(std::string_view(s.c_str(), s.Size()), ctx);
        }
    };
} // namespace fmt

// Stream operator moved to global namespace for ADL (Argument Dependent Lookup)
std::ostream& operator<<(std::ostream& os, const runtime::RuntimeString& runtimeStr);

#include "runtime_core/container/runtime_string.inl"
