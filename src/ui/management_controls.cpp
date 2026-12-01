#include "src/ui/management_window.h"
#include "src/ui/management_internal.h"
#include "src/utils/platform_utils.h"
#include "src/utils/win_raii.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <iomanip>
#include <sstream>

namespace yanlv {
namespace management_detail {

namespace {
WNDPROC s_oldEditProc = nullptr;

LRESULT CALLBACK CueEditProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (uMsg == WM_PAINT) {
        LRESULT res = CallWindowProcW(s_oldEditProc, hWnd, uMsg, wParam, lParam);
        int len = GetWindowTextLengthW(hWnd);
        if (len == 0 && GetFocus() != hWnd) {
            HDC hdc = GetDC(hWnd);
            RECT rc;
            GetClientRect(hWnd, &rc);
            rc.left += 8;
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, RGB(148, 163, 184));
            auto& mw = ManagementWindow::Instance();
            SelectObject(hdc, mw.GetFont());
            DrawTextW(hdc, L"输入新类别名称", -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            ReleaseDC(hWnd, hdc);
        }
        return res;
    } else if (uMsg == WM_SETFOCUS || uMsg == WM_KILLFOCUS) {
        InvalidateRect(hWnd, nullptr, TRUE);
    }
    return CallWindowProcW(s_oldEditProc, hWnd, uMsg, wParam, lParam);
}
} // namespace

void InstallCueEditSubclass(HWND hEdit) {
    s_oldEditProc = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(hEdit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(CueEditProc)));
}

std::wstring FormatDuration(int64_t seconds) {
    int64_t hrs = seconds / 3600;
    int64_t mins = (seconds % 3600) / 60;
    int64_t secs = seconds % 60;

    std::wstringstream ss;
    if (hrs > 0) {
        ss << hrs << L"小时 " << mins << L"分 " << secs << L"秒";
    } else if (mins > 0) {
        ss << mins << L"分 " << secs << L"秒";
    } else {
        ss << secs << L"秒";
    }
    return ss.str();
}

std::wstring FormatTimestamp(int64_t timestamp) {
    std::time_t t = static_cast<std::time_t>(timestamp);
    std::tm tm{};
    utils::LocalTimeSafe(t, tm);

    std::wstringstream ss;
    ss << std::put_time(&tm, L"%Y-%m-%d %H:%M");
    return ss.str();
}

COLORREF ParseHexColor(const std::string& hex) {
    unsigned int r = 15, g = 23, b = 42;
    utils::ParseHexRgb(hex, r, g, b);
    return RGB(r, g, b);
}

