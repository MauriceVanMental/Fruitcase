// flprobe diagnostics (flprobe only, never part of the shipped plugins):
// - popups: message boxes, hard-error boxes and task dialogs are logged as "[msgbox] caption: text" and
//   answered without being shown (No/Cancel where offered, so a probe never confirms a download or
//   overwrite). Done with detours installed at startup (suppressPopups) plus import-table patches of
//   the plugin's modules. On unless flprobe gets --show-popups.
// - with FLPROBE_FILES=1, the files, folders, registry values and DLLs the plugin touches are logged.
// Import tables are patched in every module outside the Windows folder (not flprobe itself); patchAll()
// runs again after each LoadLibrary the plugin makes.
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <windows.h>
#include <psapi.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <string>
#include <utility>
#include <vector>

namespace filetrace
{
inline bool logFiles = false; // FLPROBE_FILES
inline void patchAll();

template <typename F> F real (const char* dll, const char* name) { return (F) GetProcAddress (GetModuleHandleA (dll), name); }

inline HANDLE WINAPI hCreateFileW (LPCWSTR n, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD f, HANDLE t)
{
    static auto r = real<decltype (&CreateFileW)> ("kernel32.dll", "CreateFileW");
    HANDLE h = r (n, a, s, sa, c, f, t);
    std::printf ("  [file] CreateFileW%s %ls%s\n", (a & GENERIC_WRITE) ? "(write)" : "", n, h == INVALID_HANDLE_VALUE ? "  -> FAILED" : "");
    return h;
}
inline HANDLE WINAPI hCreateFileA (LPCSTR n, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD f, HANDLE t)
{
    static auto r = real<decltype (&CreateFileA)> ("kernel32.dll", "CreateFileA");
    HANDLE h = r (n, a, s, sa, c, f, t);
    std::printf ("  [file] CreateFileA %s%s\n", n, h == INVALID_HANDLE_VALUE ? "  -> FAILED" : "");
    return h;
}
inline HANDLE WINAPI hFindFirstFileW (LPCWSTR n, LPWIN32_FIND_DATAW d)
{
    static auto r = real<decltype (&FindFirstFileW)> ("kernel32.dll", "FindFirstFileW");
    HANDLE h = r (n, d);
    std::printf ("  [file] FindFirstFileW %ls%s\n", n, h == INVALID_HANDLE_VALUE ? "  -> none" : "");
    return h;
}
inline HANDLE WINAPI hFindFirstFileExW (LPCWSTR n, FINDEX_INFO_LEVELS l, LPVOID d, FINDEX_SEARCH_OPS o, LPVOID f, DWORD x)
{
    static auto r = real<decltype (&FindFirstFileExW)> ("kernel32.dll", "FindFirstFileExW");
    HANDLE h = r (n, l, d, o, f, x);
    std::printf ("  [file] FindFirstFileExW %ls%s\n", n, h == INVALID_HANDLE_VALUE ? "  -> none" : "");
    return h;
}
inline DWORD WINAPI hGetFileAttributesW (LPCWSTR n)
{
    static auto r = real<decltype (&GetFileAttributesW)> ("kernel32.dll", "GetFileAttributesW");
    DWORD v = r (n);
    std::printf ("  [file] GetFileAttributesW %ls%s\n", n, v == INVALID_FILE_ATTRIBUTES ? "  -> missing" : "");
    return v;
}
inline BOOL WINAPI hGetFileAttributesExW (LPCWSTR n, GET_FILEEX_INFO_LEVELS l, LPVOID d)
{
    static auto r = real<decltype (&GetFileAttributesExW)> ("kernel32.dll", "GetFileAttributesExW");
    BOOL v = r (n, l, d);
    std::printf ("  [file] GetFileAttributesExW %ls%s\n", n, v ? "" : "  -> missing");
    return v;
}
inline LSTATUS WINAPI hRegOpenKeyExW (HKEY k, LPCWSTR sub, DWORD o, REGSAM sam, PHKEY out)
{
    static auto r = real<decltype (&RegOpenKeyExW)> ("kernelbase.dll", "RegOpenKeyExW");
    const LSTATUS s = r (k, sub, o, sam, out);
    std::printf ("  [reg] open %s\\%ls%s\n", k == HKEY_CURRENT_USER ? "HKCU" : k == HKEY_LOCAL_MACHINE ? "HKLM" : "?",
                 sub ? sub : L"", s == ERROR_SUCCESS ? "" : "  -> missing");
    return s;
}
inline LSTATUS WINAPI hRegQueryValueExW (HKEY k, LPCWSTR name, LPDWORD res, LPDWORD type, LPBYTE data, LPDWORD size)
{
    static auto r = real<decltype (&RegQueryValueExW)> ("kernelbase.dll", "RegQueryValueExW");
    const LSTATUS s = r (k, name, res, type, data, size);
    if (s == ERROR_SUCCESS && type && (*type == REG_SZ || *type == REG_EXPAND_SZ) && data && size)
        std::printf ("  [reg] value '%ls' = %.*ls\n", name ? name : L"", (int) (*size / 2), (const wchar_t*) data);
    else
        std::printf ("  [reg] value '%ls'%s\n", name ? name : L"", s == ERROR_SUCCESS ? "" : "  -> missing");
    return s;
}
inline HMODULE WINAPI hLoadLibraryW (LPCWSTR n)
{
    static auto r = real<decltype (&LoadLibraryW)> ("kernel32.dll", "LoadLibraryW");
    HMODULE m = r (n);
    if (logFiles) std::printf ("  [file] LoadLibraryW %ls%s\n", n, m ? "" : "  -> FAILED");
    if (m) patchAll();
    return m;
}
inline HMODULE WINAPI hLoadLibraryA (LPCSTR n)
{
    static auto r = real<decltype (&LoadLibraryA)> ("kernel32.dll", "LoadLibraryA");
    HMODULE m = r (n);
    if (logFiles) std::printf ("  [file] LoadLibraryA %s%s\n", n, m ? "" : "  -> FAILED");
    if (m) patchAll();
    return m;
}
inline HMODULE WINAPI hLoadLibraryExW (LPCWSTR n, HANDLE f, DWORD x)
{
    static auto r = real<decltype (&LoadLibraryExW)> ("kernel32.dll", "LoadLibraryExW");
    HMODULE m = r (n, f, x);
    if (logFiles) std::printf ("  [file] LoadLibraryExW %ls flags=0x%lx%s\n", n, x, m ? "" : "  -> FAILED");
    if (m && (x & (LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE)) == 0) patchAll();
    return m;
}
// Message boxes are never shown in flprobe (a headless run must not wait for a click): the caption and
// text go to stdout and stderr, and a cautious answer is returned (see defaultAnswer).
// With FLPROBE_POPUP_STACK set, the return addresses on the stack (module+offset) follow each box,
// to find out what made the plugin show it.
inline void popupStack()
{
    if (std::getenv ("FLPROBE_POPUP_STACK") == nullptr) return;
    void* frames[48] {};
    const USHORT n = RtlCaptureStackBackTrace (2, 48, frames, nullptr);
    for (USHORT i = 0; i < n; ++i)
    {
        HMODULE m = nullptr;
        wchar_t name[MAX_PATH] {};
        GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR) frames[i], &m);
        if (m) GetModuleFileNameW (m, name, MAX_PATH);
        const wchar_t* base = wcsrchr (name, L'\\');
        std::printf ("    #%d %ls+0x%llx\n", (int) i, base ? base + 1 : name, (unsigned long long) ((char*) frames[i] - (char*) m));
    }
}
inline void popup (const wchar_t* caption, const wchar_t* text)
{
    std::printf ("  [msgbox] %ls: %ls\n", caption ? caption : L"", text ? text : L"");
    std::fprintf (stderr, "[msgbox] %ls: %ls\n", caption ? caption : L"", text ? text : L"");
    popupStack();
}
inline void popupA (const char* caption, const char* text)
{
    std::printf ("  [msgbox] %s: %s\n", caption ? caption : "", text ? text : "");
    std::fprintf (stderr, "[msgbox] %s: %s\n", caption ? caption : "", text ? text : "");
    popupStack();
}
// The cautious answer: No / Cancel where the box offers it (a probe must not start downloads or
// overwrite anything), else OK.
inline int defaultAnswer (UINT type)
{
    switch (type & MB_TYPEMASK)
    {
        case MB_YESNO: return IDNO;
        case MB_OKCANCEL: case MB_YESNOCANCEL: case MB_RETRYCANCEL: case MB_CANCELTRYCONTINUE: return IDCANCEL;
        case MB_ABORTRETRYIGNORE: return IDABORT;
        default: return IDOK;
    }
}
inline int WINAPI hMessageBoxW (HWND, LPCWSTR t, LPCWSTR c, UINT f) { popup (c, t); return defaultAnswer (f); }
inline int WINAPI hMessageBoxA (HWND, LPCSTR t, LPCSTR c, UINT f) { popupA (c, t); return defaultAnswer (f); }
inline int WINAPI hMessageBoxExW (HWND, LPCWSTR t, LPCWSTR c, UINT f, WORD) { popup (c, t); return defaultAnswer (f); }
inline int WINAPI hMessageBoxExA (HWND, LPCSTR t, LPCSTR c, UINT f, WORD) { popupA (c, t); return defaultAnswer (f); }
inline int WINAPI hMessageBoxIndirectW (const MSGBOXPARAMSW* p)
{
    popup (p ? p->lpszCaption : nullptr, p ? p->lpszText : nullptr);
    return defaultAnswer (p ? p->dwStyle : 0);
}
inline int WINAPI hMessageBoxIndirectA (const MSGBOXPARAMSA* p)
{
    popupA (p ? p->lpszCaption : nullptr, p ? p->lpszText : nullptr);
    return defaultAnswer (p ? p->dwStyle : 0);
}
inline const wchar_t* resText (PCWSTR s) { return s == nullptr ? L"" : IS_INTRESOURCE (s) ? L"(resource)" : s; }
// TaskDialog (comctl32 v6): (hwnd, hinst, title, instruction, content, buttons, icon, int* button)
inline HRESULT WINAPI hTaskDialog (HWND, HINSTANCE, PCWSTR title, PCWSTR instr, PCWSTR content, int, PCWSTR, int* button)
{
    const std::wstring t = std::wstring (resText (instr)) + L" " + resText (content);
    popup (resText (title), t.c_str());
    if (button) *button = IDCANCEL;
    return S_OK;
}
// TaskDialogIndirect (const TASKDIALOGCONFIG*, int* button, int* radio, BOOL* verification). The config's
// caption, instruction and content pointers are at fixed offsets in the x64 layout.
inline HRESULT WINAPI hTaskDialogIndirect (const void* cfg, int* button, int* radio, BOOL* verify)
{
    const BYTE* c = (const BYTE*) cfg;
    auto str = [&] (size_t off) { return c ? resText (*(PCWSTR*) (c + off)) : L""; };
    // cbSize(4) pad(4) hwndParent(8) hInstance(8) dwFlags(4) dwCommonButtons(4) pszWindowTitle(8)
    // hMainIcon(8) pszMainInstruction(8) pszContent(8)
    const std::wstring t = std::wstring (str (48)) + L" " + str (56);
    popup (str (32), t.c_str());
    if (button) *button = IDCANCEL;
    if (radio) *radio = 0;
    if (verify) *verify = FALSE;
    return S_OK;
}

