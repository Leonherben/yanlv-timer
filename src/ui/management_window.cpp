#include "src/ui/management_window.h"
#include "src/ui/management_internal.h"
#include "src/ui/floating_clock.h"
#include "src/db/repository.h"
#include "src/utils/updater.h"
#include "src/utils/platform_utils.h"
#include "src/app/resource.h"
#include <commctrl.h>
#include <commdlg.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shlwapi.h>
#include <dwmapi.h>
#include <ctime>
#include <sstream>
#include <iomanip>
#include <algorithm>

#ifndef DWMWA_CAPTION_COLOR
#define DWMWA_CAPTION_COLOR 35
#endif
#ifndef DWMWA_TEXT_COLOR
#define DWMWA_TEXT_COLOR 36
#endif

namespace yanlv {

using namespace management_detail;

ManagementWindow& ManagementWindow::Instance() {
    static ManagementWindow instance;
    return instance;
}

ManagementWindow::ManagementWindow() = default;

ManagementWindow::~ManagementWindow() {
    if (m_hWnd) {
        DestroyWindow(m_hWnd);
        m_hWnd = nullptr;
    }
}

bool ManagementWindow::Create() {
    if (m_hWnd) return true;

    INITCOMMONCONTROLSEX icex{};
    icex.dwSize = sizeof(INITCOMMONCONTROLSEX);
    icex.dwICC = ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES | ICC_TAB_CLASSES;
    InitCommonControlsEx(&icex);

    HINSTANCE hInstance = GetModuleHandle(nullptr);

    // 浅灰背景、纯白卡片、皇家蓝强调色体系（由 RAII 包装器自动管理生命周期）
    m_hBrushBg.reset(CreateSolidBrush(RGB(245, 246, 248)));       // #F5F6F8 现代浅灰底
    m_hBrushCard.reset(CreateSolidBrush(RGB(255, 255, 255)));     // #FFFFFF 纯白卡片底
    m_hBrushInput.reset(CreateSolidBrush(RGB(255, 255, 255)));    // #FFFFFF 白色输入底
    m_hBrushAccent.reset(CreateSolidBrush(RGB(65, 100, 222)));    // #4164DE 皇家蓝强调色
    m_hBrushBorder.reset(CreateSolidBrush(RGB(226, 232, 240)));   // #E2E8F0 Slate-200 边框
    m_hBrushCardSub.reset(CreateSolidBrush(RGB(241, 245, 249)));  // #F1F5F9 辅助浅灰底
    m_hBrushMediaPath.reset(CreateSolidBrush(RGB(248, 250, 252)));// #F8FAFC 媒体路径浅灰底
    m_hPenBorder.reset(CreatePen(PS_SOLID, 1, RGB(226, 232, 240)));

    // 注册主窗口类
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.style = CS_DROPSHADOW | CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON));
    wc.hIconSm = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = m_hBrushBg.get();
    wc.lpszClassName = MANAGEMENT_WINDOW_CLASS;
    RegisterClassExW(&wc);

    // 注册面板类
    WNDCLASSEXW wcPanel{};
    wcPanel.cbSize = sizeof(WNDCLASSEXW);
    wcPanel.style = CS_HREDRAW | CS_VREDRAW;
    wcPanel.lpfnWndProc = TabPanelProc;
    wcPanel.hInstance = hInstance;
    wcPanel.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wcPanel.hbrBackground = m_hBrushBg.get();
    wcPanel.lpszClassName = TAB_PANEL_CLASS;
    RegisterClassExW(&wcPanel);

    // 注册近7日专注柱状图控件类
    WNDCLASSEXW wcChart{};
    wcChart.cbSize = sizeof(WNDCLASSEXW);
    wcChart.style = CS_HREDRAW | CS_VREDRAW;
    wcChart.lpfnWndProc = StatsChartProc;
    wcChart.hInstance = hInstance;
    wcChart.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wcChart.hbrBackground = nullptr;
    wcChart.lpszClassName = STATS_CHART_CLASS;
    RegisterClassExW(&wcChart);

    // 注册时钟实时预览控件类
    WNDCLASSEXW wcPreview{};
    wcPreview.cbSize = sizeof(WNDCLASSEXW);
    wcPreview.style = CS_HREDRAW | CS_VREDRAW;
    wcPreview.lpfnWndProc = ClockPreviewProc;
    wcPreview.hInstance = hInstance;
    wcPreview.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wcPreview.hbrBackground = nullptr;
    wcPreview.lpszClassName = CLOCK_PREVIEW_CLASS;
    RegisterClassExW(&wcPreview);

    // 注册分段切换控件类
    WNDCLASSEXW wcSeg{};
    wcSeg.cbSize = sizeof(WNDCLASSEXW);
    wcSeg.style = CS_HREDRAW | CS_VREDRAW;
    wcSeg.lpfnWndProc = SegmentedControlProc;
    wcSeg.hInstance = hInstance;
    wcSeg.hCursor = LoadCursor(nullptr, IDC_HAND);
    wcSeg.hbrBackground = nullptr;
    wcSeg.lpszClassName = SEGMENTED_CONTROL_CLASS;
    RegisterClassExW(&wcSeg);

    // 注册平滑滑块类
    WNDCLASSEXW wcSlider{};
    wcSlider.cbSize = sizeof(WNDCLASSEXW);
    wcSlider.style = CS_HREDRAW | CS_VREDRAW;
    wcSlider.lpfnWndProc = SliderProc;
    wcSlider.hInstance = hInstance;
    wcSlider.hCursor = LoadCursor(nullptr, IDC_HAND);
    wcSlider.hbrBackground = nullptr;
    wcSlider.lpszClassName = SLIDER_CONTROL_CLASS;
    RegisterClassExW(&wcSlider);

    // 注册现代切换开关类
    WNDCLASSEXW wcToggle{};
    wcToggle.cbSize = sizeof(WNDCLASSEXW);
    wcToggle.style = CS_HREDRAW | CS_VREDRAW;
    wcToggle.lpfnWndProc = ToggleSwitchProc;
    wcToggle.hInstance = hInstance;
    wcToggle.hCursor = LoadCursor(nullptr, IDC_HAND);
    wcToggle.hbrBackground = nullptr;
    wcToggle.lpszClassName = TOGGLE_SWITCH_CLASS;
    RegisterClassExW(&wcToggle);

    // 获取当前主屏 DPI，确保高分屏按实际比例清晰渲染
    HDC screenDC = GetDC(nullptr);
    m_dpi = screenDC ? GetDeviceCaps(screenDC, LOGPIXELSX) : 96;
    if (screenDC) ReleaseDC(nullptr, screenDC);
    if (m_dpi < 96) m_dpi = 96;
    auto S = [this](int px) { return ScalePx(px); };

    // 严格遵循字体层次：正文 14px、粗体 14px、辅助说明 12px、分组标题 15px、页面主指标 20px
    m_hFont.reset(CreateFontW(
        -S(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI"
    ));

    m_hFontBold.reset(CreateFontW(
        -S(14), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI"
    ));

    m_hFontSub.reset(CreateFontW(
        -S(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI"
    ));

    m_hFontSection.reset(CreateFontW(
        -S(15), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI"
    ));

    m_hFontTitle.reset(CreateFontW(
        -S(20), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI"
    ));

    int w = S(864);
    int h = S(728);
    int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;

    m_hWnd = CreateWindowExW(
        WS_EX_APPWINDOW,
        MANAGEMENT_WINDOW_CLASS,
        L"言律时钟 - 控制中心",
        WS_POPUP | WS_CLIPCHILDREN | WS_MINIMIZEBOX,
        x, y, w, h,
        nullptr, nullptr, hInstance, this
    );

    if (!m_hWnd) return false;

    HRGN hRgn = CreateRoundRectRgn(0, 0, w + 1, h + 1, S(16), S(16));
    SetWindowRgn(m_hWnd, hRgn, TRUE);

    CreateModernTabs(m_hWnd);
    CreateStatsPage(m_hWnd);
    CreateRecordsPage(m_hWnd);
    CreateSettingsPage(m_hWnd);

    // 底部全局操作栏
    m_hBtnCheckUpdate = CreateWindowW(
        L"BUTTON", L"检查新版本",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        S(24), S(672), S(106), S(36),
        m_hWnd, reinterpret_cast<HMENU>(ID_BTN_CHECK_UPDATE), hInstance, nullptr
    );

    m_hBtnOpenDataDir = CreateWindowW(
        L"BUTTON", L"打开数据目录",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        S(138), S(672), S(116), S(36),
        m_hWnd, reinterpret_cast<HMENU>(ID_BTN_OPEN_DATA_DIR), hInstance, nullptr
    );

    m_hBtnSaveSettings = CreateWindowW(
        L"BUTTON", L"保存并应用",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        S(704), S(670), S(136), S(40),
        m_hWnd, reinterpret_cast<HMENU>(ID_BTN_SAVE_SETTINGS), hInstance, nullptr
    );

    SwitchTab(0);
    return true;
}

void ManagementWindow::CreateModernTabs(HWND hWnd) {
    HINSTANCE hInstance = GetModuleHandle(nullptr);
    auto S = [this](int px) { return ScalePx(px); };

    // 顶部三大 Tab 导航
    m_hBtnTabStats = CreateWindowW(
        L"BUTTON", L"学习看板",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        S(180), S(6), S(96), S(44),
        hWnd, reinterpret_cast<HMENU>(ID_TAB_STATS), hInstance, nullptr
    );

    m_hBtnTabRecords = CreateWindowW(
        L"BUTTON", L"专注记录",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        S(282), S(6), S(96), S(44),
        hWnd, reinterpret_cast<HMENU>(ID_TAB_RECORDS), hInstance, nullptr
    );

    m_hBtnTabSettings = CreateWindowW(
        L"BUTTON", L"设置",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        S(384), S(6), S(80), S(44),
        hWnd, reinterpret_cast<HMENU>(ID_TAB_SETTINGS), hInstance, nullptr
    );

    // 现代无边框窗口右上角控制按钮
    m_hBtnWinMin = CreateWindowW(
        L"BUTTON", L"—",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        S(864 - 82), S(10), S(32), S(32),
        hWnd, reinterpret_cast<HMENU>(ID_BTN_WIN_MIN), hInstance, nullptr
    );

    m_hBtnWinClose = CreateWindowW(
        L"BUTTON", L"✕",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        S(864 - 44), S(10), S(32), S(32),
        hWnd, reinterpret_cast<HMENU>(ID_BTN_WIN_CLOSE), hInstance, nullptr
    );
}

void ManagementWindow::CreateStatsPage(HWND hWnd) {
    HINSTANCE hInstance = GetModuleHandle(nullptr);
    auto S = [this](int px) { return ScalePx(px); };
    m_hPanelStats = CreateWindowExW(
        0, TAB_PANEL_CLASS, nullptr,
        WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
        0, S(52), S(848), S(606),
        hWnd, nullptr, hInstance, nullptr
    );
    SetWindowLongPtrW(m_hPanelStats, GWLP_USERDATA, 1);

    // 今日学习
    HWND hGrpToday = CreateWindowW(L"STATIC", L"今日专注", WS_CHILD | WS_VISIBLE, S(42), S(22), S(350), S(22), m_hPanelStats, nullptr, hInstance, nullptr);
    SendMessage(hGrpToday, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFontSection.get()), TRUE);

    m_hStaticToday = CreateWindowW(L"STATIC", L"今日学习：0分 0秒 (0次)", WS_CHILD | WS_VISIBLE, S(42), S(48), S(350), S(32), m_hPanelStats, nullptr, hInstance, nullptr);
    SendMessage(m_hStaticToday, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFontTitle.get()), TRUE);

    // 累计学习
    HWND hGrpTotal = CreateWindowW(L"STATIC", L"累计专注", WS_CHILD | WS_VISIBLE, S(420), S(22), S(350), S(22), m_hPanelStats, nullptr, hInstance, nullptr);
    SendMessage(hGrpTotal, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFontSection.get()), TRUE);

    m_hStaticTotal = CreateWindowW(L"STATIC", L"累计总计：0分 0秒 (0次)", WS_CHILD | WS_VISIBLE, S(420), S(48), S(350), S(32), m_hPanelStats, nullptr, hInstance, nullptr);
    SendMessage(m_hStaticTotal, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFontTitle.get()), TRUE);

    // 近7日专注趋势柱状图
    m_hStatsChartWnd = CreateWindowExW(
        0, STATS_CHART_CLASS, nullptr,
        WS_CHILD | WS_VISIBLE,
        S(42), S(92), S(764), S(152),
        m_hPanelStats, reinterpret_cast<HMENU>(ID_STATS_CHART), hInstance, nullptr
    );

    // 类别分布列表
    HWND hGrpCat = CreateWindowW(L"STATIC", L"类别专注分布明细", WS_CHILD | WS_VISIBLE, S(42), S(258), S(350), S(22), m_hPanelStats, nullptr, hInstance, nullptr);
    SendMessage(hGrpCat, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFontSection.get()), TRUE);

    m_hListCatStats = CreateWindowExW(
        WS_EX_CLIENTEDGE, WC_LISTVIEWW, nullptr,
        WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL,
        S(42), S(286), S(764), S(290),
        m_hPanelStats, nullptr, hInstance, nullptr
    );
    SendMessage(m_hListCatStats, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFont.get()), TRUE);
    ListView_SetExtendedListViewStyle(m_hListCatStats, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);

    LVCOLUMNW col{};
    col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;

    col.pszText = const_cast<LPWSTR>(L"专注分类");
    col.cx = S(260);
    col.iSubItem = 0;
    ListView_InsertColumn(m_hListCatStats, 0, &col);

    col.pszText = const_cast<LPWSTR>(L"专注时长");
    col.cx = S(260);
    col.iSubItem = 1;
    ListView_InsertColumn(m_hListCatStats, 1, &col);

    col.pszText = const_cast<LPWSTR>(L"专注完成次数");
    col.cx = S(220);
    col.iSubItem = 2;
    ListView_InsertColumn(m_hListCatStats, 2, &col);
}