LRESULT CALLBACK SegmentedControlProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);

        win_utils::MemoryDcPtr memDC(CreateCompatibleDC(hdc));
        win_utils::GdiBitmapPtr hBmp(CreateCompatibleBitmap(hdc, rc.right, rc.bottom));
        HGDIOBJ oldBmp = SelectObject(memDC.get(), hBmp.get());

        HBRUSH hCardWhite = reinterpret_cast<HBRUSH>(GetStockObject(WHITE_BRUSH));
        FillRect(memDC.get(), &rc, hCardWhite);

        win_utils::GdiBrushPtr hBg(CreateSolidBrush(RGB(241, 245, 249)));
        win_utils::GdiPenPtr hPenBg(CreatePen(PS_SOLID, 1, RGB(241, 245, 249)));
        HGDIOBJ oldBr = SelectObject(memDC.get(), hBg.get());
        HGDIOBJ oldPen = SelectObject(memDC.get(), hPenBg.get());
        RoundRect(memDC.get(), rc.left, rc.top, rc.right, rc.bottom, 8, 8);

        LONG_PTR sel = GetWindowLongPtrW(hWnd, GWLP_USERDATA);
        int w = rc.right - rc.left;
        int itemW = (w - 6) / 2;

        RECT rcSel = (sel == 0)
            ? RECT{ 3, 3, 3 + itemW, rc.bottom - 3 }
            : RECT{ 3 + itemW, 3, rc.right - 3, rc.bottom - 3 };

        win_utils::GdiBrushPtr hWhite(CreateSolidBrush(RGB(255, 255, 255)));
        win_utils::GdiPenPtr hBorder(CreatePen(PS_SOLID, 1, RGB(226, 232, 240)));
        SelectObject(memDC.get(), hWhite.get());
        SelectObject(memDC.get(), hBorder.get());
        RoundRect(memDC.get(), rcSel.left, rcSel.top, rcSel.right, rcSel.bottom, 6, 6);

        SelectObject(memDC.get(), oldBr);
        SelectObject(memDC.get(), oldPen);

        wchar_t buf[128] = { 0 };
        GetWindowTextW(hWnd, buf, 128);
        std::wstring text(buf);
        std::wstring text1 = text, text2 = text;
        size_t pipePos = text.find(L'|');
        if (pipePos != std::wstring::npos) {
            text1 = text.substr(0, pipePos);
            text2 = text.substr(pipePos + 1);
        }

        auto& mw = ManagementWindow::Instance();
        SetBkMode(memDC.get(), TRANSPARENT);

        RECT rc1 = { 3, 3, 3 + itemW, rc.bottom - 3 };
        SelectObject(memDC.get(), (sel == 0) ? mw.GetFontBold() : mw.GetFont());
        SetTextColor(memDC.get(), (sel == 0) ? RGB(65, 100, 222) : RGB(100, 116, 139));
        DrawTextW(memDC.get(), text1.c_str(), -1, &rc1, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        RECT rc2 = { 3 + itemW, 3, rc.right - 3, rc.bottom - 3 };
        SelectObject(memDC.get(), (sel == 1) ? mw.GetFontBold() : mw.GetFont());
        SetTextColor(memDC.get(), (sel == 1) ? RGB(65, 100, 222) : RGB(100, 116, 139));
        DrawTextW(memDC.get(), text2.c_str(), -1, &rc2, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        BitBlt(hdc, 0, 0, rc.right, rc.bottom, memDC.get(), 0, 0, SRCCOPY);
        SelectObject(memDC.get(), oldBmp);

        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        RECT rc;
        GetClientRect(hWnd, &rc);
        int x = LOWORD(lParam);
        int mid = (rc.right - rc.left) / 2;
        LONG_PTR oldSel = GetWindowLongPtrW(hWnd, GWLP_USERDATA);
        LONG_PTR newSel = (x < mid) ? 0 : 1;
        if (newSel != oldSel) {
            SetWindowLongPtrW(hWnd, GWLP_USERDATA, newSel);
            InvalidateRect(hWnd, nullptr, FALSE);
            SendMessageW(GetParent(hWnd), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(hWnd), BN_CLICKED), reinterpret_cast<LPARAM>(hWnd));
        }
        return 0;
    }
    case WM_SETCURSOR:
        SetCursor(LoadCursor(nullptr, IDC_HAND));
        return TRUE;
    case BM_GETCHECK:
        return GetWindowLongPtrW(hWnd, GWLP_USERDATA);
    case BM_SETCHECK:
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, wParam);
        InvalidateRect(hWnd, nullptr, FALSE);
        return 0;
    }
    return DefWindowProcW(hWnd, uMsg, wParam, lParam);
}