FARPROC WINAPI hGetProcAddress (HMODULE m, LPCSTR name);

struct Hook { const char* name; void* fn; bool file; };
inline const Hook hooks[] = {
    { "CreateFileW", (void*) &hCreateFileW, true }, { "CreateFileA", (void*) &hCreateFileA, true },
    { "FindFirstFileW", (void*) &hFindFirstFileW, true }, { "FindFirstFileExW", (void*) &hFindFirstFileExW, true },
    { "GetFileAttributesW", (void*) &hGetFileAttributesW, true }, { "GetFileAttributesExW", (void*) &hGetFileAttributesExW, true },
    { "RegOpenKeyExW", (void*) &hRegOpenKeyExW, true }, { "RegQueryValueExW", (void*) &hRegQueryValueExW, true },
    { "LoadLibraryW", (void*) &hLoadLibraryW, false }, { "LoadLibraryA", (void*) &hLoadLibraryA, false },
    { "LoadLibraryExW", (void*) &hLoadLibraryExW, false }, // re-patches newly loaded DLLs
    { "GetProcAddress", (void*) &hGetProcAddress, false }, // message boxes looked up at run time
    { "MessageBoxW", (void*) &hMessageBoxW, false }, { "MessageBoxA", (void*) &hMessageBoxA, false },
    { "MessageBoxExW", (void*) &hMessageBoxExW, false }, { "MessageBoxExA", (void*) &hMessageBoxExA, false },
    { "MessageBoxIndirectW", (void*) &hMessageBoxIndirectW, false }, { "MessageBoxIndirectA", (void*) &hMessageBoxIndirectA, false },
    { "TaskDialog", (void*) &hTaskDialog, false }, { "TaskDialogIndirect", (void*) &hTaskDialogIndirect, false },
};
constexpr size_t kHooks = sizeof (hooks) / sizeof (hooks[0]);

