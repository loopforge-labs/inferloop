// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <new>
#include <system_error>
#include <utility>

#include "runtime_core/log.h"
#include "runtime_core/project_assert.h"
#include "runtime_core/container/runtime_string_view.h"
#include "runtime_core/utils/string_utils.h"

inline char& runtime::RuntimeString::operator[](const std::size_t index) noexcept
{
    // STL-compliant operator[] - no bounds checking for performance
    // Undefined behavior if index >= size(), same as std::string
    RUNTIME_CORE_ASSERT_MSG(index < Size(), "operator[]: index out of range");
    char* const str = isUsingHeap() ? getHeapPtr() : getSSoPtr();
    return str[index];
}

// Access character at index (read-only, no bounds checking)
inline char runtime::RuntimeString::operator[](const std::size_t index) const noexcept
{
    // STL-compliant const operator[] - no bounds checking for performance
    // Undefined behavior if index >= size(), same as std::string
    RUNTIME_CORE_ASSERT_MSG(index < Size(), "operator[]: index out of range");
    const char* const str = isUsingHeap() ? getHeapPtr() : getSSoPtr();
    return str[index];
}

// Return pointer to string beginning (compatibility method)
inline char* runtime::RuntimeString::Begin() noexcept
{
    return isUsingHeap() ? getHeapPtr() : getSSoPtr();
}

// Initialize to empty SSO state
inline void runtime::RuntimeString::InitializeEmptySSO() noexcept
{
    m_sso.m_data[0] = '\0';
    setSSOSize(0);
}

// Initialize from SSO storage
inline void runtime::RuntimeString::InitializeFromSSOStorage(const char* src, const std::size_t size) noexcept
{
    std::memcpy(m_sso.m_data, src, size);
    m_sso.m_data[size] = '\0';
    setSSOSize(size);
}

// Initialize from heap storage
inline void runtime::RuntimeString::InitializeFromHeapStorage(char* ptr, const std::size_t capacity, const std::size_t size) noexcept
{
    m_heap.m_ptr = ptr;
    m_heap.m_capacity = capacity;
    setHeapSize(size);
}

// Get SSO buffer pointer
inline char* runtime::RuntimeString::getSSoPtr() noexcept
{
    return m_sso.m_data;
}

// Get const SSO buffer pointer
inline const char* runtime::RuntimeString::getSSoPtr() const noexcept
{
    return m_sso.m_data;
}

// Get heap buffer pointer
inline char* runtime::RuntimeString::getHeapPtr() noexcept
{
    return m_heap.m_ptr;
}

// Get const heap buffer pointer
inline const char* runtime::RuntimeString::getHeapPtr() const noexcept
{
    return m_heap.m_ptr;
}

// Set heap buffer pointer
inline void runtime::RuntimeString::setHeapPtr(char* ptr) noexcept
{
    m_heap.m_ptr = ptr;
}

// Set heap buffer capacity
inline void runtime::RuntimeString::setHeapCapacity(const std::size_t capacity) noexcept
{
    m_heap.m_capacity = capacity;
}

// Get heap buffer capacity
inline std::size_t runtime::RuntimeString::getHeapCapacity() const noexcept
{
    return m_heap.m_capacity;
}

// Set SSO mode string size
inline void runtime::RuntimeString::setSSOSize(const std::size_t size) noexcept
{
    RUNTIME_CORE_ASSERT_MSG(size + 1 <= SSO_BUFFER_SIZE, "String length cannot exceed SSO buffer capacity minus null terminator");
    m_sso.m_sizeAndFlags = static_cast<unsigned char>(size & SIZE_MASK);
}

// Get SSO mode string size
inline std::size_t runtime::RuntimeString::getSSOSize() const noexcept
{
    return m_sso.m_sizeAndFlags & SIZE_MASK;
}