LRESULT CALLBACK SliderProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);

        win_utils::MemoryDcPtr memDC(CreateCompatibleDC(hdc));
        win_utils::GdiBitmapPtr hBmp(CreateCompatibleBitmap(hdc, rc.right, rc.bottom));
        HGDIOBJ oldBmp = SelectObject(memDC.get(), hBmp.get());

        FillRect(memDC.get(), &rc, reinterpret_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));

        int pos = (std::clamp)(static_cast<int>(GetWindowLongPtrW(hWnd, GWLP_USERDATA)), 0, 100);
        int cy = (rc.bottom - rc.top) / 2;
        int trackStartX = 8;
        int trackEndX = rc.right - 8;
        int trackW = trackEndX - trackStartX;
        int knobX = trackStartX + (trackW * pos) / 100;

        win_utils::GdiBrushPtr hGray(CreateSolidBrush(RGB(226, 232, 240)));
        win_utils::GdiPenPtr hPenGray(CreatePen(PS_SOLID, 1, RGB(226, 232, 240)));
        HGDIOBJ oldBr = SelectObject(memDC.get(), hGray.get());
        HGDIOBJ oldPen = SelectObject(memDC.get(), hPenGray.get());
        RoundRect(memDC.get(), trackStartX, cy - 3, trackEndX, cy + 3, 4, 4);

        win_utils::GdiBrushPtr hBlue(CreateSolidBrush(RGB(65, 100, 222)));
        win_utils::GdiPenPtr hPenBlue(CreatePen(PS_SOLID, 1, RGB(65, 100, 222)));
        SelectObject(memDC.get(), hBlue.get());
        SelectObject(memDC.get(), hPenBlue.get());
        if (knobX > trackStartX) {
            RoundRect(memDC.get(), trackStartX, cy - 3, knobX, cy + 3, 4, 4);
        }
        Ellipse(memDC.get(), knobX - 7, cy - 7, knobX + 7, cy + 7);

        SelectObject(memDC.get(), oldBr);
        SelectObject(memDC.get(), oldPen);

        BitBlt(hdc, 0, 0, rc.right, rc.bottom, memDC.get(), 0, 0, SRCCOPY);
        SelectObject(memDC.get(), oldBmp);

        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN:
    case WM_MOUSEMOVE: {
        if (uMsg == WM_LBUTTONDOWN) SetCapture(hWnd);
        if (uMsg == WM_LBUTTONDOWN || GetCapture() == hWnd) {
            RECT rc;
            GetClientRect(hWnd, &rc);
            int x = static_cast<short>(LOWORD(lParam));
            int trackStartX = 8;
            int trackEndX = rc.right - 8;
            int trackW = trackEndX - trackStartX;
            int newPos = (std::clamp)((x - trackStartX) * 100 / (trackW > 0 ? trackW : 1), 0, 100);
            SetWindowLongPtrW(hWnd, GWLP_USERDATA, newPos);
            InvalidateRect(hWnd, nullptr, FALSE);
            SendMessageW(GetParent(hWnd), WM_HSCROLL, MAKEWPARAM(newPos, 0), reinterpret_cast<LPARAM>(hWnd));
        }
        return 0;
    }
    case WM_LBUTTONUP:
        if (GetCapture() == hWnd) ReleaseCapture();
        return 0;
    case WM_SETCURSOR:
        SetCursor(LoadCursor(nullptr, IDC_HAND));
        return TRUE;
    case TBM_GETPOS:
        return GetWindowLongPtrW(hWnd, GWLP_USERDATA);
    case TBM_SETPOS:
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, lParam);
        InvalidateRect(hWnd, nullptr, FALSE);
        return 0;
    }
    return DefWindowProcW(hWnd, uMsg, wParam, lParam);
}