inline const Hook* hookFor (const char* name)
{
    if (name == nullptr || IS_INTRESOURCE (name)) return nullptr;
    for (const auto& h : hooks)
        if ((! h.file || logFiles) && std::strcmp (name, h.name) == 0) return &h;
    return nullptr;
}

inline FARPROC WINAPI hGetProcAddress (HMODULE m, LPCSTR name)
{
    static auto r = real<decltype (&GetProcAddress)> ("kernel32.dll", "GetProcAddress");
    FARPROC f = r (m, name);
    if (f != nullptr)
        if (const Hook* h = hookFor (name); h != nullptr && h->fn != (void*) &hGetProcAddress) return (FARPROC) h->fn;
    return f;
}

// The real addresses each hooked function can have in an import table: Delphi DLLs have import
// tables without name lists, so their entries are matched by address. Functions may come from
// kernel32 or kernelbase, and TaskDialog from either comctl32 that is loaded.
inline void realAddresses (std::vector<std::pair<void*, const Hook*>>& out)
{
    HMODULE mods[1024];
    DWORD bytes = 0;
    if (! EnumProcessModules (GetCurrentProcess(), mods, sizeof mods, &bytes)) return;
    static auto gpa = real<decltype (&GetProcAddress)> ("kernel32.dll", "GetProcAddress");
    for (DWORD i = 0; i < bytes / sizeof (HMODULE); ++i)
    {
        wchar_t path[MAX_PATH] {};
        GetModuleFileNameW (mods[i], path, MAX_PATH);
        const wchar_t* base = wcsrchr (path, L'\\');
        base = base ? base + 1 : path;
        if (_wcsicmp (base, L"kernel32.dll") != 0 && _wcsicmp (base, L"kernelbase.dll") != 0
            && _wcsicmp (base, L"user32.dll") != 0 && _wcsicmp (base, L"comctl32.dll") != 0 && _wcsicmp (base, L"advapi32.dll") != 0)
            continue;
        for (const auto& h : hooks)
            if (! h.file || logFiles)
                if (void* a = (void*) gpa (mods[i], h.name)) out.push_back ({ a, &h });
    }
}

