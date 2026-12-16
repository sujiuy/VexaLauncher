#pragma once
#include <functional>
#include <vector>
#include <windows.h>

namespace VexaLauncher::Services
{
    class WindowMessageHook
    {
    public:
        using Handler = std::function<bool(UINT, WPARAM, LPARAM)>;

        explicit WindowMessageHook(HWND hwnd);
        ~WindowMessageHook();

        WindowMessageHook(const WindowMessageHook&) = delete;
        WindowMessageHook& operator=(const WindowMessageHook&) = delete;

        HWND Hwnd() const { return m_hwnd; }
        int AddHandler(Handler handler);
        void RemoveHandler(int token);
        void Detach();

    private:
        static LRESULT CALLBACK SubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData);

        HWND m_hwnd{ nullptr };
        int m_nextToken{ 1 };
        std::vector<std::pair<int, Handler>> m_handlers;
    };
}