LRESULT CALLBACK ToggleSwitchProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);

        win_utils::MemoryDcPtr memDC(CreateCompatibleDC(hdc));
        win_utils::GdiBitmapPtr hBmp(CreateCompatibleBitmap(hdc, rc.right, rc.bottom));
        HGDIOBJ oldBmp = SelectObject(memDC.get(), hBmp.get());

        FillRect(memDC.get(), &rc, reinterpret_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));

        LONG_PTR chk = GetWindowLongPtrW(hWnd, GWLP_USERDATA);
        COLORREF pillCol = chk ? RGB(65, 100, 222) : RGB(203, 213, 225);

        win_utils::GdiBrushPtr hPillBr(CreateSolidBrush(pillCol));
        win_utils::GdiPenPtr hPillPen(CreatePen(PS_SOLID, 1, pillCol));
        HGDIOBJ oldBr = SelectObject(memDC.get(), hPillBr.get());
        HGDIOBJ oldPen = SelectObject(memDC.get(), hPillPen.get());
        RoundRect(memDC.get(), 0, 0, rc.right, rc.bottom, rc.bottom, rc.bottom);

        int knobSize = rc.bottom - 4;
        int knobX = chk ? (rc.right - 2 - knobSize) : 2;
        win_utils::GdiBrushPtr hKnobBr(CreateSolidBrush(RGB(255, 255, 255)));
        win_utils::GdiPenPtr hKnobPen(CreatePen(PS_SOLID, 1, RGB(255, 255, 255)));
        SelectObject(memDC.get(), hKnobBr.get());
        SelectObject(memDC.get(), hKnobPen.get());
        Ellipse(memDC.get(), knobX, 2, knobX + knobSize, 2 + knobSize);

        SelectObject(memDC.get(), oldBr);
        SelectObject(memDC.get(), oldPen);

        BitBlt(hdc, 0, 0, rc.right, rc.bottom, memDC.get(), 0, 0, SRCCOPY);
        SelectObject(memDC.get(), oldBmp);

        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        LONG_PTR chk = GetWindowLongPtrW(hWnd, GWLP_USERDATA);
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, !chk);
        InvalidateRect(hWnd, nullptr, FALSE);
        SendMessageW(GetParent(hWnd), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(hWnd), BN_CLICKED), reinterpret_cast<LPARAM>(hWnd));
        return 0;
    }
    case WM_SETCURSOR:
        SetCursor(LoadCursor(nullptr, IDC_HAND));
        return TRUE;
    case BM_GETCHECK:
        return GetWindowLongPtrW(hWnd, GWLP_USERDATA) ? BST_CHECKED : BST_UNCHECKED;
    case BM_SETCHECK:
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, (wParam == BST_CHECKED || wParam == 1) ? 1 : 0);
        InvalidateRect(hWnd, nullptr, FALSE);
        return 0;
    }
    return DefWindowProcW(hWnd, uMsg, wParam, lParam);
}