inline void patchModule (HMODULE m, const std::vector<std::pair<void*, const Hook*>>& reals)
{
    auto* base = (BYTE*) m;
    auto* dos = (IMAGE_DOS_HEADER*) base;
    auto* nt = (IMAGE_NT_HEADERS*) (base + dos->e_lfanew);
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (dir.VirtualAddress == 0) return;
    for (auto* d = (IMAGE_IMPORT_DESCRIPTOR*) (base + dir.VirtualAddress); d->Name != 0; ++d)
    {
        auto* names = d->OriginalFirstThunk != 0 ? (IMAGE_THUNK_DATA*) (base + d->OriginalFirstThunk) : nullptr;
        for (auto* iat = (IMAGE_THUNK_DATA*) (base + d->FirstThunk); iat->u1.Function != 0; ++iat, names = names ? names + 1 : nullptr)
        {
            const Hook* h = nullptr;
            if (names != nullptr && ! IMAGE_SNAP_BY_ORDINAL (names->u1.Ordinal))
                h = hookFor ((const char*) ((IMAGE_IMPORT_BY_NAME*) (base + names->u1.AddressOfData))->Name);
            for (size_t k = 0; h == nullptr && k < reals.size(); ++k)
                if ((void*) iat->u1.Function == reals[k].first) h = reals[k].second;
            if (h == nullptr || (void*) iat->u1.Function == h->fn) continue;
            DWORD old = 0;
            if (VirtualProtect (&iat->u1.Function, sizeof (void*), PAGE_READWRITE, &old))
            {
                iat->u1.Function = (ULONG_PTR) h->fn;
                VirtualProtect (&iat->u1.Function, sizeof (void*), old, &old);
            }
        }
    }
}

