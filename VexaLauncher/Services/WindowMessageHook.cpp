#include "pch.h"
#include "Services/WindowMessageHook.h"

namespace VexaLauncher::Services
{
    namespace
    {
        constexpr UINT_PTR SubclassId = 0x56455841;
    }

    WindowMessageHook::WindowMessageHook(HWND hwnd) : m_hwnd(hwnd)
    {
        if (m_hwnd)
        {
            SetWindowSubclass(m_hwnd, &WindowMessageHook::SubclassProc, SubclassId, reinterpret_cast<DWORD_PTR>(this));
        }
    }

    WindowMessageHook::~WindowMessageHook()
    {
        Detach();
    }

    int WindowMessageHook::AddHandler(Handler handler)
    {
        int token = m_nextToken++;
        m_handlers.emplace_back(token, std::move(handler));
        return token;
    }

    void WindowMessageHook::RemoveHandler(int token)
    {
        std::erase_if(m_handlers, [token](const auto& pair) { return pair.first == token; });
    }

    void WindowMessageHook::Detach()
    {
        if (m_hwnd)
        {
            RemoveWindowSubclass(m_hwnd, &WindowMessageHook::SubclassProc, SubclassId);
            m_hwnd = nullptr;
        }
        m_handlers.clear();
    }

    LRESULT CALLBACK WindowMessageHook::SubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR dwRefData)
    {
        if (auto* self = reinterpret_cast<WindowMessageHook*>(dwRefData))
        {
            auto snapshot = self->m_handlers;
            for (auto& [_, fn] : snapshot)
            {
                if (fn && fn(msg, wParam, lParam)) return 0;
            }
        }
        return DefSubclassProc(hwnd, msg, wParam, lParam);
    }
}