void ManagementWindow::CreateRecordsPage(HWND hWnd) {
    HINSTANCE hInstance = GetModuleHandle(nullptr);
    auto S = [this](int px) { return ScalePx(px); };
    m_hPanelRecords = CreateWindowExW(
        0, TAB_PANEL_CLASS, nullptr,
        WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
        0, S(52), S(848), S(606),
        hWnd, nullptr, hInstance, nullptr
    );
    SetWindowLongPtrW(m_hPanelRecords, GWLP_USERDATA, 2);

    HWND hLblFilter = CreateWindowW(L"STATIC", L"筛选类别：", WS_CHILD | WS_VISIBLE, S(42), S(24), S(72), S(20), m_hPanelRecords, nullptr, hInstance, nullptr);
    SendMessage(hLblFilter, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFont.get()), TRUE);

    m_hComboFilter = CreateWindowW(
        L"COMBOBOX", nullptr,
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
        S(116), S(20), S(152), S(240),
        m_hPanelRecords, reinterpret_cast<HMENU>(ID_COMBO_FILTER), hInstance, nullptr
    );
    SendMessage(m_hComboFilter, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFont.get()), TRUE);

    m_hBtnExportData = CreateWindowW(
        L"BUTTON", L"导出 JSON",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        S(282), S(18), S(96), S(32),
        m_hPanelRecords, reinterpret_cast<HMENU>(ID_BTN_EXPORT_DATA), hInstance, nullptr
    );

    m_hBtnImportMerge = CreateWindowW(
        L"BUTTON", L"导入合并",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        S(386), S(18), S(96), S(32),
        m_hPanelRecords, reinterpret_cast<HMENU>(ID_BTN_IMPORT_MERGE), hInstance, nullptr
    );

    m_hBtnChangeCat = CreateWindowW(
        L"BUTTON", L"修改记录分类",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        S(520), S(18), S(136), S(32),
        m_hPanelRecords, reinterpret_cast<HMENU>(ID_BTN_CHANGE_CAT), hInstance, nullptr
    );

    m_hBtnDeleteRecord = CreateWindowW(
        L"BUTTON", L"删除选定记录",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        S(670), S(18), S(136), S(32),
        m_hPanelRecords, reinterpret_cast<HMENU>(ID_BTN_DELETE_RECORD), hInstance, nullptr
    );

    m_hListRecords = CreateWindowExW(
        WS_EX_CLIENTEDGE, WC_LISTVIEWW, nullptr,
        WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL,
        S(42), S(64), S(764), S(505),
        m_hPanelRecords, reinterpret_cast<HMENU>(ID_LIST_RECORDS), hInstance, nullptr
    );
    SendMessage(m_hListRecords, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFont.get()), TRUE);
    ListView_SetExtendedListViewStyle(m_hListRecords, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);

    LVCOLUMNW col{};
    col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;

    col.pszText = const_cast<LPWSTR>(L"完成时间");
    col.cx = S(240);
    col.iSubItem = 0;
    ListView_InsertColumn(m_hListRecords, 0, &col);

    col.pszText = const_cast<LPWSTR>(L"专注分类");
    col.cx = S(240);
    col.iSubItem = 1;
    ListView_InsertColumn(m_hListRecords, 1, &col);

    col.pszText = const_cast<LPWSTR>(L"专注时长");
    col.cx = S(260);
    col.iSubItem = 2;
    ListView_InsertColumn(m_hListRecords, 2, &col);
}