// Set heap mode string size
inline void runtime::RuntimeString::setHeapSize(const std::size_t size) noexcept
{
#ifdef RUNTIME_CORE_LITTLE_ENDIAN
	constexpr std::size_t kTopBit = (std::size_t(1) << (sizeof(std::size_t) * 8 - 1));
	// kTopBit marks heap mode in the high bit; payload size must stay within [0, kTopBit-1]
	RUNTIME_CORE_ASSERT_MSG(size <= (kTopBit - 1), "setHeapSize: size exceeds maximum heap string length");
	m_heap.m_size = size | kTopBit;
	// Little-endian: kTopBit's high byte overlaps with m_sso.m_sizeAndFlags
	// Setting m_heap.m_size automatically sets HEAP_MODE_FLAG in m_sso.m_sizeAndFlags
#else
	// Ensure size doesn't overflow when shifted left by 8 bits
	RUNTIME_CORE_ASSERT_MSG(size <= (SIZE_MAX >> 8), "String size too large for big-endian heap storage");
	m_heap.m_size = (size << 8) | HEAP_MODE_FLAG;
	// Big-endian: HEAP_MODE_FLAG is in the low byte of m_heap.m_size
	// which overlaps with m_sso.m_sizeAndFlags - no additional operation needed
#endif
}

// Get heap mode string size
inline std::size_t runtime::RuntimeString::getHeapSize() const noexcept
{
#ifdef RUNTIME_CORE_LITTLE_ENDIAN
    constexpr std::size_t kTopBit = (std::size_t(1) << (sizeof(std::size_t) * 8 - 1));
    constexpr std::size_t kLowBitsMask = (kTopBit - 1);
    return m_heap.m_size & kLowBitsMask;
#else
    return m_heap.m_size >> 8;
#endif
}

// Check if using heap storage
inline bool runtime::RuntimeString::isUsingHeap() const noexcept
{
    return (m_sso.m_sizeAndFlags & HEAP_MODE_FLAG) != 0;
}

// Append path component with proper separator
inline void runtime::RuntimeString::AppendPath(const runtime::RuntimeString& str) noexcept
{
    AppendPathImpl(str.c_str(), str.Size());
}

// Append C-string path component with proper separator
inline void runtime::RuntimeString::AppendPath(const char* psz) noexcept
{
    // Handle nullptr safely by treating as empty input
    const std::size_t len = psz ? std::strlen(psz) : 0;
    AppendPathImpl(psz, len);
}

// Return string length (STL compatibility)
inline std::size_t runtime::RuntimeString::size() const noexcept
{
    return Size();
}

// Return string length (STL compatibility)
inline std::size_t runtime::RuntimeString::length() const noexcept
{
    return Size();
}

// Get current string size
inline std::size_t runtime::RuntimeString::Size() const noexcept
{
    return isUsingHeap() ? getHeapSize() : getSSOSize();
}

// Return current buffer capacity
inline std::size_t runtime::RuntimeString::Capacity() const noexcept
{
    return isUsingHeap() ? getHeapCapacity() - 1 : SSO_BUFFER_SIZE - 1;
}

// Return null-terminated C-string (read-only)
inline const char* runtime::RuntimeString::c_str() const noexcept
{
    return isUsingHeap() ? getHeapPtr() : getSSoPtr();
}

// Return mutable character array pointer
inline char* runtime::RuntimeString::data() noexcept
{
    return isUsingHeap() ? getHeapPtr() : getSSoPtr();
}

// Return read-only character array pointer
inline const char* runtime::RuntimeString::data() const noexcept
{
    return c_str();
}

// Return mutable character array pointer
inline char* runtime::RuntimeString::Data() noexcept
{
    return data();
}

// Return read-only character array pointer
inline const char* runtime::RuntimeString::Data() const noexcept
{
    return data();
}

// Reserve storage capacity for the string
inline void runtime::RuntimeString::reserve(const std::size_t size) noexcept
{
    // Early overflow guard for size + 1
    if (RUNTIME_CORE_UNLIKELY(size > SIZE_MAX - 1))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("reserve: requested size too large: {}", size);
        return;
    }

    // Calculate the required capacity (include null terminator)
    const std::size_t requiredCapacity = size + 1;

    // Use the unified capacity ensuring function with content preservation
    (void)EnsureCapacity(requiredCapacity, true); // true = preserve existing content; ignore result intentionally
}

// Greater-than-or-equal comparison operator
inline bool runtime::RuntimeString::operator>=(const runtime::RuntimeString& str) const noexcept
{
    return compare(str) >= 0;
}

// Less-than-or-equal comparison operator
inline bool runtime::RuntimeString::operator<=(const runtime::RuntimeString& str) const noexcept
{
    return compare(str) <= 0;
}

// Greater than comparison operator
inline bool runtime::RuntimeString::operator>(const runtime::RuntimeString& str) const noexcept
{
    return compare(str) > 0;
}

// Less than comparison operator
inline bool runtime::RuntimeString::operator<(const runtime::RuntimeString& str) const noexcept
{
    return compare(str) < 0;
}

