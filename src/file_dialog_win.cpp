#include "file_dialog.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <shobjidl.h>

#include <string>
#include <vector>

namespace {

std::string wideToUtf8(const wchar_t* wstr) {
  if (!wstr || !*wstr) return {};
  int len = WideCharToMultiByte(CP_UTF8, 0, wstr, -1, nullptr, 0, nullptr, nullptr);
  if (len <= 1) return {};
  std::string out(static_cast<size_t>(len - 1), '\0');
  WideCharToMultiByte(CP_UTF8, 0, wstr, -1, out.data(), len, nullptr, nullptr);
  return out;
}

struct ScopedComInit {
  bool shouldUninit = false;
  ScopedComInit() {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (SUCCEEDED(hr)) {
      shouldUninit = true;
    }
  }
  ~ScopedComInit() {
    if (shouldUninit) {
      CoUninitialize();
    }
  }
};

} // namespace

std::vector<std::string> openMeshFilesDialog() {
  std::vector<std::string> result;
  ScopedComInit com;

  IFileOpenDialog* pDialog = nullptr;
  HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_IFileOpenDialog,
                                reinterpret_cast<void**>(&pDialog));
  if (FAILED(hr) || !pDialog) return result;

  DWORD options = 0;
  if (SUCCEEDED(pDialog->GetOptions(&options))) {
    pDialog->SetOptions(options | FOS_ALLOWMULTISELECT | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST);
  }

  const COMDLG_FILTERSPEC filters[] = {
      {L"3D Meshes, Curves & Points (*.stl;*.ply;*.obj;*.off;*.xyz;*.pts)",
       L"*.stl;*.ply;*.obj;*.off;*.xyz;*.pts"},
      {L"All Files (*.*)", L"*.*"},
  };
  pDialog->SetFileTypes(static_cast<UINT>(sizeof(filters) / sizeof(filters[0])), filters);
  pDialog->SetFileTypeIndex(1);
  pDialog->SetTitle(L"Open Mesh / Curve / Point Files");

  if (SUCCEEDED(pDialog->Show(nullptr))) {
    IShellItemArray* pItems = nullptr;
    if (SUCCEEDED(pDialog->GetResults(&pItems)) && pItems) {
      DWORD count = 0;
      if (SUCCEEDED(pItems->GetCount(&count))) {
        for (DWORD i = 0; i < count; ++i) {
          IShellItem* pItem = nullptr;
          if (SUCCEEDED(pItems->GetItemAt(i, &pItem)) && pItem) {
            PWSTR pszPath = nullptr;
            if (SUCCEEDED(pItem->GetDisplayName(SIGDN_FILESYSPATH, &pszPath)) && pszPath) {
              result.push_back(wideToUtf8(pszPath));
              CoTaskMemFree(pszPath);
            }
            pItem->Release();
          }
        }
      }
      pItems->Release();
    }
  }

  pDialog->Release();
  return result;
}

std::string openFolderDialog() {
  std::string folder;
  ScopedComInit com;

  IFileOpenDialog* pDialog = nullptr;
  HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_IFileOpenDialog,
                                reinterpret_cast<void**>(&pDialog));
  if (FAILED(hr) || !pDialog) return folder;

  DWORD options = 0;
  if (SUCCEEDED(pDialog->GetOptions(&options))) {
    pDialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
  }
  pDialog->SetTitle(L"Open Folder of Meshes");

  if (SUCCEEDED(pDialog->Show(nullptr))) {
    IShellItem* pItem = nullptr;
    if (SUCCEEDED(pDialog->GetResult(&pItem)) && pItem) {
      PWSTR pszPath = nullptr;
      if (SUCCEEDED(pItem->GetDisplayName(SIGDN_FILESYSPATH, &pszPath)) && pszPath) {
        folder = wideToUtf8(pszPath);
        CoTaskMemFree(pszPath);
      }
      pItem->Release();
    }
  }

  pDialog->Release();
  return folder;
}
