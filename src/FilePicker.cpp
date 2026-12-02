#include "FilePicker.hpp"

#ifdef GEODE_IS_WINDOWS

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <commdlg.h>
#include <objbase.h>
#include <thread>
#include <vector>

#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "ole32.lib")

void pickImageFile(std::optional<asp::fs::Path> startDir, geode::Function<void(PickImageResult)> callback) {
    std::wstring initialDir;
    if (startDir) initialDir = geode::utils::string::utf8ToWide(startDir->string());

    // Own the dialog with the game window so it stays on top of it.
    HWND owner = GetActiveWindow();
    if (!owner) owner = GetForegroundWindow();

    // Run the dialog off the main thread so the game keeps rendering.
    std::thread([owner, initialDir = std::move(initialDir), callback = std::move(callback)]() mutable {
        HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

        std::vector<wchar_t> buffer(32768, L'\0');
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = owner;
        ofn.lpstrFilter =
            L"Images (*.png, *.jpg, *.jpeg, *.webp)\0*.png;*.jpg;*.jpeg;*.webp\0"
            L"All files\0*.*\0";
        ofn.nFilterIndex = 1;
        ofn.lpstrFile = buffer.data();
        ofn.nMaxFile = static_cast<DWORD>(buffer.size());
        ofn.lpstrInitialDir = initialDir.empty() ? nullptr : initialDir.c_str();
        ofn.lpstrTitle = L"Choose a reference image";
        ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

        std::optional<asp::fs::Path> picked;
        std::string error;
        if (GetOpenFileNameW(&ofn)) {
            picked = asp::fs::Path::fromWide(buffer.data());
            if (picked->empty()) {
                picked.reset();
                error = "Couldn't read the file name you picked.";
            }
        } else if (DWORD code = CommDlgExtendedError(); code != 0) {
            error = fmt::format("The file picker failed (error 0x{:X}).", code);
        }

        if (SUCCEEDED(com)) CoUninitialize();

        geode::queueInMainThread([callback = std::move(callback), picked = std::move(picked), error = std::move(error)]() mutable {
            if (!error.empty()) {
                callback(geode::Err(std::move(error)));
            } else {
                callback(geode::Ok(std::move(picked)));
            }
        });
    }).detach();
}

#else

#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>

void pickImageFile(std::optional<asp::fs::Path> startDir, geode::Function<void(PickImageResult)> callback) {
    using namespace geode::utils;

    file::FilePickOptions options;
    options.filters.push_back(file::FilePickOptions::Filter {
        .description = "Images",
        .files = { "*.png", "*.jpg", "*.jpeg", "*.webp" },
    });
    options.defaultPath = std::move(startDir);

    geode::async::spawn(
        file::pick(file::PickMode::OpenFile, std::move(options)),
        [callback = std::move(callback)](file::PickResult result) mutable {
            callback(std::move(result));
        }
    );
}

#endif