// Greater than comparison with C-string
inline bool runtime::RuntimeString::operator>(const char* psz) const noexcept
{
    return compare(psz) > 0;
}

// Less than comparison with C-string
inline bool runtime::RuntimeString::operator<(const char* psz) const noexcept
{
    return compare(psz) < 0;
}

// Inequality comparison operator
inline bool runtime::RuntimeString::operator!=(const runtime::RuntimeString& str) const noexcept
{
    return !(*this == str);
}

inline void runtime::RuntimeString::assign(const char* src) noexcept
{
    Assign(src);
}

inline void runtime::RuntimeString::assign(const char* src, const std::size_t len) noexcept
{
    Assign(src, len);
}

// Float assignment operator
inline runtime::RuntimeString& runtime::RuntimeString::operator=(const float f) noexcept
{
    AssignFloat(f);

    return *this;
}

// Double assignment operator
inline runtime::RuntimeString& runtime::RuntimeString::operator=(const double f) noexcept
{
    AssignFloat(f);

    return *this;
}

// Float append operator
inline runtime::RuntimeString& runtime::RuntimeString::operator+=(const float f) noexcept
{
    AppendFloat(f);

    return *this;
}

// Double append operator
inline runtime::RuntimeString& runtime::RuntimeString::operator+=(const double f) noexcept
{
    AppendFloat(f);

    return *this;
}

// String append operator
inline runtime::RuntimeString& runtime::RuntimeString::operator+=(const runtime::RuntimeString& str) noexcept
{
    Append(str.c_str(), str.Size());

    return *this;
}

// Standard string-style character append
inline void runtime::RuntimeString::push_back(const char c) noexcept
{
    operator+=(c);
}

// Append null-terminated C-string
inline void runtime::RuntimeString::Append(const char* src) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(!src))
    {
        return;
    }

    Append(src, std::strlen(src));
}

// Return iterator to string beginning
inline runtime::RuntimeString::iterator runtime::RuntimeString::begin() noexcept
{
    return isUsingHeap() ? getHeapPtr() : getSSoPtr();
}

// Return const iterator to string beginning
inline runtime::RuntimeString::const_iterator runtime::RuntimeString::begin() const noexcept
{
    return isUsingHeap() ? getHeapPtr() : getSSoPtr();
}

// Find first occurrence of string
inline std::size_t runtime::RuntimeString::Find(const runtime::RuntimeString& str) const noexcept
{
    const std::size_t needleLen = str.Size();
    if (needleLen == 0)
    {
        return 0;
    }

    const std::size_t hayLen = Size();
    if (needleLen > hayLen)
    {
        return npos;
    }

    const char* const hay = isUsingHeap() ? getHeapPtr() : getSSoPtr();
    const char* const needle = str.isUsingHeap() ? str.getHeapPtr() : str.getSSoPtr();
    const char* const result = std::search(hay, hay + hayLen, needle, needle + needleLen);
    return (result == hay + hayLen) ? npos : static_cast<std::size_t>(result - hay);
}

// Check if string is empty
inline bool runtime::RuntimeString::isEmpty() const noexcept
{
    return Size() == 0;
}

inline bool runtime::RuntimeString::empty() const noexcept
{
    return isEmpty();
}

inline bool runtime::RuntimeString::isNotEmpty() const noexcept
{
    return !isEmpty();
}

// Remove whitespace from both ends
inline void runtime::RuntimeString::Trim() noexcept
{
    TrimLeft();
    TrimRight();
}

// Standard string-style clear method
inline void runtime::RuntimeString::clear() noexcept
{
    Clear();
}

// Format string using format-style ("{}") pattern and arguments
template <typename... Args>
void runtime::RuntimeString::Format(const char* format, Args&&... args) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(!format))
    {
        Clear();
        return;
    }

    try
    {
        const std::size_t needed = fmt::formatted_size(fmt::runtime(format), std::forward<Args>(args)...);
        runtime::RuntimeString formatted;
        char* const buf = formatted.PrepareBuffer(needed);
        if (RUNTIME_CORE_LIKELY(buf))
        {
            [[maybe_unused]] auto res = fmt::format_to_n(buf, needed, fmt::runtime(format), std::forward<Args>(args)...);
            formatted.CommitSize(needed);
            *this = std::move(formatted);
        }
        else
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Format: buffer allocation failed (needed={})", needed);
            return;
        }
    }
    catch (const fmt::format_error& e)
    {
        Clear();
        RUNTIME_CORE_RUN_ERROR_LOG("Format: format error: {}", e.what());
        Append("[FORMAT ERROR: ");
        Append(e.what());
        Append("]");
    }
    catch (const std::bad_alloc&)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Format: memory allocation failed");
        return;
    }
    catch (...)
    {
        Clear();
        RUNTIME_CORE_RUN_ERROR_LOG("Format: unknown exception");
        Append("[FORMAT ERROR: UNKNOWN]");
    }
}

