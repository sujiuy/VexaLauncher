#pragma once
#include <functional>
#include <string>
#include <utility>
#include <winrt/Windows.System.h>
#include "Services/WindowMessageHook.h"

namespace VexaLauncher::Services
{
    class HotkeyService
    {
    public:
        explicit HotkeyService(WindowMessageHook& hook);
        ~HotkeyService();

        std::function<void()> OnHotkeyPressed;

        std::pair<bool, std::wstring> ApplyPreset(const std::wstring& hotkeyText);
        void Unregister();

        static bool TryParseHotkey(const std::wstring& input, UINT& modifiers, UINT& vk, std::wstring& normalized);
        static bool IsModifierKey(winrt::Windows::System::VirtualKey key);
        static std::wstring FormatFromVirtualKey(winrt::Windows::System::VirtualKey key, bool ctrl, bool alt, bool shift, bool win);

    private:
        static std::wstring FormatHotkey(UINT mods, const std::wstring& keyLabel);
        static bool TryResolveVirtualKey(const std::wstring& token, UINT& vk, std::wstring& display);
        static std::wstring VirtualKeyToDisplayName(UINT vk);

        WindowMessageHook& m_hook;
        int m_hookToken{ 0 };
        bool m_isRegistered{ false };
    };
}
