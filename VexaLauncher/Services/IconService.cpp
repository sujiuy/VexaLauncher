#include "pch.h"
#include "Services/IconService.h"
#include "Helpers/Win32Utils.h"

namespace fs = std::filesystem;

namespace VexaLauncher::Services
{
    namespace
    {
        // Standard GDI+ PNG encoder CLSID
        constexpr CLSID kPngEncoderClsid = { 0x557cf406, 0x1a04, 0x11d3, { 0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e } };
    }

    IconService::IconService(const std::wstring& dataDirectory)
    {
        m_cacheDir = (fs::path(dataDirectory) / L"Icons").wstring();
        std::error_code ec;
        fs::create_directories(m_cacheDir, ec);
    }

    std::wstring IconService::ResolveBestIconSource(const std::wstring& targetPath, const std::wstring& customIconPath) const
    {
        std::error_code ec;
        if (!customIconPath.empty())
        {
            auto custom = Helpers::ExpandEnvVars(Helpers::TrimQuotes(customIconPath));
            if (fs::exists(custom, ec)) return custom;
        }
        if (targetPath.empty()) return {};
        auto resolved = Helpers::ResolveExecutablePath(targetPath);
        if (!resolved.empty() && fs::exists(resolved, ec)) return resolved;
        return {};
    }

    std::wstring IconService::ComputeCacheKey(const std::wstring& sourcePath) const
    {
        std::error_code ec;
        int64_t stamp = 0;
        if (fs::is_regular_file(sourcePath, ec))
        {
            auto wt = fs::last_write_time(sourcePath, ec);
            if (!ec) stamp = wt.time_since_epoch().count();
        }
        auto keyInput = Helpers::ToLower(sourcePath) + L"|" + std::to_wstring(stamp);
        uint64_t h1 = Helpers::Fnv1a64(keyInput);
        uint64_t h2 = Helpers::Fnv1a64(keyInput + L"#vexa");
        wchar_t buf[36]{};
        swprintf_s(buf, L"%016llx%08x", h1, static_cast<uint32_t>(h2));
        return buf;
    }

    std::wstring IconService::GetOrExtractIconPng(const std::wstring& targetPath, const std::wstring& customIconPath)
    {
        auto src = ResolveBestIconSource(targetPath, customIconPath);
        if (src.empty()) return {};

        std::error_code ec;
        auto ext = Helpers::ToLower(fs::path(src).extension().wstring());
        if (fs::is_regular_file(src, ec) && (ext == L".png" || ext == L".jpg" || ext == L".jpeg" || ext == L".bmp"))
            return src;

        auto keyLow = Helpers::ToLower(src);
        {
            std::lock_guard lock(m_mutex);
            if (auto it = m_index.find(keyLow); it != m_index.end())
            {
                if (it->second.empty() || fs::exists(it->second, ec)) return it->second;
            }
        }

        auto cachedFile = (fs::path(m_cacheDir) / (ComputeCacheKey(src) + L".png")).wstring();
        if (fs::exists(cachedFile, ec) && fs::file_size(cachedFile, ec) > 0)
        {
            std::lock_guard lock(m_mutex);
            m_index[keyLow] = cachedFile;
            return cachedFile;
        }

        bool comInit = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
        HICON hIcon = TryGetHighResShellIcon(src);
        bool ok = false;
        if (hIcon)
        {
            auto tmp = cachedFile + L"." + Helpers::NewGuidHex() + L".tmp";
            ok = SaveHIconAsPng(hIcon, tmp);
            DestroyIcon(hIcon);
            if (ok) MoveFileExW(tmp.c_str(), cachedFile.c_str(), MOVEFILE_REPLACE_EXISTING);
            else DeleteFileW(tmp.c_str());
        }
        if (comInit) CoUninitialize();

        std::wstring result = ok ? cachedFile : std::wstring{};
        {
            std::lock_guard lock(m_mutex);
            m_index[keyLow] = result;
        }
        return result;
    }

    HICON IconService::TryGetHighResShellIcon(const std::wstring& path)
    {
        SHFILEINFOW shfi{};
        if (SHGetFileInfoW(path.c_str(), 0, &shfi, sizeof(shfi), SHGFI_SYSICONINDEX))
        {
            for (int listSize : { SHIL_EXTRALARGE, SHIL_LARGE })
            {
                IImageList* imgList = nullptr;
                if (SUCCEEDED(SHGetImageList(listSize, IID_PPV_ARGS(&imgList))) && imgList)
                {
                    HICON hIcon = nullptr;
                    HRESULT hr = imgList->GetIcon(shfi.iIcon, ILD_TRANSPARENT, &hIcon);
                    imgList->Release();
                    if (SUCCEEDED(hr) && hIcon) return hIcon;
                }
            }
        }

        SHFILEINFOW fb{};
        if (SHGetFileInfoW(path.c_str(), 0, &fb, sizeof(fb), SHGFI_ICON | SHGFI_LARGEICON) && fb.hIcon)
            return fb.hIcon;

        HICON large = nullptr;
        if (ExtractIconExW(path.c_str(), 0, &large, nullptr, 1) > 0 && large)
            return large;
        return nullptr;
    }

    bool IconService::SaveHIconAsPng(HICON hIcon, const std::wstring& outPngPath)
    {
        ICONINFO ii{};
        if (!GetIconInfo(hIcon, &ii)) return false;

        bool saved = false;
        if (ii.hbmColor)
        {
            BITMAP bmp{};
            if (GetObjectW(ii.hbmColor, sizeof(bmp), &bmp) && bmp.bmWidth > 0 && bmp.bmHeight > 0 && bmp.bmWidth <= 512 && bmp.bmHeight <= 512)
            {
                int w = bmp.bmWidth, h = bmp.bmHeight;
                std::vector<uint8_t> pixels(static_cast<size_t>(w) * h * 4, 0);
                BITMAPINFO bi{};
                bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                bi.bmiHeader.biWidth = w;
                bi.bmiHeader.biHeight = -h;
                bi.bmiHeader.biPlanes = 1;
                bi.bmiHeader.biBitCount = 32;
                bi.bmiHeader.biCompression = BI_RGB;

                HDC dc = CreateCompatibleDC(nullptr);
                if (dc && GetDIBits(dc, ii.hbmColor, 0, static_cast<UINT>(h), pixels.data(), &bi, DIB_RGB_COLORS))
                {
                    bool hasAlpha = false;
                    for (size_t i = 3; i < pixels.size(); i += 4)
                        if (pixels[i] != 0) { hasAlpha = true; break; }

                    if (!hasAlpha && ii.hbmMask)
                    {
                        std::vector<uint8_t> mask(pixels.size(), 0);
                        if (GetDIBits(dc, ii.hbmMask, 0, static_cast<UINT>(h), mask.data(), &bi, DIB_RGB_COLORS))
                        {
                            for (size_t i = 0; i < pixels.size(); i += 4)
                                pixels[i + 3] = (mask[i] > 128) ? 0 : 255;
                        }
                        else
                        {
                            for (size_t i = 3; i < pixels.size(); i += 4) pixels[i] = 255;
                        }
                    }

                    Gdiplus::Bitmap gdipBmp(w, h, w * 4, PixelFormat32bppARGB, pixels.data());
                    saved = (gdipBmp.Save(outPngPath.c_str(), &kPngEncoderClsid, nullptr) == Gdiplus::Ok);
                }
                if (dc) DeleteDC(dc);
            }
        }

        if (ii.hbmColor) DeleteObject(ii.hbmColor);
        if (ii.hbmMask) DeleteObject(ii.hbmMask);
        return saved;
    }
}
