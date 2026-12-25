// Files dragged out of an FL plugin's window (Edison's "drag selection" button).
// Edison writes the file only once the target has accepted the drop. DAWs such as Ableton open the file while it is
// still hovering, find nothing and refuse it, so the file would never be written. The plugin's import of DoDragDrop
// therefore leads here: the plugin is made to write its file first, then the real drag starts.
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <windows.h>
#include <ole2.h>
#include <shellapi.h>

#include <string>
#include <vector>

namespace fruitcase::flhost::dragfiles
{
using DoDragDropFn = HRESULT (WINAPI*) (IDataObject*, IDropSource*, DWORD, DWORD*);
inline DoDragDropFn realDoDragDrop = nullptr; // set by install(); tests put a fake target here

// The drag's source once the plugin's own has been told that the drop happened.
struct Source final : IDropSource
{
    HRESULT STDMETHODCALLTYPE QueryInterface (REFIID id, void** out) override
    {
        if (out == nullptr) return E_POINTER;
        *out = id == __uuidof (IUnknown) || id == __uuidof (IDropSource) ? this : nullptr;
        return *out != nullptr ? S_OK : E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; } // lives on the stack for the whole drag
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE QueryContinueDrag (BOOL escape, DWORD keys) override
    {
        if (escape) return DRAGDROP_S_CANCEL;
        return (keys & (MK_LBUTTON | MK_RBUTTON)) == 0 ? DRAGDROP_S_DROP : S_OK;
    }
    HRESULT STDMETHODCALLTYPE GiveFeedback (DWORD) override { return DRAGDROP_S_USEDEFAULTCURSORS; }
};

inline bool exists (const std::wstring& p) { return GetFileAttributesW (p.c_str()) != INVALID_FILE_ATTRIBUTES; }

// The dragged files that don't exist (yet).
inline std::vector<std::wstring> missingFiles (IDataObject* data)
{
    std::vector<std::wstring> missing;
    FORMATETC format { CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
    STGMEDIUM medium {};
    if (data == nullptr || FAILED (data->GetData (&format, &medium))) return missing;
    if (medium.tymed == TYMED_HGLOBAL && medium.hGlobal != nullptr)
    {
        const HDROP drop = (HDROP) medium.hGlobal;
        const UINT count = DragQueryFileW (drop, 0xffffffff, nullptr, 0);
        for (UINT i = 0; i < count; ++i)
        {
            std::wstring path (DragQueryFileW (drop, i, nullptr, 0), L'\0');
            DragQueryFileW (drop, i, path.data(), (UINT) path.size() + 1);
            if (! path.empty() && ! exists (path)) missing.push_back (path);
        }
    }
    ReleaseStgMedium (&medium);
    return missing;
}

inline HRESULT WINAPI doDragDrop (IDataObject* data, IDropSource* source, DWORD effects, DWORD* effect)
{
    const auto missing = missingFiles (data);
    if (missing.empty() || source == nullptr) return realDoDragDrop (data, source, effects, effect);

    // What the plugin sees when a target accepts the drop: it writes the files now.
    source->QueryContinueDrag (FALSE, MK_LBUTTON);
    source->GiveFeedback ((effects & DROPEFFECT_COPY) != 0 ? DROPEFFECT_COPY : DROPEFFECT_MOVE);
    source->QueryContinueDrag (FALSE, 0);

    Source ours;
    DWORD done = DROPEFFECT_NONE;
    const HRESULT result = realDoDragDrop (data, &ours, effects | DROPEFFECT_COPY, &done);
    if (effect != nullptr) *effect = done;
    if (result != DRAGDROP_S_DROP || done == DROPEFFECT_NONE) // not dropped anywhere: leave nothing behind
        for (const auto& path : missing) DeleteFileW (path.c_str());
    return result;
}

// Leads the plugin DLL's import of DoDragDrop to the function above. Does nothing if it has none, or if another
// Fruitcase DLL in this process has done it already.
inline void install (HMODULE plugin)
{
    const HMODULE ole = GetModuleHandleW (L"ole32.dll");
    void* const real = ole != nullptr ? (void*) GetProcAddress (ole, "DoDragDrop") : nullptr;
    if (real == nullptr || plugin == nullptr) return;
    auto* base = (BYTE*) plugin;
    const auto* nt = (const IMAGE_NT_HEADERS*) (base + ((const IMAGE_DOS_HEADER*) base)->e_lfanew);
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (dir.VirtualAddress == 0) return;
    for (auto* imp = (const IMAGE_IMPORT_DESCRIPTOR*) (base + dir.VirtualAddress); imp->Name != 0; ++imp)
        for (auto* entry = (void**) (base + imp->FirstThunk); *entry != nullptr; ++entry)
        {
            if (*entry != real) continue;
            // The plugin DLL can outlive this one (another Fruitcase DLL may use it too), so this one stays loaded.
            HMODULE self = nullptr;
            if (! GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                                      (LPCWSTR) (void*) &doDragDrop, &self)) return;
            if (realDoDragDrop == nullptr) realDoDragDrop = (DoDragDropFn) real;
            DWORD old = 0;
            if (! VirtualProtect (entry, sizeof (void*), PAGE_READWRITE, &old)) return;
            *entry = (void*) &doDragDrop;
            VirtualProtect (entry, sizeof (void*), old, &old);
        }
}
} // namespace fruitcase::flhost::dragfiles
