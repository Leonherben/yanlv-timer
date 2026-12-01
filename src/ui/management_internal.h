#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include <cstdint>

namespace yanlv {
namespace management_detail {

inline const wchar_t* const MANAGEMENT_WINDOW_CLASS = L"YanlvManagementWindowClass";
inline const wchar_t* const TAB_PANEL_CLASS = L"YanlvTabPanelClass";
inline const wchar_t* const CLOCK_PREVIEW_CLASS = L"YanlvClockPreviewClass";
inline const wchar_t* const STATS_CHART_CLASS = L"YanlvStatsChartClass";
inline const wchar_t* const SEGMENTED_CONTROL_CLASS = L"YanlvSegmentedControlClass";
inline const wchar_t* const SLIDER_CONTROL_CLASS = L"YanlvSliderClass";
inline const wchar_t* const TOGGLE_SWITCH_CLASS = L"YanlvToggleSwitchClass";

enum ControlId {
    ID_TAB_STATS = 3001,
    ID_TAB_RECORDS,
    ID_TAB_SETTINGS,
    ID_COMBO_FILTER,
    ID_LIST_RECORDS,
    ID_BTN_CHANGE_CAT,
    ID_BTN_DELETE_RECORD,
    ID_BTN_EXPORT_DATA,
    ID_BTN_IMPORT_MERGE,
    ID_LIST_CATEGORIES,
    ID_EDIT_NEW_CAT,
    ID_BTN_ADD_CAT,
    ID_BTN_RENAME_CAT,
    ID_BTN_DELETE_CAT,
    ID_SEG_IDLE_MODE,
    ID_SLIDER_OPACITY,
    ID_COMBO_FONT_SIZE,
    ID_COMBO_TEXT_COLOR,
    ID_SEG_BREAK_MODE,
    ID_COMBO_BREAK_MINUTES,
    ID_TOGGLE_AUTO_LOOP,
    ID_TOGGLE_MULTI_MONITOR,
    ID_EDIT_HOTKEY_CLOCK,
    ID_EDIT_HOTKEY_PAUSE,
    ID_EDIT_MEDIA_PATH,
    ID_BTN_BROWSE_MEDIA,
    ID_TOGGLE_VIDEO_MUTED,
    ID_EDIT_SYNC_FOLDER,
    ID_BTN_BROWSE_SYNC,
    ID_BTN_SYNC_NOW,
    ID_BTN_SAVE_SETTINGS,
    ID_BTN_CHECK_UPDATE,
    ID_BTN_OPEN_DATA_DIR,
    ID_CLOCK_PREVIEW,
    ID_STATS_CHART,
    ID_BTN_WIN_MIN,
    ID_BTN_WIN_CLOSE
};

std::wstring FormatDuration(int64_t seconds);
std::wstring FormatTimestamp(int64_t timestamp);
COLORREF ParseHexColor(const std::string& hex);

void InstallCueEditSubclass(HWND hEdit);
LRESULT CALLBACK SegmentedControlProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
LRESULT CALLBACK SliderProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
LRESULT CALLBACK ToggleSwitchProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
LRESULT CALLBACK TabPanelProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

} // namespace management_detail
} // namespace yanlv
