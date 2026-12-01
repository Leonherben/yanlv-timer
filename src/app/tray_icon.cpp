#include "src/app/tray_icon.h"
#include "src/app/resource.h"

namespace yanlv {

TrayIcon& TrayIcon::Instance() {
    static TrayIcon instance;
    return instance;
}

TrayIcon::TrayIcon() = default;

TrayIcon::~TrayIcon() {
    Remove();
}

bool TrayIcon::Initialize(HWND hCallbackWnd, UINT uCallbackMsg) {
    if (m_installed) return true;

    ZeroMemory(&m_nid, sizeof(m_nid));
    m_nid.cbSize = sizeof(NOTIFYICONDATAW);
    m_nid.hWnd = hCallbackWnd;
    m_nid.uID = 100;
    m_nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    m_nid.uCallbackMessage = uCallbackMsg;
    
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    HICON hAppIcon = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APP_ICON));
    m_nid.hIcon = hAppIcon ? hAppIcon : LoadIcon(nullptr, IDI_APPLICATION);
    wcscpy_s(m_nid.szTip, L"言律时钟 - 待开始");

    m_installed = Shell_NotifyIconW(NIM_ADD, &m_nid);
    return m_installed;
}

void TrayIcon::Remove() {
    if (m_installed) {
        Shell_NotifyIconW(NIM_DELETE, &m_nid);
        m_installed = false;
    }
}

void TrayIcon::UpdateTooltip(const std::wstring& tooltip) {
    if (!m_installed || tooltip == m_lastTooltip) return;
    m_lastTooltip = tooltip;
    wcscpy_s(m_nid.szTip, tooltip.c_str());
    m_nid.uFlags = NIF_TIP;
    Shell_NotifyIconW(NIM_MODIFY, &m_nid);
}

void TrayIcon::ShowNotification(const std::wstring& title, const std::wstring& message) {
    if (!m_installed) return;

    NOTIFYICONDATAW nid = m_nid;
    nid.uFlags = NIF_INFO;
    nid.dwInfoFlags = NIIF_INFO | NIIF_NOSOUND;
    wcsncpy_s(nid.szInfoTitle, title.c_str(), _TRUNCATE);
    wcsncpy_s(nid.szInfo, message.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

} // namespace yanlv
