#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "src/utils/raii.h"

namespace yanlv {
namespace win_utils {

template <typename GdiHandleT>
struct GdiObjectDeleter {
    void operator()(GdiHandleT obj) const noexcept {
        if (obj) DeleteObject(obj);
    }
};

using GdiFontPtr = utils::UniqueHandle<HFONT, GdiObjectDeleter<HFONT>>;
using GdiBrushPtr = utils::UniqueHandle<HBRUSH, GdiObjectDeleter<HBRUSH>>;
using GdiPenPtr = utils::UniqueHandle<HPEN, GdiObjectDeleter<HPEN>>;
using GdiBitmapPtr = utils::UniqueHandle<HBITMAP, GdiObjectDeleter<HBITMAP>>;

struct DcDeleter {
    void operator()(HDC hdc) const noexcept {
        if (hdc) DeleteDC(hdc);
    }
};
using MemoryDcPtr = utils::UniqueHandle<HDC, DcDeleter>;

/// Minimal COM smart pointer compatible with both MSVC and MinGW-w64 without ATL/WRL.
template <typename T>
class ComPtr {
public:
    ComPtr() = default;
    ~ComPtr() { Reset(); }

    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;

    ComPtr(ComPtr&& other) noexcept : m_ptr(other.Detach()) {}
    ComPtr& operator=(ComPtr&& other) noexcept {
        if (this != &other) {
            Reset();
            m_ptr = other.Detach();
        }
        return *this;
    }

    T* Get() const noexcept { return m_ptr; }
    T* operator->() const noexcept { return m_ptr; }
    explicit operator bool() const noexcept { return m_ptr != nullptr; }

    T** GetAddressOf() noexcept {
        Reset();
        return &m_ptr;
    }

    T* Detach() noexcept {
        T* tmp = m_ptr;
        m_ptr = nullptr;
        return tmp;
    }

    void Reset(T* ptr = nullptr) noexcept {
        if (m_ptr) {
            m_ptr->Release();
        }
        m_ptr = ptr;
    }

private:
    T* m_ptr = nullptr;
};

} // namespace win_utils
} // namespace yanlv