void ManagementWindow::CreateSettingsPage(HWND hWnd) {
    HINSTANCE hInstance = GetModuleHandle(nullptr);
    auto S = [this](int px) { return ScalePx(px); };
    m_hPanelSettings = CreateWindowExW(
        0, TAB_PANEL_CLASS, nullptr,
        WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
        0, S(52), S(848), S(606),
        hWnd, nullptr, hInstance, nullptr
    );
    SetWindowLongPtrW(m_hPanelSettings, GWLP_USERDATA, 3); // 3 标识设置面板

    // ==========================================
    // 卡片 1：悬浮时钟 (x=24, y=56, w=450, h=194)
    // ==========================================
    HWND hLblIdle = CreateWindowW(L"STATIC", L"待机显示", WS_CHILD | WS_VISIBLE, S(42), S(108), S(80), S(20), m_hPanelSettings, nullptr, hInstance, nullptr);
    SendMessage(hLblIdle, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFont.get()), TRUE);

    m_hSegIdleMode = CreateWindowW(
        SEGMENTED_CONTROL_CLASS, L"当前时间|计划倒计时",
        WS_CHILD | WS_VISIBLE,
        S(240), S(102), S(214), S(32),
        m_hPanelSettings, reinterpret_cast<HMENU>(ID_SEG_IDLE_MODE), hInstance, nullptr
    );

    HWND hLblOpac = CreateWindowW(L"STATIC", L"背景不透明度", WS_CHILD | WS_VISIBLE, S(42), S(148), S(100), S(20), m_hPanelSettings, nullptr, hInstance, nullptr);
    SendMessage(hLblOpac, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFont.get()), TRUE);

    m_hSliderOpacity = CreateWindowW(
        SLIDER_CONTROL_CLASS, nullptr,
        WS_CHILD | WS_VISIBLE,
        S(180), S(146), S(210), S(24),
        m_hPanelSettings, reinterpret_cast<HMENU>(ID_SLIDER_OPACITY), hInstance, nullptr
    );

    m_hStaticOpacityVal = CreateWindowW(L"STATIC", L"85%", WS_CHILD | WS_VISIBLE | SS_RIGHT, S(400), S(148), S(54), S(20), m_hPanelSettings, nullptr, hInstance, nullptr);
    SendMessage(m_hStaticOpacityVal, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFontBold.get()), TRUE);

    HWND hLblFont = CreateWindowW(L"STATIC", L"时间大小", WS_CHILD | WS_VISIBLE, S(42), S(184), S(80), S(18), m_hPanelSettings, nullptr, hInstance, nullptr);
    SendMessage(hLblFont, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFontSub.get()), TRUE);

    m_hComboFontSize = CreateWindowW(
        L"COMBOBOX", nullptr,
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
        S(42), S(204), S(190), S(180),
        m_hPanelSettings, reinterpret_cast<HMENU>(ID_COMBO_FONT_SIZE), hInstance, nullptr
    );
    SendMessage(m_hComboFontSize, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFont.get()), TRUE);
    SendMessageW(m_hComboFontSize, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"微型 · 18 pt"));
    SendMessageW(m_hComboFontSize, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"标准 · 22 pt"));
    SendMessageW(m_hComboFontSize, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"醒目 · 26 pt"));
    SendMessageW(m_hComboFontSize, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"特大 · 32 pt"));

    HWND hLblCol = CreateWindowW(L"STATIC", L"文字颜色", WS_CHILD | WS_VISIBLE, S(254), S(184), S(80), S(18), m_hPanelSettings, nullptr, hInstance, nullptr);
    SendMessage(hLblCol, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFontSub.get()), TRUE);

    m_hComboTextColor = CreateWindowW(
        L"COMBOBOX", nullptr,
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
        S(254), S(204), S(200), S(180),
        m_hPanelSettings, reinterpret_cast<HMENU>(ID_COMBO_TEXT_COLOR), hInstance, nullptr
    );
    SendMessage(m_hComboTextColor, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFont.get()), TRUE);
    SendMessageW(m_hComboTextColor, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"曜石黑"));
    SendMessageW(m_hComboTextColor, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"晨曦蓝"));
    SendMessageW(m_hComboTextColor, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"初音绿"));
    SendMessageW(m_hComboTextColor, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"活力橙"));
    SendMessageW(m_hComboTextColor, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"优雅紫"));
    SendMessageW(m_hComboTextColor, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"极净白"));

    // ==========================================
    // 卡片 2：外观预览 (x=488, y=56, w=336, h=194)
    // ==========================================
    m_hClockPreviewWnd = CreateWindowExW(
        0, CLOCK_PREVIEW_CLASS, nullptr,
        WS_CHILD | WS_VISIBLE,
        S(506), S(96), S(300), S(124),
        m_hPanelSettings, reinterpret_cast<HMENU>(ID_CLOCK_PREVIEW), hInstance, nullptr
    );

    // ==========================================
    // 卡片 3：休息、循环与全局热键 (x=24, y=262, w=800, h=160)
    // ==========================================
    HWND hLblFinish = CreateWindowW(L"STATIC", L"专注结束", WS_CHILD | WS_VISIBLE, S(42), S(312), S(70), S(20), m_hPanelSettings, nullptr, hInstance, nullptr);
    SendMessage(hLblFinish, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFont.get()), TRUE);

    HWND hLblBreakDur = CreateWindowW(L"STATIC", L"休息时长", WS_CHILD | WS_VISIBLE, S(218), S(312), S(68), S(20), m_hPanelSettings, nullptr, hInstance, nullptr);
    SendMessage(hLblBreakDur, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFont.get()), TRUE);

    m_hComboBreakMinutes = CreateWindowW(
        L"COMBOBOX", nullptr,
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
        S(290), S(308), S(94), S(180),
        m_hPanelSettings, reinterpret_cast<HMENU>(ID_COMBO_BREAK_MINUTES), hInstance, nullptr
    );
    SendMessage(m_hComboBreakMinutes, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFont.get()), TRUE);
    SendMessageW(m_hComboBreakMinutes, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"3 分钟"));
    SendMessageW(m_hComboBreakMinutes, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"5 分钟"));
    SendMessageW(m_hComboBreakMinutes, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"10 分钟"));
    SendMessageW(m_hComboBreakMinutes, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"15 分钟"));
    SendMessageW(m_hComboBreakMinutes, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"20 分钟"));

    HWND hLblLoop = CreateWindowW(L"STATIC", L"自动连播", WS_CHILD | WS_VISIBLE, S(404), S(312), S(68), S(20), m_hPanelSettings, nullptr, hInstance, nullptr);
    SendMessage(hLblLoop, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFont.get()), TRUE);

    m_hToggleAutoLoop = CreateWindowW(
        TOGGLE_SWITCH_CLASS, nullptr,
        WS_CHILD | WS_VISIBLE,
        S(476), S(310), S(44), S(24),
        m_hPanelSettings, reinterpret_cast<HMENU>(ID_TOGGLE_AUTO_LOOP), hInstance, nullptr
    );

    m_hSegBreakMode = CreateWindowW(
        SEGMENTED_CONTROL_CLASS, L"自动全屏休息|先提醒我",
        WS_CHILD | WS_VISIBLE,
        S(590), S(306), S(214), S(32),
        m_hPanelSettings, reinterpret_cast<HMENU>(ID_SEG_BREAK_MODE), hInstance, nullptr
    );

    HWND hLblMedia = CreateWindowW(L"STATIC", L"休息背景", WS_CHILD | WS_VISIBLE, S(42), S(350), S(80), S(20), m_hPanelSettings, nullptr, hInstance, nullptr);
    SendMessage(hLblMedia, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFont.get()), TRUE);

    m_hEditMediaPath = CreateWindowExW(
        0, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | ES_READONLY,
        S(126), S(348), S(552), S(24),
        m_hPanelSettings, reinterpret_cast<HMENU>(ID_EDIT_MEDIA_PATH), hInstance, nullptr
    );
    SendMessage(m_hEditMediaPath, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFont.get()), TRUE);

    m_hBtnBrowseMedia = CreateWindowW(
        L"BUTTON", L"更换文件",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        S(696), S(343), S(108), S(34),
        m_hPanelSettings, reinterpret_cast<HMENU>(ID_BTN_BROWSE_MEDIA), hInstance, nullptr
    );

    HWND hLblMuted = CreateWindowW(L"STATIC", L"静音播放", WS_CHILD | WS_VISIBLE, S(42), S(392), S(66), S(20), m_hPanelSettings, nullptr, hInstance, nullptr);
    SendMessage(hLblMuted, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFont.get()), TRUE);

    m_hToggleVideoMuted = CreateWindowW(
        TOGGLE_SWITCH_CLASS, nullptr,
        WS_CHILD | WS_VISIBLE,
        S(112), S(390), S(44), S(24),
        m_hPanelSettings, reinterpret_cast<HMENU>(ID_TOGGLE_VIDEO_MUTED), hInstance, nullptr
    );

    HWND hLblMultiMon = CreateWindowW(L"STATIC", L"多屏遮罩", WS_CHILD | WS_VISIBLE, S(182), S(392), S(68), S(20), m_hPanelSettings, nullptr, hInstance, nullptr);
    SendMessage(hLblMultiMon, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFont.get()), TRUE);

    m_hToggleMultiMonitor = CreateWindowW(
        TOGGLE_SWITCH_CLASS, nullptr,
        WS_CHILD | WS_VISIBLE,
        S(254), S(390), S(44), S(24),
        m_hPanelSettings, reinterpret_cast<HMENU>(ID_TOGGLE_MULTI_MONITOR), hInstance, nullptr
    );

    HWND hLblHotkeys = CreateWindowW(L"STATIC", L"热键(显隐/暂停)", WS_CHILD | WS_VISIBLE, S(330), S(392), S(116), S(20), m_hPanelSettings, nullptr, hInstance, nullptr);
    SendMessage(hLblHotkeys, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFont.get()), TRUE);

    m_hEditHotkeyClock = CreateWindowExW(
        0, L"EDIT", L"Ctrl+Alt+Y",
        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        S(452), S(389), S(168), S(26),
        m_hPanelSettings, reinterpret_cast<HMENU>(ID_EDIT_HOTKEY_CLOCK), hInstance, nullptr
    );
    SendMessage(m_hEditHotkeyClock, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFont.get()), TRUE);

    m_hEditHotkeyPause = CreateWindowExW(
        0, L"EDIT", L"Ctrl+Alt+P",
        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        S(632), S(389), S(172), S(26),
        m_hPanelSettings, reinterpret_cast<HMENU>(ID_EDIT_HOTKEY_PAUSE), hInstance, nullptr
    );
    SendMessage(m_hEditHotkeyPause, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFont.get()), TRUE);

    // ==========================================
    // 卡片 4：专注类别与跨机同步目录 (x=24, y=434, w=800, h=164)
    // ==========================================
    m_hListCategories = CreateWindowExW(
        0, L"LISTBOX", nullptr,
        WS_CHILD | WS_VISIBLE | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | WS_VSCROLL,
        S(42), S(482), S(330), S(102),
        m_hPanelSettings, reinterpret_cast<HMENU>(ID_LIST_CATEGORIES), hInstance, nullptr
    );
    SendMessage(m_hListCategories, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFont.get()), TRUE);

    m_hEditNewCat = CreateWindowExW(
        0, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        S(388), S(480), S(256), S(30),
        m_hPanelSettings, reinterpret_cast<HMENU>(ID_EDIT_NEW_CAT), hInstance, nullptr
    );
    SendMessage(m_hEditNewCat, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFont.get()), TRUE);
    SendMessageW(m_hEditNewCat, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"输入新类别名称"));
    InstallCueEditSubclass(m_hEditNewCat);

    m_hBtnAddCat = CreateWindowW(
        L"BUTTON", L"添加类别",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        S(654), S(480), S(150), S(30),
        m_hPanelSettings, reinterpret_cast<HMENU>(ID_BTN_ADD_CAT), hInstance, nullptr
    );

    m_hBtnRenameCat = CreateWindowW(
        L"BUTTON", L"重命名",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        S(388), S(518), S(124), S(28),
        m_hPanelSettings, reinterpret_cast<HMENU>(ID_BTN_RENAME_CAT), hInstance, nullptr
    );

    m_hBtnDeleteCat = CreateWindowW(
        L"BUTTON", L"删除类别",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        S(520), S(518), S(124), S(28),
        m_hPanelSettings, reinterpret_cast<HMENU>(ID_BTN_DELETE_CAT), hInstance, nullptr
    );

    HWND hLblSync = CreateWindowW(L"STATIC", L"同步目录", WS_CHILD | WS_VISIBLE, S(388), S(559), S(64), S(20), m_hPanelSettings, nullptr, hInstance, nullptr);
    SendMessage(hLblSync, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFont.get()), TRUE);

    m_hEditSyncFolder = CreateWindowExW(
        0, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL | ES_READONLY,
        S(454), S(556), S(210), S(26),
        m_hPanelSettings, reinterpret_cast<HMENU>(ID_EDIT_SYNC_FOLDER), hInstance, nullptr
    );
    SendMessage(m_hEditSyncFolder, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFont.get()), TRUE);

    m_hBtnBrowseSync = CreateWindowW(
        L"BUTTON", L"选择",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        S(672), S(555), S(62), S(28),
        m_hPanelSettings, reinterpret_cast<HMENU>(ID_BTN_BROWSE_SYNC), hInstance, nullptr
    );

    m_hBtnSyncNow = CreateWindowW(
        L"BUTTON", L"立即同步",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        S(740), S(555), S(64), S(28),
        m_hPanelSettings, reinterpret_cast<HMENU>(ID_BTN_SYNC_NOW), hInstance, nullptr
    );
}