// Lowest-level popup suppression: every MessageBox variant (including MB_SERVICE_NOTIFICATION boxes,
// which csrss shows) goes through user32!MessageBoxTimeoutW/A, and the loader's and other hard-error
// boxes through ntdll!NtRaiseHardError. Their first bytes are overwritten with a jump to our handler
// (no trampoline: the originals are never called). Installed once at startup, before any plugin loads,
// so it also covers boxes shown from a DLL's initialisation.
inline int WINAPI dMessageBoxTimeoutW (HWND, LPCWSTR t, LPCWSTR c, UINT f, WORD, DWORD) { popup (c, t); return defaultAnswer (f); }
inline int WINAPI dMessageBoxTimeoutA (HWND, LPCSTR t, LPCSTR c, UINT f, WORD, DWORD) { popupA (c, t); return defaultAnswer (f); }

struct NtUnicodeString { USHORT Length, MaximumLength; PWSTR Buffer; };
inline LONG NTAPI dNtRaiseHardError (LONG status, ULONG n, ULONG stringMask, ULONG_PTR* params, ULONG options, ULONG* response)
{
    std::wstring text;
    for (ULONG i = 0; i < n && i < 8 && params != nullptr; ++i)
        if ((stringMask & (1u << i)) != 0 && params[i] != 0)
        {
            const auto* u = (const NtUnicodeString*) params[i];
            if (u->Buffer) text += L" " + std::wstring (u->Buffer, u->Length / 2);
        }
    wchar_t caption[48];
    std::swprintf (caption, 48, L"hard error 0x%08lx options %lu", (unsigned long) status, options);
    popup (caption, text.c_str());
    if (response) *response = 3; // ResponseCancel
    return 0;
}

inline void detour (const char* dll, const char* name, void* to)
{
    auto* p = (BYTE*) GetProcAddress (GetModuleHandleA (dll), name);
    if (p == nullptr) { std::printf ("  [warn] can't suppress %s\n", name); return; }
    BYTE code[12] = { 0x48, 0xB8 }; // mov rax, imm64 ; jmp rax
    std::memcpy (code + 2, &to, 8);
    code[10] = 0xFF; code[11] = 0xE0;
    DWORD old = 0;
    if (! VirtualProtect (p, sizeof code, PAGE_EXECUTE_READWRITE, &old)) return;
    std::memcpy (p, code, sizeof code);
    VirtualProtect (p, sizeof code, old, &old);
    FlushInstructionCache (GetCurrentProcess(), p, sizeof code);
}

inline void suppressPopups()
{
    LoadLibraryA ("user32.dll");
    detour ("user32.dll", "MessageBoxTimeoutW", (void*) &dMessageBoxTimeoutW);
    detour ("user32.dll", "MessageBoxTimeoutA", (void*) &dMessageBoxTimeoutA);
    detour ("user32.dll", "MessageBoxIndirectW", (void*) &hMessageBoxIndirectW);
    detour ("user32.dll", "MessageBoxIndirectA", (void*) &hMessageBoxIndirectA);
    detour ("ntdll.dll", "NtRaiseHardError", (void*) &dNtRaiseHardError);
    SetErrorMode (SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
}

inline void patchAll()
{
    HMODULE mods[1024];
    DWORD bytes = 0;
    if (! EnumProcessModules (GetCurrentProcess(), mods, sizeof mods, &bytes)) return;
    wchar_t winDir[MAX_PATH] {};
    GetWindowsDirectoryW (winDir, MAX_PATH);
    const size_t winLen = wcslen (winDir);
    std::vector<std::pair<void*, const Hook*>> reals;
    realAddresses (reals);
    for (DWORD i = 0; i < bytes / sizeof (HMODULE); ++i)
    {
        if (mods[i] == GetModuleHandleW (nullptr)) continue;
        wchar_t path[MAX_PATH] {};
        GetModuleFileNameW (mods[i], path, MAX_PATH);
        if (_wcsnicmp (path, winDir, winLen) == 0) continue;
        patchModule (mods[i], reals);
    }
}
} // namespace filetrace
