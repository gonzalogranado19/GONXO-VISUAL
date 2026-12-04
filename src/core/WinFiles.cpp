#include "WinFiles.h"
#include "ofMain.h"

#include <shellapi.h>
#include <shobjidl.h>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")

namespace gv {

namespace {

std::wstring wide(const std::string& s) {
	if (s.empty()) return std::wstring();
	const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
	std::wstring out(size_t(n), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), &out[0], n);
	return out;
}

std::string narrow(const wchar_t* s) {
	if (!s || !*s) return std::string();
	const int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, nullptr, 0, nullptr, nullptr);
	std::string out(size_t(std::max(n - 1, 0)), '\0');
	if (n > 1) WideCharToMultiByte(CP_UTF8, 0, s, -1, &out[0], n, nullptr, nullptr);
	return out;
}

}

std::filesystem::path utf8Path(const std::string& s) {
	return std::filesystem::u8path(s);
}

std::string pathUtf8(const std::filesystem::path& p) {
	return p.u8string();
}

bool ensureFolder(const std::string& folder) {
	std::error_code ec;
	const std::filesystem::path p = utf8Path(folder);
	if (std::filesystem::is_directory(p, ec)) return true;
	std::filesystem::create_directories(p, ec);
	return std::filesystem::is_directory(p, ec);
}

// La ventana moderna de Windows (la misma que «Abrir»), en modo carpeta.
std::string chooseFolder(const std::string& title, const std::string& start) {
	const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
	std::string result;
	IFileOpenDialog* dialog = nullptr;
	if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
		DWORD options = 0;
		dialog->GetOptions(&options);
		dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
		dialog->SetTitle(wide(title).c_str());
		if (!start.empty()) {
			IShellItem* folder = nullptr;
			if (SUCCEEDED(SHCreateItemFromParsingName(wide(start).c_str(), nullptr, IID_PPV_ARGS(&folder)))) {
				dialog->SetFolder(folder);
				folder->Release();
			}
		}
		if (SUCCEEDED(dialog->Show(ofGetWin32Window()))) {
			IShellItem* item = nullptr;
			if (SUCCEEDED(dialog->GetResult(&item))) {
				PWSTR path = nullptr;
				if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
					result = narrow(path);
					CoTaskMemFree(path);
				}
				item->Release();
			}
		}
		dialog->Release();
	}
	if (SUCCEEDED(init)) CoUninitialize();
	return result;
}

bool openFolder(const std::string& folder) {
	const HINSTANCE r = ShellExecuteW(ofGetWin32Window(), L"open", wide(folder).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	return reinterpret_cast<INT_PTR>(r) > 32;
}

}