// Numeric/boolean assignment operator
template <typename T, typename>
runtime::RuntimeString& runtime::RuntimeString::operator=(const T value) noexcept
{
    if constexpr (std::is_same_v<T, bool>)
    {
        constexpr std::size_t TRUE_LEN = sizeof("true") - 1;
        constexpr std::size_t FALSE_LEN = sizeof("false") - 1;
        Assign(value ? "true" : "false", value ? TRUE_LEN : FALSE_LEN);
    }
    else if constexpr (std::is_same_v<T, char>)
    {
        AssignOneByteValue(value);
    }
    else if constexpr (std::is_integral_v<T>)
    {
        AssignNumber(value);
    }

    return *this;
}

// Numeric/boolean append operator
template <typename T, typename>
runtime::RuntimeString& runtime::RuntimeString::operator+=(const T value) noexcept
{
    if constexpr (std::is_same_v<T, bool>)
    {
        constexpr std::size_t TRUE_LEN = sizeof("true") - 1;
        constexpr std::size_t FALSE_LEN = sizeof("false") - 1;
        Append(value ? "true" : "false", value ? TRUE_LEN : FALSE_LEN);
    }
    else if constexpr (std::is_same_v<T, char>)
    {
        AppendOneByteValue(value);
    }
    else if constexpr (std::is_integral_v<T>)
    {
        AppendNumber(value);
    }

    return *this;
}

template <typename NUMBER>
void runtime::RuntimeString::AssignNumber(NUMBER n) noexcept
{
    static_assert(std::is_integral_v<NUMBER>, "AssignNumber only supports integral types");

    const bool usingHeap = isUsingHeap();
    char* const curBuf = usingHeap ? getHeapPtr() : getSSoPtr();
    const std::size_t curCap = usingHeap ? getHeapCapacity() : SSO_BUFFER_SIZE;

    auto [ptr, ec] = std::to_chars(curBuf, curBuf + curCap, n);
    if (RUNTIME_CORE_LIKELY(ec == std::errc()))
    {
        const std::size_t actualSize = static_cast<std::size_t>(ptr - curBuf);
        [[maybe_unused]] const std::size_t expectedLen = getNumLength(n);
        RUNTIME_CORE_ASSERT(actualSize == expectedLen);
        curBuf[actualSize] = '\0';
        if (usingHeap)
            setHeapSize(actualSize);
        else
            setSSOSize(actualSize);
        return;
    }

    RUNTIME_CORE_RUN_ERROR_LOG("AssignNumber: unexpected to_chars failure for value {}: {}",
                               static_cast<long long>(n),
                               std::make_error_code(ec).message().c_str());
    Clear();
}

template <typename FLOAT>
std::size_t runtime::RuntimeString::ConvertFloatToBuffer(FLOAT f, char* buffer, std::size_t bufferSize) noexcept
{
    if (RUNTIME_CORE_UNLIKELY(std::isnan(f)))
    {
        if (bufferSize < 4)
            return 0;
        std::memcpy(buffer, "nan", 3);
        buffer[3] = '\0';
        return 3;
    }

    if (RUNTIME_CORE_UNLIKELY(std::isinf(f)))
    {
        if (f < 0)
        {
            if (bufferSize < 5)
                return 0;
            std::memcpy(buffer, "-inf", 4);
            buffer[4] = '\0';
            return 4;
        }
        if (bufferSize < 4)
            return 0;
        std::memcpy(buffer, "inf", 3);
        buffer[3] = '\0';
        return 3;
    }

    if (RUNTIME_CORE_UNLIKELY(bufferSize < 2))
    {
        return 0;
    }

#if defined(HAVE_CHARCONV_FLOAT)
    auto [ptr, ec] = std::to_chars(buffer, buffer + bufferSize - 1, f);
    if (RUNTIME_CORE_LIKELY(ec == std::errc()))
    {
        const std::size_t length = static_cast<std::size_t>(ptr - buffer);
        buffer[length] = '\0';
        return length;
    }
#endif
    int result;
    if constexpr (std::is_same_v<FLOAT, float>)
    {
        result = std::snprintf(buffer, bufferSize, "%g", static_cast<double>(f));
    }
    else
    {
        result = std::snprintf(buffer, bufferSize, "%g", f);
    }
    if (result < 0 || static_cast<std::size_t>(result) >= bufferSize)
    {
        return 0;
    }
    return static_cast<std::size_t>(result);
}