void ManagementWindow::SwitchTab(int tabIndex) {
    m_currentTabIndex = tabIndex;
    ShowWindow(m_hPanelStats, tabIndex == 0 ? SW_SHOW : SW_HIDE);
    ShowWindow(m_hPanelRecords, tabIndex == 1 ? SW_SHOW : SW_HIDE);
    ShowWindow(m_hPanelSettings, tabIndex == 2 ? SW_SHOW : SW_HIDE);

    // 重新绘制顶层 Tab 按钮状态
    InvalidateRect(m_hWnd, nullptr, TRUE);
    if (m_hBtnTabStats) InvalidateRect(m_hBtnTabStats, nullptr, TRUE);
    if (m_hBtnTabRecords) InvalidateRect(m_hBtnTabRecords, nullptr, TRUE);
    if (m_hBtnTabSettings) InvalidateRect(m_hBtnTabSettings, nullptr, TRUE);

    if (tabIndex == 0) RefreshStats();
    else if (tabIndex == 1) RefreshRecords();
    else if (tabIndex == 2) RefreshSettings();
}

void ManagementWindow::Show() {
    if (!m_hWnd) Create();
    ShowWindow(m_hWnd, SW_SHOW);
    SetForegroundWindow(m_hWnd);
    RefreshAll();
}

void ManagementWindow::Hide() {
    if (m_hWnd) ShowWindow(m_hWnd, SW_HIDE);
}

bool ManagementWindow::IsVisible() const {
    return m_hWnd && IsWindowVisible(m_hWnd);
}

void ManagementWindow::RefreshAll() {
    RefreshStats();
    RefreshRecords();
    RefreshSettings();
}

void ManagementWindow::RefreshStats() {
    StudyStatistics stats = Repository::Instance().GetOverallStatistics();
    auto catStats = Repository::Instance().GetCategoryStatistics();
    m_cachedDailyStats = Repository::Instance().GetDailyStatistics(7);
    if (m_hStatsChartWnd) {
        InvalidateRect(m_hStatsChartWnd, nullptr, TRUE);
    }

    // 更新今日和累计
    std::wstringstream ssToday;
    ssToday << L"今日专注：" << FormatDuration(stats.todayDurationSeconds) << L" (" << stats.todayCount << L"次)";
    SetWindowTextW(m_hStaticToday, ssToday.str().c_str());

    std::wstringstream ssTotal;
    ssTotal << L"累计总计：" << FormatDuration(stats.totalDurationSeconds) << L" (" << stats.totalCount << L"次)";
    SetWindowTextW(m_hStaticTotal, ssTotal.str().c_str());

    // 刷新类别明细列表
    ListView_DeleteAllItems(m_hListCatStats);
    int idx = 0;
    for (const auto& cs : catStats) {
        LVITEMW item{};
        item.mask = LVIF_TEXT;
        item.iItem = idx;
        item.iSubItem = 0;
        item.pszText = const_cast<LPWSTR>(cs.categoryName.c_str());
        ListView_InsertItem(m_hListCatStats, &item);

        std::wstring durStr = FormatDuration(cs.totalDurationSeconds);
        ListView_SetItemText(m_hListCatStats, idx, 1, const_cast<LPWSTR>(durStr.c_str()));

        std::wstring countStr = std::to_wstring(cs.totalCount) + L" 次";
        ListView_SetItemText(m_hListCatStats, idx, 2, const_cast<LPWSTR>(countStr.c_str()));
        idx++;
    }
}

void ManagementWindow::RefreshRecords() {
    m_cachedCategories = Repository::Instance().GetAllCategories();

    // 刷新筛选下拉框并保持当前选中类别
    SendMessage(m_hComboFilter, CB_RESETCONTENT, 0, 0);
    SendMessageW(m_hComboFilter, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"全部类别"));

    int filterSel = 0;
    for (size_t i = 0; i < m_cachedCategories.size(); ++i) {
        const auto& cat = m_cachedCategories[i];
        SendMessageW(m_hComboFilter, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(cat.name.c_str()));
        if (cat.id == m_selectedFilterCategoryId) {
            filterSel = static_cast<int>(i + 1);
        }
    }
    if (filterSel == 0) {
        m_selectedFilterCategoryId = 0;
    }
    SendMessage(m_hComboFilter, CB_SETCURSEL, filterSel, 0);

    m_cachedRecords = Repository::Instance().GetRecords(m_selectedFilterCategoryId);

    // 刷新记录列表
    ListView_DeleteAllItems(m_hListRecords);
    int idx = 0;
    for (const auto& rec : m_cachedRecords) {
        LVITEMW item{};
        item.mask = LVIF_TEXT | LVIF_PARAM;
        item.iItem = idx;
        item.iSubItem = 0;
        std::wstring timeStr = FormatTimestamp(rec.endTime);
        item.pszText = const_cast<LPWSTR>(timeStr.c_str());
        item.lParam = static_cast<LPARAM>(rec.id);
        ListView_InsertItem(m_hListRecords, &item);

        ListView_SetItemText(m_hListRecords, idx, 1, const_cast<LPWSTR>(rec.categoryName.c_str()));

        std::wstring durStr = FormatDuration(rec.actualDuration);
        ListView_SetItemText(m_hListRecords, idx, 2, const_cast<LPWSTR>(durStr.c_str()));
        idx++;
    }
}

