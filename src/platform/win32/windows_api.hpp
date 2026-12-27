#ifndef DIFFCHECKER_PLATFORM_WIN32_WINDOWS_API_HPP
#define DIFFCHECKER_PLATFORM_WIN32_WINDOWS_API_HPP

// The Windows headers only compile in this order, so include this file instead of sorting them by name.
// clang-format off
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <commctrl.h>
#include <commdlg.h>
#include <ole2.h>
#include <richedit.h>
#include <tom.h>
#include <uxtheme.h>
#include <vssym32.h>
#include <dwmapi.h>
// clang-format on

#endif // DIFFCHECKER_PLATFORM_WIN32_WINDOWS_API_HPP
