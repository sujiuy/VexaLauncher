#include "pch.h"
#include "Services/HotkeyService.h"
#include "Helpers/Win32Utils.h"

using winrt::Windows::System::VirtualKey;

namespace VexaLauncher::Services
{
    namespace
    {
        constexpr int HotkeyId = 0x5645;
    }

    HotkeyService::HotkeyService(WindowMessageHook& hook) : m_hook(hook)
    {
        m_hookToken = m_hook.AddHandler([this](UINT msg, WPARAM wParam, LPARAM) -> bool
        {
            if (msg == WM_HOTKEY && static_cast<int>(wParam) == HotkeyId)
            {
                if (OnHotkeyPressed) OnHotkeyPressed();
                return true;
            }
            return false;
        });
    }

    HotkeyService::~HotkeyService()
    {
        m_hook.RemoveHandler(m_hookToken);
        Unregister();
    }

    std::pair<bool, std::wstring> HotkeyService::ApplyPreset(const std::wstring& hotkeyText)
    {
        Unregister();
        auto trimmed = Helpers::Trim(hotkeyText);
        if (trimmed.empty() || Helpers::EqualsIgnoreCase(trimmed, L"None"))
            return { true, L"已关闭全局呼出快捷键。" };

        UINT mods = 0, vk = 0;
        std::wstring normalized;
        if (!TryParseHotkey(trimmed, mods, vk, normalized))
            return { false, L"无法识别的快捷键格式：" + trimmed };

        m_isRegistered = RegisterHotKey(m_hook.Hwnd(), HotkeyId, mods | MOD_NOREPEAT, vk) != 0;
        return m_isRegistered
            ? std::make_pair(true, L"全局快捷键已生效：" + normalized)
            : std::make_pair(false, L"快捷键「" + normalized + L"」已被系统或其他程序占用，请更换其他按键。");
    }

    void HotkeyService::Unregister()
    {
        if (m_isRegistered && m_hook.Hwnd())
        {
            UnregisterHotKey(m_hook.Hwnd(), HotkeyId);
            m_isRegistered = false;
        }
    }

    bool HotkeyService::TryParseHotkey(const std::wstring& input, UINT& modifiers, UINT& vk, std::wstring& normalized)
    {
        modifiers = 0;
        vk = 0;
        normalized.clear();

        std::wstring mainToken;
        size_t start = 0;
        while (start <= input.size())
        {
            size_t pos = input.find(L'+', start);
            std::wstring part = Helpers::Trim(pos == std::wstring::npos ? input.substr(start) : input.substr(start, pos - start));
            if (!part.empty())
            {
                if (Helpers::EqualsIgnoreCase(part, L"Ctrl") || Helpers::EqualsIgnoreCase(part, L"Control")) modifiers |= MOD_CONTROL;
                else if (Helpers::EqualsIgnoreCase(part, L"Alt")) modifiers |= MOD_ALT;
                else if (Helpers::EqualsIgnoreCase(part, L"Shift")) modifiers |= MOD_SHIFT;
                else if (Helpers::EqualsIgnoreCase(part, L"Win") || Helpers::EqualsIgnoreCase(part, L"Windows")) modifiers |= MOD_WIN;
                else mainToken = part;
            }
            if (pos == std::wstring::npos) break;
            start = pos + 1;
        }

        std::wstring keyLabel;
        if (mainToken.empty() || !TryResolveVirtualKey(mainToken, vk, keyLabel)) return false;
        normalized = FormatHotkey(modifiers, keyLabel);
        return true;
    }

    bool HotkeyService::IsModifierKey(VirtualKey key)
    {
        return key == VirtualKey::Control || key == VirtualKey::LeftControl || key == VirtualKey::RightControl
            || key == VirtualKey::Menu || key == VirtualKey::LeftMenu || key == VirtualKey::RightMenu
            || key == VirtualKey::Shift || key == VirtualKey::LeftShift || key == VirtualKey::RightShift
            || key == VirtualKey::LeftWindows || key == VirtualKey::RightWindows;
    }

    std::wstring HotkeyService::FormatFromVirtualKey(VirtualKey key, bool ctrl, bool alt, bool shift, bool win)
    {
        if (IsModifierKey(key) || key == VirtualKey::None || key == VirtualKey::Escape) return {};
        UINT vk = static_cast<UINT>(key);
        auto label = VirtualKeyToDisplayName(vk);
        if (label.empty()) return {};

        UINT mods = 0;
        if (ctrl) mods |= MOD_CONTROL;
        if (alt) mods |= MOD_ALT;
        if (shift) mods |= MOD_SHIFT;
        if (win) mods |= MOD_WIN;
        return FormatHotkey(mods, label);
    }

