#pragma once

#include <utility>

namespace yanlv {
namespace utils {

/// Lightweight move-only RAII wrapper for C handles and opaque pointers.
template <typename HandleT, typename DeleterFn, HandleT NullVal = nullptr>
class UniqueHandle {
public:
    UniqueHandle() = default;
    explicit UniqueHandle(HandleT handle) noexcept : m_handle(handle) {}
    ~UniqueHandle() { reset(); }

    UniqueHandle(const UniqueHandle&) = delete;
    UniqueHandle& operator=(const UniqueHandle&) = delete;

    UniqueHandle(UniqueHandle&& other) noexcept : m_handle(other.release()) {}
    UniqueHandle& operator=(UniqueHandle&& other) noexcept {
        if (this != &other) {
            reset(other.release());
        }
        return *this;
    }

    HandleT get() const noexcept { return m_handle; }
    explicit operator bool() const noexcept { return m_handle != NullVal; }

    HandleT release() noexcept {
        HandleT tmp = m_handle;
        m_handle = NullVal;
        return tmp;
    }

    void reset(HandleT newHandle = NullVal) noexcept {
        if (m_handle != NullVal && m_handle != newHandle) {
            DeleterFn{}(m_handle);
        }
        m_handle = newHandle;
    }

    HandleT* outPtr() noexcept {
        reset();
        return &m_handle;
    }

private:
    HandleT m_handle = NullVal;
};

} // namespace utils
} // namespace yanlv