void ManagementWindow::RefreshSettings() {
    m_isRefreshingSettings = true;
    AppConfig config;
    Repository::Instance().LoadConfig(config);

    // 1. 待机模式
    m_previewShowRealTime = config.showRealTimeWhenIdle;
    SendMessage(m_hSegIdleMode, BM_SETCHECK, config.showRealTimeWhenIdle ? 0 : 1, 0);

    // 2. 背景不透明度
    m_previewOpacity = config.clockOpacityPercent;
    SendMessageW(m_hSliderOpacity, TBM_SETPOS, TRUE, m_previewOpacity);
    SetWindowTextW(m_hStaticOpacityVal, (std::to_wstring(m_previewOpacity) + L"%").c_str());

    // 3. 字号
    m_previewFontSize = config.clockFontSize;
    int fontSel = 1; // 默认 22pt
    if (config.clockFontSize <= 18) fontSel = 0;
    else if (config.clockFontSize <= 22) fontSel = 1;
    else if (config.clockFontSize <= 26) fontSel = 2;
    else fontSel = 3;
    SendMessage(m_hComboFontSize, CB_SETCURSEL, fontSel, 0);

    // 4. 文字颜色
    m_previewTextColorHex = config.clockTextColor;
    int colorSel = 0;
    if (config.clockTextColor == "#2563EB") colorSel = 1;
    else if (config.clockTextColor == "#39C5BB") colorSel = 2;
    else if (config.clockTextColor == "#EA580C") colorSel = 3;
    else if (config.clockTextColor == "#7C3AED") colorSel = 4;
    else if (config.clockTextColor == "#FFFFFF") colorSel = 5;
    SendMessage(m_hComboTextColor, CB_SETCURSEL, colorSel, 0);

    // 5. 休息模式、休息时长、自动连播、多屏遮罩与快捷键
    SendMessage(m_hSegBreakMode, BM_SETCHECK, (config.breakMode == BreakMode::Auto) ? 0 : 1, 0);

    int breakMins = config.breakDurationSeconds / 60;
    int breakIdx = 1; // 默认 5 分钟
    if (breakMins <= 3) breakIdx = 0;
    else if (breakMins <= 5) breakIdx = 1;
    else if (breakMins <= 10) breakIdx = 2;
    else if (breakMins <= 15) breakIdx = 3;
    else breakIdx = 4;
    SendMessage(m_hComboBreakMinutes, CB_SETCURSEL, breakIdx, 0);
    SendMessage(m_hToggleAutoLoop, BM_SETCHECK, config.autoLoopPomodoro ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessage(m_hToggleMultiMonitor, BM_SETCHECK, config.multiMonitorBreak ? BST_CHECKED : BST_UNCHECKED, 0);
    SetWindowTextW(m_hEditHotkeyClock, utils::Utf8ToWide(config.hotkeyToggleClock).c_str());
    SetWindowTextW(m_hEditHotkeyPause, utils::Utf8ToWide(config.hotkeyTogglePause).c_str());

    // 6. 媒体文件路径 & 跨机同步目录
    m_fullMediaPath = config.customMediaPath;
    if (!m_fullMediaPath.empty()) {
        const wchar_t* fileName = PathFindFileNameW(m_fullMediaPath.c_str());
        SetWindowTextW(m_hEditMediaPath, (std::wstring(L"🎞  ") + fileName).c_str());
    } else {
        SetWindowTextW(m_hEditMediaPath, L"🎞  默认内置休息壁纸 (default_relax.jpg)");
    }
    UpdateMediaTooltip();

    m_syncFolderPath = config.syncFolderPath;
    SetWindowTextW(m_hEditSyncFolder, m_syncFolderPath.empty() ? L"(未启用，仅本地保存)" : m_syncFolderPath.c_str());

    // 7. 静音播放开关
    SendMessage(m_hToggleVideoMuted, BM_SETCHECK, config.videoMuted ? BST_CHECKED : BST_UNCHECKED, 0);

    // 8. 类别列表刷新
    m_cachedCategories = Repository::Instance().GetAllCategories();
    SendMessage(m_hListCategories, LB_RESETCONTENT, 0, 0);
    for (const auto& cat : m_cachedCategories) {
        SendMessageW(m_hListCategories, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(cat.name.c_str()));
    }
    if (!m_cachedCategories.empty()) {
        SendMessage(m_hListCategories, LB_SETCURSEL, 0, 0);
        SetWindowTextW(m_hEditNewCat, L"");
        // 默认第一项为“未分类”(id=1)，直接禁用重命名与删除按钮
        EnableWindow(m_hBtnRenameCat, FALSE);
        EnableWindow(m_hBtnDeleteCat, FALSE);
    }

    SetDirty(false);
    m_isRefreshingSettings = false;
    UpdatePreview();
}

void ManagementWindow::UpdateMediaTooltip() {
    if (!m_hTooltipMedia && m_hPanelSettings) {
        HINSTANCE hInstance = GetModuleHandle(nullptr);
        m_hTooltipMedia = CreateWindowExW(
            WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
            WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
            CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
            m_hPanelSettings, nullptr, hInstance, nullptr
        );
    }
    if (m_hTooltipMedia && m_hEditMediaPath) {
        TOOLINFOW ti{};
        ti.cbSize = sizeof(TOOLINFOW);
        ti.uFlags = TTF_SUBCLASS | TTF_IDISHWND;
        ti.hwnd = m_hPanelSettings;
        ti.uId = reinterpret_cast<UINT_PTR>(m_hEditMediaPath);
        std::wstring tip = m_fullMediaPath.empty() ? L"当前使用系统默认内置壁纸" : m_fullMediaPath;
        ti.lpszText = const_cast<LPWSTR>(tip.c_str());
        if (!m_tooltipRegistered) {
            SendMessageW(m_hTooltipMedia, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
            m_tooltipRegistered = true;
        } else {
            SendMessageW(m_hTooltipMedia, TTM_UPDATETIPTEXTW, 0, reinterpret_cast<LPARAM>(&ti));
        }
    }
}

void ManagementWindow::UpdatePreview() {
    if (m_hClockPreviewWnd) {
        InvalidateRect(m_hClockPreviewWnd, nullptr, TRUE);
    }
}

void ManagementWindow::SetDirty(bool dirty) {
    m_isDirty = dirty;
    if (m_hPanelSettings) {
        InvalidateRect(m_hPanelSettings, nullptr, FALSE);
    }
}

void ManagementWindow::OnChangeRecordCategory() {
    int sel = ListView_GetNextItem(m_hListRecords, -1, LVNI_SELECTED);
    if (sel < 0) {
        MessageBoxW(m_hWnd, L"请先在列表中选中一条专注记录！", L"提示", MB_OK | MB_ICONINFORMATION);
        return;
    }

    LVITEMW item{};
    item.mask = LVIF_PARAM;
    item.iItem = sel;
    ListView_GetItem(m_hListRecords, &item);
    int64_t recordId = static_cast<int64_t>(item.lParam);

    if (m_cachedCategories.size() <= 1) return;

    int64_t currentCategoryId = 1;
    for (const auto& rec : m_cachedRecords) {
        if (rec.id == recordId) {
            currentCategoryId = rec.categoryId;
            break;
        }
    }

    int nextCatIdx = 0;
    for (size_t i = 0; i < m_cachedCategories.size(); ++i) {
        if (m_cachedCategories[i].id == currentCategoryId) {
            nextCatIdx = static_cast<int>((i + 1) % m_cachedCategories.size());
            break;
        }
    }

    const auto& targetCat = m_cachedCategories[nextCatIdx];
    if (Repository::Instance().UpdateRecordCategory(recordId, targetCat.id)) {
        RefreshRecords();
        RefreshStats();
    }
}

void ManagementWindow::OnDeleteRecord() {
    int sel = ListView_GetNextItem(m_hListRecords, -1, LVNI_SELECTED);
    if (sel < 0) {
        MessageBoxW(m_hWnd, L"请先在列表中选中一条要删除的记录！", L"提示", MB_OK | MB_ICONINFORMATION);
        return;
    }

    LVITEMW item{};
    item.mask = LVIF_PARAM;
    item.iItem = sel;
    ListView_GetItem(m_hListRecords, &item);
    int64_t recordId = static_cast<int64_t>(item.lParam);

    int ret = MessageBoxW(m_hWnd, L"确定要删除这条专注记录吗？此操作无法撤销。", L"确认删除", MB_YESNO | MB_ICONQUESTION);
    if (ret == IDYES) {
        if (Repository::Instance().DeleteRecord(recordId)) {
            RefreshRecords();
            RefreshStats();
        }
    }
}

void ManagementWindow::OnAddCategory() {
    wchar_t buf[64];
    GetWindowTextW(m_hEditNewCat, buf, 64);
    std::wstring name(buf);
    if (name.empty()) {
        MessageBoxW(m_hWnd, L"请输入类别名称！", L"提示", MB_OK | MB_ICONWARNING);
        return;
    }

    if (Repository::Instance().AddCategory(name) > 0) {
        SetWindowTextW(m_hEditNewCat, L"");
        RefreshSettings();
        RefreshStats();
        RefreshRecords();
    } else {
        MessageBoxW(m_hWnd, L"添加失败，类别名称已存在！", L"错误", MB_OK | MB_ICONERROR);
    }
}

void ManagementWindow::OnRenameCategory() {
    int sel = static_cast<int>(SendMessage(m_hListCategories, LB_GETCURSEL, 0, 0));
    if (sel < 0 || sel >= static_cast<int>(m_cachedCategories.size())) {
        MessageBoxW(m_hWnd, L"请先在列表中选中一个类别！", L"提示", MB_OK | MB_ICONINFORMATION);
        return;
    }

    wchar_t buf[64];
    GetWindowTextW(m_hEditNewCat, buf, 64);
    std::wstring newName(buf);
    if (newName.empty()) {
        MessageBoxW(m_hWnd, L"请在输入框中填入新的类别名称！", L"提示", MB_OK | MB_ICONWARNING);
        return;
    }

    if (Repository::Instance().UpdateCategoryName(m_cachedCategories[sel].id, newName)) {
        SetWindowTextW(m_hEditNewCat, L"");
        RefreshSettings();
        RefreshStats();
        RefreshRecords();
    } else {
        MessageBoxW(m_hWnd, L"重命名失败，名称可能重复！", L"错误", MB_OK | MB_ICONERROR);
    }
}

void ManagementWindow::OnDeleteCategory() {
    int sel = static_cast<int>(SendMessage(m_hListCategories, LB_GETCURSEL, 0, 0));
    if (sel < 0 || sel >= static_cast<int>(m_cachedCategories.size())) {
        return;
    }

    const auto& cat = m_cachedCategories[sel];
    if (cat.id == 1) {
        return; // 默认分类不可删除
    }

    std::wstring prompt = L"确定要删除类别【" + cat.name + L"】吗？\n\n数据安全保证：\n该类别下的所有历史专注记录将完整保留并自动转入“未分类”，总专注时长与统计看板不受任何影响。";
    int ret = MessageBoxW(m_hWnd, prompt.c_str(), L"确认删除类别", MB_YESNO | MB_ICONQUESTION);
    if (ret == IDYES) {
        if (Repository::Instance().DeleteCategory(cat.id)) {
            SetWindowTextW(m_hEditNewCat, L"");
            RefreshSettings();
            RefreshStats();
            RefreshRecords();
        } else {
            MessageBoxW(m_hWnd, L"删除类别失败！", L"错误", MB_OK | MB_ICONERROR);
        }
    }
}

void ManagementWindow::OnBrowseMedia() {
    wchar_t fileName[MAX_PATH] = L"";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(OPENFILENAMEW);
    ofn.hwndOwner = m_hWnd;
    ofn.lpstrFilter = L"媒体与视频文件\0*.mp4;*.wmv;*.avi;*.mkv;*.mov;*.m4v;*.jpg;*.jpeg;*.png;*.bmp;*.webp\0所有文件\0*.*\0";
    ofn.lpstrFile = fileName;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;

    if (GetOpenFileNameW(&ofn)) {
        m_fullMediaPath = fileName;
        SetWindowTextW(m_hEditMediaPath, (std::wstring(L"🎞  ") + PathFindFileNameW(fileName)).c_str());
        UpdateMediaTooltip();
        SetDirty(true);
    }
}

void ManagementWindow::OnExportData() {
    wchar_t fileName[MAX_PATH] = L"yanlv_records.json";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(OPENFILENAMEW);
    ofn.hwndOwner = m_hWnd;
    ofn.lpstrFilter = L"JSON 备份文件 (*.json)\0*.json\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile = fileName;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"json";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;

    if (!GetSaveFileNameW(&ofn)) {
        return;
    }

    if (Repository::Instance().ExportRecordsToJson(fileName)) {
        MessageBoxW(m_hWnd, L"已成功导出专注记录和分类数据到 JSON 文件！", L"导出成功", MB_OK | MB_ICONINFORMATION);
    } else {
        MessageBoxW(m_hWnd, L"导出 JSON 文件失败，请检查目标路径权限。", L"导出失败", MB_OK | MB_ICONERROR);
    }
}

void ManagementWindow::OnImportMerge() {
    wchar_t fileName[MAX_PATH] = L"";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(OPENFILENAMEW);
    ofn.hwndOwner = m_hWnd;
    ofn.lpstrFilter = L"支持的数据文件 (*.json;*.db;*.sqlite)\0*.json;*.db;*.sqlite\0JSON 文件 (*.json)\0*.json\0SQLite 数据库 (*.db;*.sqlite)\0*.db;*.sqlite\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile = fileName;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;

    if (!GetOpenFileNameW(&ofn)) {
        return;
    }

    SyncSummary summary;
    if (Repository::Instance().ImportAndMergeFromFile(fileName, summary)) {
        RefreshAll();
        std::wstringstream ss;
        ss << L"导入与合并完成：\n\n"
           << L"• 新增专注分类：" << summary.categoriesAdded << L" 个\n"
           << L"• 合并导入记录：" << summary.recordsAdded << L" 条\n"
           << L"• 自动去重跳过：" << summary.recordsSkipped << L" 条";
        MessageBoxW(m_hWnd, ss.str().c_str(), L"导入合并成功", MB_OK | MB_ICONINFORMATION);
    } else {
        MessageBoxW(m_hWnd, L"导入失败：不支持的文件格式或文件已损坏。", L"导入失败", MB_OK | MB_ICONERROR);
    }
}

void ManagementWindow::OnBrowseSyncFolder() {
    win_utils::ComPtr<IFileOpenDialog> pDlg;
    HRESULT hr = CoCreateInstance(
        CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(pDlg.GetAddressOf())
    );
    if (FAILED(hr) || !pDlg) return;

    DWORD opts = 0;
    pDlg->GetOptions(&opts);
    pDlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    pDlg->SetTitle(L"选择跨设备自动同步目录 (如 OneDrive / Syncthing 目录)");

    if (SUCCEEDED(pDlg->Show(m_hWnd))) {
        win_utils::ComPtr<IShellItem> pItem;
        if (SUCCEEDED(pDlg->GetResult(pItem.GetAddressOf())) && pItem) {
            PWSTR pszPath = nullptr;
            if (SUCCEEDED(pItem->GetDisplayName(SIGDN_FILESYSPATH, &pszPath)) && pszPath) {
                m_syncFolderPath = pszPath;
                CoTaskMemFree(pszPath);
                SetWindowTextW(m_hEditSyncFolder, m_syncFolderPath.c_str());
                SetDirty(true);
            }
        }
    }
}

void ManagementWindow::OnSyncNow() {
    if (m_syncFolderPath.empty()) {
        MessageBoxW(m_hWnd, L"请先点击“选择”按钮设置跨设备同步目录。", L"提示", MB_OK | MB_ICONINFORMATION);
        return;
    }

    SyncSummary summary;
    if (Repository::Instance().SyncWithFolder(m_syncFolderPath, summary)) {
        RefreshAll();
        std::wstringstream ss;
        ss << L"同步目录互相同步完成：\n\n"
           << L"• 新增专注分类：" << summary.categoriesAdded << L" 个\n"
           << L"• 合并远程记录：" << summary.recordsAdded << L" 条\n"
           << L"• 自动去重跳过：" << summary.recordsSkipped << L" 条\n"
           << L"• 已导出本机最新快照";
        MessageBoxW(m_hWnd, ss.str().c_str(), L"同步成功", MB_OK | MB_ICONINFORMATION);
    } else {
        MessageBoxW(m_hWnd, L"同步失败：请检查同步目录是否存在且具备读写权限。", L"同步失败", MB_OK | MB_ICONERROR);
    }
}

void ManagementWindow::OnSaveSettings() {
    AppConfig config;
    Repository::Instance().LoadConfig(config);

    // 0. 校验全局快捷键语法
    wchar_t hkClockBuf[64] = {0};
    wchar_t hkPauseBuf[64] = {0};
    GetWindowTextW(m_hEditHotkeyClock, hkClockBuf, 64);
    GetWindowTextW(m_hEditHotkeyPause, hkPauseBuf, 64);

    utils::HotkeySpec clockSpec{};
    utils::HotkeySpec pauseSpec{};
    if (!utils::ParseHotkeySpec(utils::WideToUtf8(hkClockBuf), clockSpec) ||
        !utils::ParseHotkeySpec(utils::WideToUtf8(hkPauseBuf), pauseSpec)) {
        MessageBoxW(
            m_hWnd,
            L"全局快捷键格式无效。\n请使用类似 Ctrl+Alt+Y、Ctrl+Shift+P 的组合（至少包含一个修饰键和一个字母/数字键）。",
            L"保存失败",
            MB_OK | MB_ICONWARNING
        );
        return;
    }
    config.hotkeyToggleClock = utils::FormatHotkeySpec(clockSpec);
    config.hotkeyTogglePause = utils::FormatHotkeySpec(pauseSpec);
    if (config.hotkeyToggleClock == config.hotkeyTogglePause) {
        MessageBoxW(m_hWnd, L"两个全局快捷键不能相同。", L"保存失败", MB_OK | MB_ICONWARNING);
        return;
    }
    SetWindowTextW(m_hEditHotkeyClock, utils::Utf8ToWide(config.hotkeyToggleClock).c_str());
    SetWindowTextW(m_hEditHotkeyPause, utils::Utf8ToWide(config.hotkeyTogglePause).c_str());

    // 1. 待机显示模式
    config.showRealTimeWhenIdle = (SendMessage(m_hSegIdleMode, BM_GETCHECK, 0, 0) == 0);

    // 2. 透明度
    config.clockOpacityPercent = m_previewOpacity;

    // 3. 字体大小
    int fontIdx = static_cast<int>(SendMessage(m_hComboFontSize, CB_GETCURSEL, 0, 0));
    const int fontSizes[] = { 18, 22, 26, 32 };
    if (fontIdx >= 0 && fontIdx < 4) {
        config.clockFontSize = fontSizes[fontIdx];
    }

    // 4. 文字颜色
    int colorIdx = static_cast<int>(SendMessage(m_hComboTextColor, CB_GETCURSEL, 0, 0));
    const char* const colors[] = { "#0F172A", "#2563EB", "#39C5BB", "#EA580C", "#7C3AED", "#FFFFFF" };
    if (colorIdx >= 0 && colorIdx < 6) {
        config.clockTextColor = colors[colorIdx];
    }

    // 5. 保留当前窗口置顶状态（避免覆盖用户在右键菜单的切换）
    config.alwaysOnTop = FloatingClock::Instance().IsAlwaysOnTop();

    // 6. 休息、连播与多屏设置
    if (SendMessage(m_hSegBreakMode, BM_GETCHECK, 0, 0) == 0) {
        config.breakMode = BreakMode::Auto;
    } else {
        config.breakMode = BreakMode::Remind;
    }

    int breakIdx = static_cast<int>(SendMessage(m_hComboBreakMinutes, CB_GETCURSEL, 0, 0));
    const int breakSecs[] = { 180, 300, 600, 900, 1200 };
    if (breakIdx >= 0 && breakIdx < 5) {
        config.breakDurationSeconds = breakSecs[breakIdx];
    }
    config.autoLoopPomodoro = (SendMessage(m_hToggleAutoLoop, BM_GETCHECK, 0, 0) == BST_CHECKED);
    config.multiMonitorBreak = (SendMessage(m_hToggleMultiMonitor, BM_GETCHECK, 0, 0) == BST_CHECKED);
    config.syncFolderPath = m_syncFolderPath;

    config.customMediaPath = m_fullMediaPath;
    config.videoMuted = (SendMessage(m_hToggleVideoMuted, BM_GETCHECK, 0, 0) == BST_CHECKED);

    // 保持当前时钟实时坐标
    int curX, curY;
    FloatingClock::Instance().GetPosition(curX, curY);
    config.clockPosX = curX;
    config.clockPosY = curY;

    // 持久化保存
    Repository::Instance().SaveConfig(config);

    // 立即生效到桌面悬浮时钟与宿主热键/轮询节奏
    FloatingClock::Instance().ApplyConfig(config);
    if (m_onConfigSaved) {
        m_onConfigSaved(config);
    }

    SetDirty(false);
}

LRESULT CALLBACK ManagementWindow::WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    ManagementWindow* self = nullptr;
    if (uMsg == WM_NCCREATE) {
        auto cs = reinterpret_cast<CREATESTRUCT*>(lParam);
        self = reinterpret_cast<ManagementWindow*>(cs->lpCreateParams);
        SetWindowLongPtr(hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<ManagementWindow*>(GetWindowLongPtr(hWnd, GWLP_USERDATA));
    }

    if (self) {
        return self->HandleMessage(hWnd, uMsg, wParam, lParam);
    }
    return DefWindowProc(hWnd, uMsg, wParam, lParam);
}

LRESULT ManagementWindow::HandleMessage(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_LBUTTONDOWN: {
        POINT pt = { static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)) };
        if (pt.y < ScalePx(52)) {
            HWND hChild = ChildWindowFromPoint(hWnd, pt);
            if (hChild == hWnd || hChild == nullptr) {
                ReleaseCapture();
                SendMessageW(hWnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
                return 0;
            }
        }
        break;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;
        int navH = ScalePx(52);

        HDC memDC = CreateCompatibleDC(hdc);
        HBITMAP hBmp = CreateCompatibleBitmap(hdc, w, h);
        HGDIOBJ oldBmp = SelectObject(memDC, hBmp);

        // 1. 顶部白色导航栏背景 (0..navH)
        RECT rcNav = { 0, 0, w, navH };
        FillRect(memDC, &rcNav, reinterpret_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));

        // 2. 顶部左侧品牌文字 "⏱ 言律时钟" + "控制中心" 标签
        SetBkMode(memDC, TRANSPARENT);
        SelectObject(memDC, m_hFontBold.get());
        SetTextColor(memDC, RGB(15, 23, 42)); // Slate-900
        RECT rcBrand = { ScalePx(20), ScalePx(14), ScalePx(110), ScalePx(38) };
        DrawTextW(memDC, L"⏱ 言律时钟", -1, &rcBrand, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        RECT rcTag = { ScalePx(112), ScalePx(16), ScalePx(172), ScalePx(36) };
        HBRUSH hTagBr = CreateSolidBrush(RGB(241, 245, 249)); // #F1F5F9
        HPEN hTagPen = CreatePen(PS_SOLID, 1, RGB(226, 232, 240));
        HGDIOBJ oB = SelectObject(memDC, hTagBr);
        HGDIOBJ oP = SelectObject(memDC, hTagPen);
        RoundRect(memDC, rcTag.left, rcTag.top, rcTag.right, rcTag.bottom, ScalePx(6), ScalePx(6));
        SelectObject(memDC, oB);
        SelectObject(memDC, oP);
        DeleteObject(hTagBr);
        DeleteObject(hTagPen);

        SelectObject(memDC, m_hFontSub.get());
        SetTextColor(memDC, RGB(100, 116, 139)); // Slate-500
        DrawTextW(memDC, L"控制中心", -1, &rcTag, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        // 3. 导航栏底部分割线
        HPEN hPenLine = CreatePen(PS_SOLID, 1, RGB(226, 232, 240));
        HGDIOBJ oldP = SelectObject(memDC, hPenLine);
        MoveToEx(memDC, 0, navH - 1, nullptr);
        LineTo(memDC, w, navH - 1);
        SelectObject(memDC, oldP);
        DeleteObject(hPenLine);

        // 4. 下半部分浅灰背景 (navH..bottom)
        RECT rcBody = { 0, navH, w, h };
        HBRUSH hBodyBr = CreateSolidBrush(RGB(245, 246, 248));
        FillRect(memDC, &rcBody, hBodyBr);
        DeleteObject(hBodyBr);

        // 5. 整个无边框窗口外层 1px 圆角细边框
        HPEN hBorderPen = CreatePen(PS_SOLID, 1, RGB(226, 232, 240));
        HGDIOBJ oBorderP = SelectObject(memDC, hBorderPen);
        HGDIOBJ oBorderB = SelectObject(memDC, GetStockObject(NULL_BRUSH));
        RoundRect(memDC, 0, 0, w, h, ScalePx(16), ScalePx(16));
        SelectObject(memDC, oBorderP);
        SelectObject(memDC, oBorderB);
        DeleteObject(hBorderPen);

        BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);
        SelectObject(memDC, oldBmp);
        DeleteObject(hBmp);
        DeleteDC(memDC);

        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_MEASUREITEM: {
        auto mis = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
        if (mis && mis->CtlID == ID_LIST_CATEGORIES) {
            mis->itemHeight = 32;
            return TRUE;
        }
        break;
    }
    case WM_CTLCOLORDLG: {
        return reinterpret_cast<INT_PTR>(m_hBrushBg.get());
    }
    case WM_CTLCOLORSTATIC: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(30, 41, 59)); // Slate-800
        return reinterpret_cast<INT_PTR>(m_hBrushCard.get());
    }
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetTextColor(hdc, RGB(15, 23, 42)); // Slate-900
        SetBkColor(hdc, RGB(255, 255, 255));
        return reinterpret_cast<INT_PTR>(m_hBrushInput.get());
    }
    case WM_CTLCOLORBTN: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(30, 41, 59));
        return reinterpret_cast<INT_PTR>(m_hBrushCard.get());
    }
    case WM_HSCROLL: {
        // 透明度滑块变动
        if (reinterpret_cast<HWND>(lParam) == m_hSliderOpacity) {
            int pos = static_cast<int>(SendMessageW(m_hSliderOpacity, TBM_GETPOS, 0, 0));
            m_previewOpacity = pos;
            SetWindowTextW(m_hStaticOpacityVal, (std::to_wstring(pos) + L"%").c_str());
            SetDirty(true);
            UpdatePreview();
            return 0;
        }
        break;
    }
    case WM_DRAWITEM: {
        auto dis = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
        if (!dis) break;
        int id = static_cast<int>(dis->CtlID);
        HDC hdc = dis->hDC;
        RECT rc = dis->rcItem;

        if (id == ID_BTN_WIN_MIN) {
            bool isDown = (dis->itemState & ODS_SELECTED) != 0;
            if (isDown) {
                HBRUSH hBr = CreateSolidBrush(RGB(241, 245, 249));
                FillRect(hdc, &rc, hBr);
                DeleteObject(hBr);
            }
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, RGB(100, 116, 139));
            SelectObject(hdc, m_hFont.get());
            DrawTextW(hdc, L"—", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            return TRUE;
        } else if (id == ID_BTN_WIN_CLOSE) {
            bool isDown = (dis->itemState & ODS_SELECTED) != 0;
            if (isDown) {
                HBRUSH hBr = CreateSolidBrush(RGB(239, 68, 68));
                FillRect(hdc, &rc, hBr);
                DeleteObject(hBr);
            }
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, isDown ? RGB(255, 255, 255) : RGB(100, 116, 139));
            SelectObject(hdc, m_hFont.get());
            DrawTextW(hdc, L"✕", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            return TRUE;
        } else if (id == ID_TAB_STATS || id == ID_TAB_RECORDS || id == ID_TAB_SETTINGS) {
            bool isActive = (id == ID_TAB_STATS && m_currentTabIndex == 0) ||
                            (id == ID_TAB_RECORDS && m_currentTabIndex == 1) ||
                            (id == ID_TAB_SETTINGS && m_currentTabIndex == 2);

            HBRUSH hBr = reinterpret_cast<HBRUSH>(GetStockObject(WHITE_BRUSH));
            FillRect(hdc, &rc, hBr);

            if (isActive) {
                // 活动 Tab 底部 #4164DE 皇家蓝指示条
                RECT rcIndicator = { rc.left + 16, rc.bottom - 3, rc.right - 16, rc.bottom - 1 };
                HBRUSH hBrInd = CreateSolidBrush(RGB(65, 100, 222));
                FillRect(hdc, &rcIndicator, hBrInd);
                DeleteObject(hBrInd);
            }

            const wchar_t* title = L"";
            if (id == ID_TAB_STATS) title = L"学习看板";
            else if (id == ID_TAB_RECORDS) title = L"专注记录";
            else if (id == ID_TAB_SETTINGS) title = L"设置";

            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, isActive ? RGB(65, 100, 222) : RGB(100, 116, 139));
            SelectObject(hdc, isActive ? m_hFontBold.get() : m_hFont.get());
            DrawTextW(hdc, title, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            return TRUE;
        } else if (id == ID_LIST_CATEGORIES) {
            bool isSel = (dis->itemState & ODS_SELECTED) != 0;
            COLORREF bgCol = isSel ? RGB(238, 242, 255) : RGB(255, 255, 255);
            HBRUSH hBr = CreateSolidBrush(bgCol);
            FillRect(hdc, &rc, hBr);
            DeleteObject(hBr);

            if (isSel) {
                HPEN hSelPen = CreatePen(PS_SOLID, 1, RGB(199, 210, 254)); // #C7D2FE
                HGDIOBJ oldP = SelectObject(hdc, hSelPen);
                HGDIOBJ oldB = SelectObject(hdc, GetStockObject(NULL_BRUSH));
                RoundRect(hdc, rc.left + 2, rc.top + 2, rc.right - 2, rc.bottom - 2, 6, 6);
                SelectObject(hdc, oldP);
                SelectObject(hdc, oldB);
                DeleteObject(hSelPen);
            }

            wchar_t itemText[64] = { 0 };
            SendMessageW(dis->hwndItem, LB_GETTEXT, dis->itemID, reinterpret_cast<LPARAM>(itemText));

            SetBkMode(hdc, TRANSPARENT);
            if (dis->itemID == 0) { // 未分类
                SelectObject(hdc, m_hFontBold.get());
                SetTextColor(hdc, isSel ? RGB(65, 100, 222) : RGB(15, 23, 42));
                RECT rcName = { rc.left + 12, rc.top, rc.left + 72, rc.bottom };
                DrawTextW(hdc, itemText, -1, &rcName, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

                SelectObject(hdc, m_hFontSub.get());
                SetTextColor(hdc, RGB(100, 116, 139));
                RECT rcDef = { rc.left + 76, rc.top, rc.left + 150, rc.bottom };
                DrawTextW(hdc, L"默认类别", -1, &rcDef, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

                SetTextColor(hdc, RGB(148, 163, 184));
                RECT rcLock = { rc.right - 80, rc.top, rc.right - 12, rc.bottom };
                DrawTextW(hdc, L"不可删除", -1, &rcLock, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            } else {
                SelectObject(hdc, m_hFont.get());
                SetTextColor(hdc, isSel ? RGB(65, 100, 222) : RGB(30, 41, 59));
                RECT rcName = { rc.left + 12, rc.top, rc.right - 12, rc.bottom };
                DrawTextW(hdc, itemText, -1, &rcName, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            }
            return TRUE;
        } else if (id == ID_BTN_SAVE_SETTINGS) {
            // 唯一高强调保存按钮：#4164DE 皇家蓝，纯白文字，8px 圆角
            bool isDown = (dis->itemState & ODS_SELECTED) != 0;
            COLORREF bgCol = isDown ? RGB(42, 69, 168) : RGB(65, 100, 222);
            HBRUSH hBr = CreateSolidBrush(bgCol);
            HPEN hPen = CreatePen(PS_SOLID, 1, bgCol);
            HGDIOBJ oldBr = SelectObject(hdc, hBr);
            HGDIOBJ oldPen = SelectObject(hdc, hPen);
            RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 8, 8);
            SelectObject(hdc, oldBr);
            SelectObject(hdc, oldPen);
            DeleteObject(hBr);
            DeleteObject(hPen);

            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, RGB(255, 255, 255));
            SelectObject(hdc, m_hFontBold.get());
            DrawTextW(hdc, L"保存并应用", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            return TRUE;
        } else if (id == ID_BTN_CHANGE_CAT || id == ID_BTN_ADD_CAT || id == ID_BTN_RENAME_CAT || 
                   id == ID_BTN_BROWSE_MEDIA || id == ID_BTN_CHECK_UPDATE || id == ID_BTN_OPEN_DATA_DIR ||
                   id == ID_BTN_EXPORT_DATA || id == ID_BTN_IMPORT_MERGE ||
                   id == ID_BTN_BROWSE_SYNC || id == ID_BTN_SYNC_NOW) {
            bool isDown = (dis->itemState & ODS_SELECTED) != 0;
            COLORREF bgCol = isDown ? RGB(241, 245, 249) : RGB(255, 255, 255);
            COLORREF borderCol = isDown ? RGB(148, 163, 184) : RGB(226, 232, 240);
            HBRUSH hBr = CreateSolidBrush(bgCol);
            HPEN hPen = CreatePen(PS_SOLID, 1, borderCol);
            HGDIOBJ oldBr = SelectObject(hdc, hBr);
            HGDIOBJ oldPen = SelectObject(hdc, hPen);
            RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 6, 6);
            SelectObject(hdc, oldBr);
            SelectObject(hdc, oldPen);
            DeleteObject(hBr);
            DeleteObject(hPen);

            wchar_t btnText[64] = {0};
            GetWindowTextW(dis->hwndItem, btnText, 64);
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, RGB(51, 65, 85));
            SelectObject(hdc, m_hFont.get());
            DrawTextW(hdc, btnText, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            return TRUE;
        } else if (id == ID_BTN_DELETE_RECORD || id == ID_BTN_DELETE_CAT) {
            bool isDisabled = (dis->itemState & ODS_DISABLED) != 0;
            bool isDown = (dis->itemState & ODS_SELECTED) != 0;

            COLORREF bgCol = isDisabled ? RGB(248, 250, 252) : (isDown ? RGB(254, 242, 242) : RGB(255, 255, 255));
            COLORREF borderCol = isDisabled ? RGB(226, 232, 240) : (isDown ? RGB(248, 113, 113) : RGB(254, 202, 202));
            COLORREF textCol = isDisabled ? RGB(148, 163, 184) : RGB(220, 38, 38);

            HBRUSH hBr = CreateSolidBrush(bgCol);
            HPEN hPen = CreatePen(PS_SOLID, 1, borderCol);
            HGDIOBJ oldBr = SelectObject(hdc, hBr);
            HGDIOBJ oldPen = SelectObject(hdc, hPen);
            RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 6, 6);
            SelectObject(hdc, oldBr);
            SelectObject(hdc, oldPen);
            DeleteObject(hBr);
            DeleteObject(hPen);

            wchar_t btnText[64] = {0};
            GetWindowTextW(dis->hwndItem, btnText, 64);
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, textCol);
            SelectObject(hdc, m_hFont.get());
            DrawTextW(hdc, btnText, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            return TRUE;
        }
        break;
    }
    case WM_COMMAND: {
        WORD id = LOWORD(wParam);
        WORD code = HIWORD(wParam);

        if (id == ID_BTN_WIN_MIN) {
            ShowWindow(m_hWnd, SW_MINIMIZE);
            return 0;
        } else if (id == ID_BTN_WIN_CLOSE) {
            Hide();
            return 0;
        } else if (id == ID_TAB_STATS) {
            SwitchTab(0);
            return 0;
        } else if (id == ID_TAB_RECORDS) {
            SwitchTab(1);
            return 0;
        } else if (id == ID_TAB_SETTINGS) {
            SwitchTab(2);
            return 0;
        } else if (id == ID_COMBO_FILTER && code == CBN_SELCHANGE) {
            int sel = static_cast<int>(SendMessage(m_hComboFilter, CB_GETCURSEL, 0, 0));
            if (sel <= 0 || sel > static_cast<int>(m_cachedCategories.size())) {
                m_selectedFilterCategoryId = 0;
            } else {
                m_selectedFilterCategoryId = m_cachedCategories[sel - 1].id;
            }
            RefreshRecords();
            return 0;
        } else if (id == ID_SEG_IDLE_MODE) {
            m_previewShowRealTime = (SendMessage(m_hSegIdleMode, BM_GETCHECK, 0, 0) == 0);
            SetDirty(true);
            UpdatePreview();
            return 0;
        } else if (id == ID_SEG_BREAK_MODE || id == ID_TOGGLE_VIDEO_MUTED ||
                   id == ID_TOGGLE_AUTO_LOOP || id == ID_TOGGLE_MULTI_MONITOR) {
            SetDirty(true);
            return 0;
        } else if ((id == ID_COMBO_BREAK_MINUTES && code == CBN_SELCHANGE) ||
                   ((id == ID_EDIT_HOTKEY_CLOCK || id == ID_EDIT_HOTKEY_PAUSE) && code == EN_CHANGE)) {
            if (!m_isRefreshingSettings) {
                SetDirty(true);
            }
            return 0;
        } else if (id == ID_COMBO_FONT_SIZE && code == CBN_SELCHANGE) {
            int sel = static_cast<int>(SendMessage(m_hComboFontSize, CB_GETCURSEL, 0, 0));
            const int sizes[] = { 18, 22, 26, 32 };
            if (sel >= 0 && sel < 4) m_previewFontSize = sizes[sel];
            SetDirty(true);
            UpdatePreview();
            return 0;
        } else if (id == ID_COMBO_TEXT_COLOR && code == CBN_SELCHANGE) {
            int sel = static_cast<int>(SendMessage(m_hComboTextColor, CB_GETCURSEL, 0, 0));
            const char* const colors[] = { "#0F172A", "#2563EB", "#39C5BB", "#EA580C", "#7C3AED", "#FFFFFF" };
            if (sel >= 0 && sel < 6) m_previewTextColorHex = colors[sel];
            SetDirty(true);
            UpdatePreview();
            return 0;
        } else if (id == ID_LIST_CATEGORIES && code == LBN_SELCHANGE) {
            int sel = static_cast<int>(SendMessage(m_hListCategories, LB_GETCURSEL, 0, 0));
            if (sel >= 0 && sel < static_cast<int>(m_cachedCategories.size())) {
                const auto& cat = m_cachedCategories[sel];
                if (cat.id == 1) {
                    // 默认“未分类”：不可重命名、不可删除
                    SetWindowTextW(m_hEditNewCat, L"");
                    EnableWindow(m_hBtnRenameCat, FALSE);
                    EnableWindow(m_hBtnDeleteCat, FALSE);
                } else {
                    SetWindowTextW(m_hEditNewCat, cat.name.c_str());
                    EnableWindow(m_hBtnRenameCat, TRUE);
                    EnableWindow(m_hBtnDeleteCat, TRUE);
                }
            }
            return 0;
        } else if (id == ID_BTN_EXPORT_DATA) {
            OnExportData();
            return 0;
        } else if (id == ID_BTN_IMPORT_MERGE) {
            OnImportMerge();
            return 0;
        } else if (id == ID_BTN_CHANGE_CAT) {
            OnChangeRecordCategory();
            return 0;
        } else if (id == ID_BTN_DELETE_RECORD) {
            OnDeleteRecord();
            return 0;
        } else if (id == ID_BTN_ADD_CAT) {
            OnAddCategory();
            return 0;
        } else if (id == ID_BTN_RENAME_CAT) {
            OnRenameCategory();
            return 0;
        } else if (id == ID_BTN_DELETE_CAT) {
            OnDeleteCategory();
            return 0;
        } else if (id == ID_BTN_BROWSE_MEDIA) {
            OnBrowseMedia();
            return 0;
        } else if (id == ID_BTN_BROWSE_SYNC) {
            OnBrowseSyncFolder();
            return 0;
        } else if (id == ID_BTN_SYNC_NOW) {
            OnSyncNow();
            return 0;
        } else if (id == ID_BTN_SAVE_SETTINGS) {
            OnSaveSettings();
            return 0;
        } else if (id == ID_BTN_CHECK_UPDATE) {
            Updater::CheckForUpdatesAsync(m_hWnd, false);
            return 0;
        } else if (id == ID_BTN_OPEN_DATA_DIR) {
            Updater::OpenDataDirectory(m_hWnd);
            return 0;
        }
        break;
    }
    case WM_CLOSE: {
        Hide();
        return 0;
    }
    }
    return DefWindowProc(hWnd, uMsg, wParam, lParam);
}

} // namespace yanlv