    std::wstring HotkeyService::FormatHotkey(UINT mods, const std::wstring& keyLabel)
    {
        std::wstring out;
        auto add = [&](const wchar_t* s) { if (!out.empty()) out += L"+"; out += s; };
        if (mods & MOD_CONTROL) add(L"Ctrl");
        if (mods & MOD_ALT) add(L"Alt");
        if (mods & MOD_SHIFT) add(L"Shift");
        if (mods & MOD_WIN) add(L"Win");
        add(keyLabel.c_str());
        return out;
    }

    bool HotkeyService::TryResolveVirtualKey(const std::wstring& token, UINT& vk, std::wstring& display)
    {
        if (token.size() == 1)
        {
            wchar_t ch = towupper(token[0]);
            if ((ch >= L'A' && ch <= L'Z') || (ch >= L'0' && ch <= L'9'))
            {
                vk = static_cast<UINT>(ch);
                display = std::wstring(1, ch);
                return true;
            }
        }

        static const std::pair<const wchar_t*, std::pair<UINT, const wchar_t*>> kSpecial[] = {
            { L"space", { VK_SPACE, L"Space" } }, { L"tab", { VK_TAB, L"Tab" } },
            { L"insert", { VK_INSERT, L"Insert" } }, { L"ins", { VK_INSERT, L"Insert" } },
            { L"delete", { VK_DELETE, L"Delete" } }, { L"del", { VK_DELETE, L"Delete" } },
            { L"home", { VK_HOME, L"Home" } }, { L"end", { VK_END, L"End" } },
            { L"pageup", { VK_PRIOR, L"PageUp" } }, { L"pgup", { VK_PRIOR, L"PageUp" } },
            { L"pagedown", { VK_NEXT, L"PageDown" } }, { L"pgdn", { VK_NEXT, L"PageDown" } },
            { L"pause", { VK_PAUSE, L"Pause" } }, { L"scroll", { VK_SCROLL, L"ScrollLock" } },
            { L"scrolllock", { VK_SCROLL, L"ScrollLock" } }, { L"capslock", { VK_CAPITAL, L"CapsLock" } },
            { L"caps", { VK_CAPITAL, L"CapsLock" } },
            { L"`", { VK_OEM_3, L"`" } }, { L"~", { VK_OEM_3, L"`" } }, { L"oem3", { VK_OEM_3, L"`" } },
            { L"-", { VK_OEM_MINUS, L"-" } }, { L"=", { VK_OEM_PLUS, L"=" } },
            { L"[", { VK_OEM_4, L"[" } }, { L"]", { VK_OEM_6, L"]" } },
            { L"\\", { VK_OEM_5, L"\\" } }, { L";", { VK_OEM_1, L";" } },
            { L"'", { VK_OEM_7, L"'" } }, { L",", { VK_OEM_COMMA, L"," } },
            { L".", { VK_OEM_PERIOD, L"." } }, { L"/", { VK_OEM_2, L"/" } },
        };

        auto low = Helpers::ToLower(token);
        for (const auto& [k, val] : kSpecial)
        {
            if (low == k) { vk = val.first; display = val.second; return true; }
        }

        if (low.size() >= 2 && low[0] == L'f')
        {
            try
            {
                int n = std::stoi(low.substr(1));
                if (n >= 1 && n <= 24) { vk = 0x6F + static_cast<UINT>(n); display = L"F" + std::to_wstring(n); return true; }
            }
            catch (...) {}
        }
        if (low.starts_with(L"numpad") && low.size() == 7 && iswdigit(low[6]))
        {
            int n = low[6] - L'0';
            vk = VK_NUMPAD0 + static_cast<UINT>(n);
            display = L"NumPad" + std::to_wstring(n);
            return true;
        }
        return false;
    }

    std::wstring HotkeyService::VirtualKeyToDisplayName(UINT vk)
    {
        if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::wstring(1, static_cast<wchar_t>(vk));
        if (vk >= VK_F1 && vk <= VK_F24) return L"F" + std::to_wstring(vk - VK_F1 + 1);
        if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return L"NumPad" + std::to_wstring(vk - VK_NUMPAD0);
        switch (vk)
        {
        case VK_SPACE: return L"Space";
        case VK_TAB: return L"Tab";
        case VK_INSERT: return L"Insert";
        case VK_DELETE: return L"Delete";
        case VK_HOME: return L"Home";
        case VK_END: return L"End";
        case VK_PRIOR: return L"PageUp";
        case VK_NEXT: return L"PageDown";
        case VK_PAUSE: return L"Pause";
        case VK_SCROLL: return L"ScrollLock";
        case VK_CAPITAL: return L"CapsLock";
        case VK_OEM_3: return L"`";
        case VK_OEM_MINUS: return L"-";
        case VK_OEM_PLUS: return L"=";
        case VK_OEM_4: return L"[";
        case VK_OEM_6: return L"]";
        case VK_OEM_5: return L"\\";
        case VK_OEM_1: return L";";
        case VK_OEM_7: return L"'";
        case VK_OEM_COMMA: return L",";
        case VK_OEM_PERIOD: return L".";
        case VK_OEM_2: return L"/";
        default: return {};
        }
    }
}