LRESULT CALLBACK TabPanelProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);

        win_utils::MemoryDcPtr memDC(CreateCompatibleDC(hdc));
        win_utils::GdiBitmapPtr hBmp(CreateCompatibleBitmap(hdc, rc.right, rc.bottom));
        HGDIOBJ oldBmp = SelectObject(memDC.get(), hBmp.get());

        LONG_PTR panelTag = GetWindowLongPtrW(hWnd, GWLP_USERDATA);
        if (panelTag == 3) {
            win_utils::GdiBrushPtr hBg(CreateSolidBrush(RGB(245, 246, 248)));
            FillRect(memDC.get(), &rc, hBg.get());

            auto& mw = ManagementWindow::Instance();
            auto S = [&](int px) { return mw.ScalePx(px); };

            SetBkMode(memDC.get(), TRANSPARENT);
            SelectObject(memDC.get(), mw.GetFontTitle());
            SetTextColor(memDC.get(), RGB(15, 23, 42));
            RECT rcTitle = { S(24), S(14), S(400), S(42) };
            DrawTextW(memDC.get(), L"时钟与偏好设置", -1, &rcTitle, DT_LEFT | DT_TOP | DT_SINGLELINE);

            SelectObject(memDC.get(), mw.GetFontBold());
            RECT rcDirty = { rc.right - S(200), S(14), rc.right - S(24), S(36) };
            if (mw.m_isDirty) {
                SetTextColor(memDC.get(), RGB(217, 119, 6));
                DrawTextW(memDC.get(), L"● 有未保存的修改", -1, &rcDirty, DT_RIGHT | DT_TOP | DT_SINGLELINE);
            } else {
                SetTextColor(memDC.get(), RGB(16, 185, 129));
                DrawTextW(memDC.get(), L"✓ 设置已保存", -1, &rcDirty, DT_RIGHT | DT_TOP | DT_SINGLELINE);
            }

            HBRUSH hWhite = reinterpret_cast<HBRUSH>(GetStockObject(WHITE_BRUSH));
            win_utils::GdiPenPtr hPen(CreatePen(PS_SOLID, 1, RGB(226, 232, 240)));
            HGDIOBJ oldBr = SelectObject(memDC.get(), hWhite);
            HGDIOBJ oldPen = SelectObject(memDC.get(), hPen.get());

            RoundRect(memDC.get(), S(24), S(56), S(474), S(250), S(14), S(14));
            RoundRect(memDC.get(), S(488), S(56), rc.right - S(24), S(250), S(14), S(14));
            RoundRect(memDC.get(), S(24), S(262), rc.right - S(24), S(422), S(14), S(14));
            RoundRect(memDC.get(), S(24), S(434), rc.right - S(24), S(598), S(14), S(14));

            SelectObject(memDC.get(), oldBr);
            SelectObject(memDC.get(), oldPen);

            SelectObject(memDC.get(), mw.GetFontSection());
            SetTextColor(memDC.get(), RGB(15, 23, 42));
            RECT rcH1 = { S(42), S(70), S(200), S(92) };
            DrawTextW(memDC.get(), L"⏱ 悬浮时钟", -1, &rcH1, DT_LEFT | DT_TOP | DT_SINGLELINE);

            SelectObject(memDC.get(), mw.GetFont());
            SetTextColor(memDC.get(), RGB(100, 116, 139));
            RECT rcH2 = { S(506), S(70), S(650), S(92) };
            DrawTextW(memDC.get(), L"外观预览", -1, &rcH2, DT_LEFT | DT_TOP | DT_SINGLELINE);

            SelectObject(memDC.get(), mw.GetFontSection());
            SetTextColor(memDC.get(), RGB(15, 23, 42));
            RECT rcH3 = { S(42), S(276), S(280), S(298) };
            DrawTextW(memDC.get(), L"☕ 休息、循环与全局热键", -1, &rcH3, DT_LEFT | DT_TOP | DT_SINGLELINE);

            win_utils::GdiBrushPtr hMediaBg(CreateSolidBrush(RGB(248, 250, 252)));
            win_utils::GdiPenPtr hMediaPen(CreatePen(PS_SOLID, 1, RGB(226, 232, 240)));
            HGDIOBJ oldMediaBr = SelectObject(memDC.get(), hMediaBg.get());
            HGDIOBJ oldMediaPen = SelectObject(memDC.get(), hMediaPen.get());
            RoundRect(memDC.get(), S(118), S(343), S(686), S(377), S(6), S(6));
            SelectObject(memDC.get(), oldMediaBr);
            SelectObject(memDC.get(), oldMediaPen);

            SelectObject(memDC.get(), mw.GetFontSection());
            SetTextColor(memDC.get(), RGB(15, 23, 42));
            RECT rcH4 = { S(42), S(448), S(260), S(470) };
            DrawTextW(memDC.get(), L"🏷 专注类别与同步目录", -1, &rcH4, DT_LEFT | DT_TOP | DT_SINGLELINE);

            win_utils::GdiPenPtr hListPen(CreatePen(PS_SOLID, 1, RGB(226, 232, 240)));
            HGDIOBJ oldLPen = SelectObject(memDC.get(), hListPen.get());
            HGDIOBJ oldLBr = SelectObject(memDC.get(), GetStockObject(NULL_BRUSH));
            RoundRect(memDC.get(), S(41), S(481), S(373), S(585), S(8), S(8));
            SelectObject(memDC.get(), oldLPen);
            SelectObject(memDC.get(), oldLBr);
        } else {
            FillRect(memDC.get(), &rc, reinterpret_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
            win_utils::GdiPenPtr hPen(CreatePen(PS_SOLID, 1, RGB(226, 232, 240)));
            HGDIOBJ oldPen = SelectObject(memDC.get(), hPen.get());
            HGDIOBJ oldBr = SelectObject(memDC.get(), GetStockObject(NULL_BRUSH));
            RoundRect(memDC.get(), rc.left, rc.top, rc.right, rc.bottom, 12, 12);
            SelectObject(memDC.get(), oldPen);
            SelectObject(memDC.get(), oldBr);
        }

        BitBlt(hdc, 0, 0, rc.right, rc.bottom, memDC.get(), 0, 0, SRCCOPY);
        SelectObject(memDC.get(), oldBmp);

        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(30, 41, 59));
        return reinterpret_cast<INT_PTR>(GetStockObject(WHITE_BRUSH));
    }
    case WM_CTLCOLOREDIT: {
        HWND hCtl = reinterpret_cast<HWND>(lParam);
        HDC hdc = reinterpret_cast<HDC>(wParam);
        int ctlId = GetDlgCtrlID(hCtl);
        if (ctlId == ID_EDIT_MEDIA_PATH || ctlId == ID_EDIT_SYNC_FOLDER) {
            SetTextColor(hdc, RGB(51, 65, 85));
            SetBkColor(hdc, RGB(248, 250, 252));
            HBRUSH hBr = ManagementWindow::Instance().GetMediaPathBrush();
            return reinterpret_cast<INT_PTR>(hBr ? hBr : GetStockObject(WHITE_BRUSH));
        }
        SetTextColor(hdc, RGB(15, 23, 42));
        SetBkColor(hdc, RGB(255, 255, 255));
        return reinterpret_cast<INT_PTR>(GetStockObject(WHITE_BRUSH));
    }
    case WM_CTLCOLORLISTBOX: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetTextColor(hdc, RGB(15, 23, 42));
        SetBkColor(hdc, RGB(255, 255, 255));
        return reinterpret_cast<INT_PTR>(GetStockObject(WHITE_BRUSH));
    }
    case WM_MEASUREITEM:
    case WM_HSCROLL:
    case WM_COMMAND:
    case WM_NOTIFY:
    case WM_DRAWITEM:
        return SendMessageW(GetParent(hWnd), uMsg, wParam, lParam);
    }
    return DefWindowProcW(hWnd, uMsg, wParam, lParam);
}

} // namespace management_detail

