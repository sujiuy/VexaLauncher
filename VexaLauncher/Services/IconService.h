#pragma once
#include <mutex>
#include <string>
#include <unordered_map>

namespace VexaLauncher::Services
{
    class IconService
    {
    public:
        explicit IconService(const std::wstring& dataDirectory);

        // Thread-safe synchronous extraction & PNG disk caching. Call from worker thread or fast cached hit.
        std::wstring GetOrExtractIconPng(const std::wstring& targetPath, const std::wstring& customIconPath);

    private:
        std::wstring ResolveBestIconSource(const std::wstring& targetPath, const std::wstring& customIconPath) const;
        std::wstring ComputeCacheKey(const std::wstring& sourcePath) const;
        static HICON TryGetHighResShellIcon(const std::wstring& path);
        static bool SaveHIconAsPng(HICON hIcon, const std::wstring& outPngPath);

        std::wstring m_cacheDir;
        std::mutex m_mutex;
        std::unordered_map<std::wstring, std::wstring> m_index;
    };
}
