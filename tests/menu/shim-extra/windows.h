// The menu test only: what the tool uses beyond the engine's simulator windows.h (tests/menu/shim).
#pragma once
#include_next <windows.h>
#ifndef OBM_SHIM2
#define OBM_SHIM2
inline unsigned long long GetTickCount64() { return (unsigned long long)(g_simTime * 1000); }
#define VK_F24 0x87
#define VK_LWIN 0x5B
#define VK_RWIN 0x5C
#define CF_UNICODETEXT 13
inline BOOL OpenClipboard(HWND) { return FALSE; }
inline HANDLE GetClipboardData(unsigned) { return nullptr; }
inline BOOL CloseClipboard() { return TRUE; }
inline void* GlobalLock(HANDLE) { return nullptr; }
inline BOOL GlobalUnlock(HANDLE) { return TRUE; }
#define GENERIC_READ 0x80000000u
#define GENERIC_WRITE 0x40000000u
#define FILE_SHARE_READ 1
#define FILE_SHARE_WRITE 2
#define FILE_SHARE_DELETE 4
#define OPEN_EXISTING 3
#define CREATE_ALWAYS 2
#define FILE_ATTRIBUTE_NORMAL 0x80
#ifndef MOVEFILE_WRITE_THROUGH
#define MOVEFILE_WRITE_THROUGH 8
#endif
HANDLE CreateFileW(const wchar_t*, DWORD, DWORD, void*, DWORD, DWORD, HANDLE);
BOOL ReadFile(HANDLE, void*, DWORD, DWORD*, void*);
BOOL WriteFile(HANDLE, const void*, DWORD, DWORD*, void*);
BOOL CloseHandle(HANDLE);
BOOL CopyFileW(const wchar_t*, const wchar_t*, BOOL);
#endif