LRESULT CALLBACK ManagementWindow::ClockPreviewProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (uMsg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;

        win_utils::MemoryDcPtr memDC(CreateCompatibleDC(hdc));
        win_utils::GdiBitmapPtr hBmp(CreateCompatibleBitmap(hdc, w, h));
        HGDIOBJ oldBmp = SelectObject(memDC.get(), hBmp.get());

        FillRect(memDC.get(), &rc, reinterpret_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));

        win_utils::GdiBrushPtr hCanvasBr(CreateSolidBrush(RGB(232, 238, 245)));
        win_utils::GdiPenPtr hCanvasPen(CreatePen(PS_SOLID, 1, RGB(226, 232, 240)));
        HGDIOBJ oldBr = SelectObject(memDC.get(), hCanvasBr.get());
        HGDIOBJ oldPen = SelectObject(memDC.get(), hCanvasPen.get());
        RoundRect(memDC.get(), 0, 0, w, h, 14, 14);
        SelectObject(memDC.get(), oldBr);
        SelectObject(memDC.get(), oldPen);

        auto& mw = ManagementWindow::Instance();
        int capW = 150;
        int capH = 52;
        int capX = (w - capW) / 2;
        int capY = (h - capH) / 2;

        float alpha = mw.m_previewOpacity / 100.0f;
        if (alpha > 0.0f) {
            win_utils::MemoryDcPtr blendDC(CreateCompatibleDC(memDC.get()));
            BITMAPINFO bmi{};
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = capW;
            bmi.bmiHeader.biHeight = capH;
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            bmi.bmiHeader.biCompression = BI_RGB;

            void* pBits = nullptr;
            win_utils::GdiBitmapPtr hBlendBmp(CreateDIBSection(blendDC.get(), &bmi, DIB_RGB_COLORS, &pBits, nullptr, 0));
            HGDIOBJ oldBlendBmp = SelectObject(blendDC.get(), hBlendBmp.get());

            win_utils::GdiBrushPtr hWhiteBr(CreateSolidBrush(RGB(255, 255, 255)));
            RECT blendRc{ 0, 0, capW, capH };
            FillRect(blendDC.get(), &blendRc, hWhiteBr.get());

            BLENDFUNCTION bf{};
            bf.BlendOp = AC_SRC_OVER;
            bf.SourceConstantAlpha = static_cast<BYTE>(alpha * 255.0f);

            HRGN hRgn = CreateRoundRectRgn(capX, capY, capX + capW, capY + capH, 16, 16);
            SelectClipRgn(memDC.get(), hRgn);
            GdiAlphaBlend(memDC.get(), capX, capY, capW, capH, blendDC.get(), 0, 0, capW, capH, bf);
            SelectClipRgn(memDC.get(), nullptr);
            DeleteObject(hRgn);

            SelectObject(blendDC.get(), oldBlendBmp);

            win_utils::GdiPenPtr hCapPen(CreatePen(PS_SOLID, 1, RGB(203, 213, 225)));
            HGDIOBJ oldCapPen = SelectObject(memDC.get(), hCapPen.get());
            HGDIOBJ oldCapBr = SelectObject(memDC.get(), GetStockObject(NULL_BRUSH));
            RoundRect(memDC.get(), capX, capY, capX + capW, capY + capH, 16, 16);
            SelectObject(memDC.get(), oldCapPen);
            SelectObject(memDC.get(), oldCapBr);
        }

        win_utils::GdiFontPtr hFontTime(CreateFontW(
            -(mw.m_previewFontSize + 2), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI"
        ));
        HGDIOBJ oldTimeFont = SelectObject(memDC.get(), hFontTime.get());
        SetTextColor(memDC.get(), management_detail::ParseHexColor(mw.m_previewTextColorHex));
        SetBkMode(memDC.get(), TRANSPARENT);

        std::wstring timeString;
        if (mw.m_previewShowRealTime) {
            std::time_t now = std::time(nullptr);
            tm localTm{};
            utils::LocalTimeSafe(now, localTm);
            wchar_t buf[32];
            swprintf_s(buf, L"%02d:%02d", localTm.tm_hour, localTm.tm_min);
            timeString = buf;
        } else {
            timeString = L"25:00";
        }

        RECT timeRc{ capX, capY, capX + capW, capY + capH };
        DrawTextW(memDC.get(), timeString.c_str(), -1, &timeRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(memDC.get(), oldTimeFont);

        BitBlt(hdc, 0, 0, w, h, memDC.get(), 0, 0, SRCCOPY);
        SelectObject(memDC.get(), oldBmp);

        EndPaint(hWnd, &ps);
        return 0;
    }
    return DefWindowProcW(hWnd, uMsg, wParam, lParam);
}