template <typename FLOAT>
void runtime::RuntimeString::AssignFloat(const FLOAT f) noexcept
{
    const bool usingHeap = isUsingHeap();
    char* const curBuf = usingHeap ? getHeapPtr() : getSSoPtr();
    const std::size_t curCap = usingHeap ? getHeapCapacity() : SSO_BUFFER_SIZE;

    const std::size_t actualSize = ConvertFloatToBuffer(f, curBuf, curCap);
    if (actualSize > 0 && actualSize < curCap)
    {
        if (usingHeap)
            setHeapSize(actualSize);
        else
            setSSOSize(actualSize);
        return;
    }

    RUNTIME_CORE_RUN_ERROR_LOG("AssignFloat: unexpected conversion failure");
    Clear();
}

template <typename FLOAT>
void runtime::RuntimeString::AppendFloat(const FLOAT f) noexcept
{
    const bool usingHeap = isUsingHeap();
    const std::size_t currentSize = usingHeap ? getHeapSize() : getSSOSize();
    const std::size_t currentCapacity = usingHeap ? getHeapCapacity() : SSO_BUFFER_SIZE;
    const std::size_t availableSpace = usingHeap ? (currentCapacity - currentSize) : (currentCapacity - currentSize - 1);

    char* buffer = usingHeap ? getHeapPtr() : getSSoPtr();
    char* appendPos = buffer + currentSize;
    const std::size_t bufferSizeForConversion = usingHeap ? availableSpace : (availableSpace + 1);
    const std::size_t addedSize = ConvertFloatToBuffer(f, appendPos, bufferSizeForConversion);

    if (addedSize > 0)
    {
        const std::size_t newSize = currentSize + addedSize;
        if (usingHeap)
        {
            setHeapSize(newSize);
        }
        else
        {
            setSSOSize(newSize);
        }
        return;
    }

    char tempBuffer[FLOAT_CONVERSION_BUFFER_SIZE];
    const std::size_t actualFloatSize = ConvertFloatToBuffer(f, tempBuffer, FLOAT_CONVERSION_BUFFER_SIZE);
    if (RUNTIME_CORE_UNLIKELY(actualFloatSize == 0))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("AppendFloat: unexpected conversion failure");
        return;
    }

    const std::size_t requiredCapacity = currentSize + actualFloatSize + 1;
    if (!EnsureCapacity(requiredCapacity, true))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("AppendFloat: failed to ensure capacity for size={}", requiredCapacity);
        return;
    }

    buffer = isUsingHeap() ? getHeapPtr() : getSSoPtr();
    appendPos = buffer + currentSize;
    std::memcpy(appendPos, tempBuffer, actualFloatSize);
    appendPos[actualFloatSize] = '\0';

    const std::size_t newSize = currentSize + actualFloatSize;
    if (isUsingHeap())
    {
        setHeapSize(newSize);
    }
    else
    {
        setSSOSize(newSize);
    }
}