LRESULT CALLBACK ManagementWindow::StatsChartProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (uMsg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;

        win_utils::MemoryDcPtr memDC(CreateCompatibleDC(hdc));
        win_utils::GdiBitmapPtr hBmp(CreateCompatibleBitmap(hdc, w, h));
        HGDIOBJ oldBmp = SelectObject(memDC.get(), hBmp.get());

        // 浅灰蓝画布底 + 细边框
        FillRect(memDC.get(), &rc, reinterpret_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        win_utils::GdiBrushPtr hCanvas(CreateSolidBrush(RGB(248, 250, 252)));
        win_utils::GdiPenPtr hBorder(CreatePen(PS_SOLID, 1, RGB(226, 232, 240)));
        HGDIOBJ oldBr = SelectObject(memDC.get(), hCanvas.get());
        HGDIOBJ oldPen = SelectObject(memDC.get(), hBorder.get());
        RoundRect(memDC.get(), 0, 0, w, h, 10, 10);
        SelectObject(memDC.get(), oldBr);
        SelectObject(memDC.get(), oldPen);

        auto& mw = ManagementWindow::Instance();
        const auto& daily = mw.GetCachedDailyStats();

        SetBkMode(memDC.get(), TRANSPARENT);
        SelectObject(memDC.get(), mw.GetFontSub());

        if (!daily.empty()) {
            int64_t maxSec = 60;
            for (const auto& d : daily) {
                if (d.totalDurationSeconds > maxSec) maxSec = d.totalDurationSeconds;
            }

            int padLeft = 18;
            int padRight = 18;
            int topY = 22;
            int bottomY = h - 24;
            int chartH = bottomY - topY;
            int n = static_cast<int>(daily.size());
            int slotW = (w - padLeft - padRight) / (n > 0 ? n : 1);
            int barW = (std::min)(36, slotW - 18);

            win_utils::GdiPenPtr hGridPen(CreatePen(PS_DOT, 1, RGB(226, 232, 240)));
            HGDIOBJ oldGridP = SelectObject(memDC.get(), hGridPen.get());
            MoveToEx(memDC.get(), padLeft, topY + chartH / 2, nullptr);
            LineTo(memDC.get(), w - padRight, topY + chartH / 2);
            SelectObject(memDC.get(), oldGridP);

            win_utils::GdiBrushPtr hBarBr(CreateSolidBrush(RGB(65, 100, 222)));
            win_utils::GdiBrushPtr hBarEmptyBr(CreateSolidBrush(RGB(226, 232, 240)));
            win_utils::GdiPenPtr hBarPen(CreatePen(PS_SOLID, 1, RGB(65, 100, 222)));
            win_utils::GdiPenPtr hEmptyPen(CreatePen(PS_SOLID, 1, RGB(226, 232, 240)));

            for (int i = 0; i < n; ++i) {
                const auto& d = daily[static_cast<size_t>(i)];
                int cx = padLeft + i * slotW + slotW / 2;
                int x1 = cx - barW / 2;
                int x2 = cx + barW / 2;

                double ratio = static_cast<double>(d.totalDurationSeconds) / static_cast<double>(maxSec);
                int barH = static_cast<int>(ratio * chartH);
                if (d.totalDurationSeconds > 0 && barH < 4) barH = 4;

                bool hasData = d.totalDurationSeconds > 0;
                HGDIOBJ oB = SelectObject(memDC.get(), hasData ? hBarBr.get() : hBarEmptyBr.get());
                HGDIOBJ oP = SelectObject(memDC.get(), hasData ? hBarPen.get() : hEmptyPen.get());
                int yTop = hasData ? (bottomY - barH) : (bottomY - 3);
                RoundRect(memDC.get(), x1, yTop, x2, bottomY, 6, 6);
                SelectObject(memDC.get(), oB);
                SelectObject(memDC.get(), oP);

                if (hasData) {
                    int mins = static_cast<int>((d.totalDurationSeconds + 30) / 60);
                    std::wstring minLbl = std::to_wstring(mins) + L"m";
                    RECT rcVal{ cx - 28, yTop - 18, cx + 28, yTop - 2 };
                    SetTextColor(memDC.get(), RGB(65, 100, 222));
                    DrawTextW(memDC.get(), minLbl.c_str(), -1, &rcVal, DT_CENTER | DT_BOTTOM | DT_SINGLELINE);
                }

                std::wstring mmdd = utils::Utf8ToWide(d.dateStr.size() >= 10 ? d.dateStr.substr(5, 5) : d.dateStr);
                RECT rcDate{ cx - 28, bottomY + 4, cx + 28, h - 2 };
                SetTextColor(memDC.get(), RGB(100, 116, 139));
                DrawTextW(memDC.get(), mmdd.c_str(), -1, &rcDate, DT_CENTER | DT_TOP | DT_SINGLELINE);
            }
        }

        BitBlt(hdc, 0, 0, w, h, memDC.get(), 0, 0, SRCCOPY);
        SelectObject(memDC.get(), oldBmp);
        EndPaint(hWnd, &ps);
        return 0;
    }
    return DefWindowProcW(hWnd, uMsg, wParam, lParam);
}

} // namespace yanlv