template <typename NUMBER>
void runtime::RuntimeString::AppendNumber(const NUMBER n) noexcept
{
    static_assert(std::is_integral_v<NUMBER>, "AppendNumber only supports integral types");

    const std::size_t currentSize = isUsingHeap() ? getHeapSize() : getSSOSize();
    const std::size_t numLength = getNumLength(n);
    const std::size_t requiredCapacity = currentSize + numLength + 1;
    const bool usingHeap = isUsingHeap();
    const std::size_t currentCapacity = usingHeap ? getHeapCapacity() : SSO_BUFFER_SIZE;

    if (requiredCapacity <= currentCapacity)
    {
        char* dest = (isUsingHeap() ? getHeapPtr() : getSSoPtr()) + currentSize;
        const std::size_t remainingCapacity = currentCapacity - currentSize;
        auto [ptr, ec] = std::to_chars(dest, dest + remainingCapacity, n);

        if (RUNTIME_CORE_LIKELY(ec == std::errc()))
        {
            const std::size_t addedSize = static_cast<std::size_t>(ptr - dest);
            RUNTIME_CORE_ASSERT(addedSize <= numLength);
            dest[addedSize] = '\0';
            if (isUsingHeap())
            {
                setHeapSize(currentSize + addedSize);
            }
            else
            {
                setSSOSize(currentSize + addedSize);
            }
            return;
        }

        RUNTIME_CORE_RUN_ERROR_LOG("AppendNumber: unexpected in-place conversion failure for value {}: {}",
                                   static_cast<long long>(n),
                                   std::make_error_code(ec).message().c_str());
        return;
    }

    const std::size_t newCapacity = CalculateGrowthCapacity(currentCapacity, requiredCapacity);
    char* newBuffer = static_cast<char*>(DoAllocate(newCapacity));
    if (RUNTIME_CORE_UNLIKELY(!newBuffer))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Memory allocation failed in AppendNumber: requested {} bytes for value {}",
                                   newCapacity, static_cast<long long>(n));
        return;
    }

    if (currentSize > 0)
    {
        const char* const currentStr = isUsingHeap() ? getHeapPtr() : getSSoPtr();
        std::memcpy(newBuffer, currentStr, currentSize);
    }

    char* dest = newBuffer + currentSize;
    const std::size_t remainingCapacity = newCapacity - currentSize;
    auto [ptr, ec] = std::to_chars(dest, dest + remainingCapacity, n);

    if (RUNTIME_CORE_UNLIKELY(ec != std::errc()))
    {
        DoFree(newBuffer, newCapacity);
        RUNTIME_CORE_RUN_ERROR_LOG("Number conversion failed in AppendNumber for value {}: {}",
                                   static_cast<long long>(n),
                                   std::make_error_code(ec).message().c_str());
        return;
    }

    const std::size_t addedSize = static_cast<std::size_t>(ptr - dest);
    const std::size_t newSize = currentSize + addedSize;
    dest[addedSize] = '\0';

    if (usingHeap)
    {
        DoFree(getHeapPtr(), getHeapCapacity());
    }

    InitializeFromHeapStorage(newBuffer, newCapacity, newSize);
}

template <typename ONE_BYTE_TYPE>
void runtime::RuntimeString::AssignOneByteValue(const ONE_BYTE_TYPE c) noexcept
{
    Release();

    char* const ssoPtr = getSSoPtr();
    ssoPtr[0] = static_cast<char>(c);
    ssoPtr[1] = '\0';
    setSSOSize(1);
}

template <typename ONE_BYTE_TYPE>
void runtime::RuntimeString::AppendOneByteValue(const ONE_BYTE_TYPE c) noexcept
{
    static_assert(sizeof(ONE_BYTE_TYPE) == 1, "ONE_BYTE_TYPE must be a one-byte type");

    const bool usingHeap = isUsingHeap();
    const std::size_t currentSize = usingHeap ? getHeapSize() : getSSOSize();
    const std::size_t newSize = currentSize + 1;
    const std::size_t requiredCapacity = newSize + 1;
    const std::size_t currentCapacity = usingHeap ? getHeapCapacity() : SSO_BUFFER_SIZE;

    if (requiredCapacity <= currentCapacity)
    {
        char* dest = usingHeap ? getHeapPtr() : getSSoPtr();
        dest[currentSize] = static_cast<char>(c);
        dest[newSize] = '\0';
        if (usingHeap)
        {
            setHeapSize(newSize);
        }
        else
        {
            setSSOSize(newSize);
        }
        return;
    }

    std::size_t newCapacity = CalculateGrowthCapacity(currentCapacity, requiredCapacity);
    char* newBuffer = static_cast<char*>(DoAllocate(newCapacity));
    if (RUNTIME_CORE_UNLIKELY(!newBuffer))
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Memory allocation failed in AppendOneByteValue: requested {} bytes for character {}",
                                   newCapacity, static_cast<unsigned char>(c));
        return;
    }

    if (currentSize > 0)
    {
        const char* const currentStr = usingHeap ? getHeapPtr() : getSSoPtr();
        std::memcpy(newBuffer, currentStr, currentSize);
    }

    newBuffer[currentSize] = static_cast<char>(c);
    newBuffer[newSize] = '\0';
    if (usingHeap)
    {
        DoFree(getHeapPtr(), getHeapCapacity());
    }

    InitializeFromHeapStorage(newBuffer, newCapacity, newSize);
}
