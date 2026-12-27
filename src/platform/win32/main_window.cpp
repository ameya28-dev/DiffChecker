#include "platform/win32/main_window.hpp"

#include <algorithm>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <optional>
#include <utility>

#include "core/text_decoding.hpp"
#include "platform/win32/file_reader.hpp"

namespace {

    constexpr wchar_t kTitle[] = L"Diff Checker";

    enum ControlId {
        IdToggle = 100,
        IdSideBySide,
        IdInline,
        IdIgnoreSpace,
        IdIgnoreCase,
        IdPrevious,
        IdNext,
        IdSwap,
        IdCopy,
        IdOpenLeft,
        IdOpenRight,
        IdEditLeft,
        IdEditRight,
        IdView,
        IdSelectAll,
        IdLabel,
        IdStatus
    };

    struct ToolbarItem {
        int id, width, gap;
        DWORD style;
        const wchar_t* text;
    };

    constexpr ToolbarItem kToolbar[] = {
        {IdToggle, 122, 0, BS_PUSHBUTTON | WS_GROUP, L"&Compare (F5)"},
        {IdSideBySide, 92, 14, BS_AUTORADIOBUTTON | BS_PUSHLIKE | WS_GROUP, L"&Side by side"},
        {IdInline, 60, 0, BS_AUTORADIOBUTTON | BS_PUSHLIKE, L"&Inline"},
        {IdIgnoreSpace, 128, 14, BS_AUTOCHECKBOX | WS_GROUP, L"Ignore &whitespace"},
        {IdIgnoreCase, 92, 4, BS_AUTOCHECKBOX | WS_GROUP, L"Ignore c&ase"},
        {IdPrevious, 102, 14, BS_PUSHBUTTON | WS_GROUP, L"&Previous (F7)"},
        {IdNext, 80, 4, BS_PUSHBUTTON | WS_GROUP, L"&Next (F8)"},
        {IdSwap, 56, 14, BS_PUSHBUTTON | WS_GROUP, L"S&wap"},
        {IdCopy, 76, 4, BS_PUSHBUTTON | WS_GROUP, L"Copy &diff"},
    };

    // Pasted text can use bare LF line breaks, which an edit control may show as one long line.
    LRESULT CALLBACK editProc(
        const HWND hwnd, const UINT message, const WPARAM w, const LPARAM l, UINT_PTR, DWORD_PTR) {
        if (message == WM_PASTE && IsClipboardFormatAvailable(CF_UNICODETEXT) && OpenClipboard(hwnd)) {
            std::u16string text;
            if (const HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
                if (const auto* chars = static_cast<const wchar_t*>(GlobalLock(data))) {
                    text = withCrlf(asUtf16(chars));
                    GlobalUnlock(data);
                }
            }
            CloseClipboard();
            SendMessageW(hwnd, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(text.c_str()));
            return 0;
        }
        return DefSubclassProc(hwnd, message, w, l);
    }

    bool copyToClipboard(const HWND owner, const std::u16string& text) {
        const size_t bytes = (text.size() + 1) * sizeof(char16_t);
        UniqueGlobal memory(GlobalAlloc(GMEM_MOVEABLE, bytes));
        void* target = memory ? GlobalLock(memory.get()) : nullptr;
        if (!target) {
            return false;
        }
        std::memcpy(target, text.c_str(), bytes);
        GlobalUnlock(memory.get());
        if (!OpenClipboard(owner)) {
            return false;
        }
        EmptyClipboard();
        const HGLOBAL given = memory.release();
        const bool copied   = SetClipboardData(CF_UNICODETEXT, given) != nullptr;
        if (!copied) {
            memory.reset(given); // Windows only owns it on success
        }
        CloseClipboard();
        return copied;
    }

} // namespace

bool MainWindow::create(const HINSTANCE instance, const int showCommand) {
    instance_ = instance;
    const INITCOMMONCONTROLSEX controls{sizeof controls, ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);

    WNDCLASSW wc{};
    wc.lpfnWndProc   = windowProc<MainWindow>;
    wc.hInstance     = instance;
    wc.hIcon         = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(static_cast<INT_PTR>(COLOR_BTNFACE + 1));
    wc.lpszClassName = L"DiffCheckerMain";
    RegisterClassW(&wc);

    dpi_ = static_cast<int>(GetDpiForSystem());
    if (!CreateWindowExW(WS_EX_CONTROLPARENT, wc.lpszClassName, kTitle, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
            CW_USEDEFAULT, CW_USEDEFAULT, scale(1100), scale(700), nullptr, nullptr, instance, this)) {
        return false;
    }
    ShowWindow(hwnd_, showCommand);
    UpdateWindow(hwnd_);
    return true;
}

// DiffChecker.exe [left-file [right-file]]
void MainWindow::openFromCommandLine() {
    int count      = 0;
    wchar_t** args = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!args) {
        return;
    }
    const std::wstring left = count > 1 ? args[1] : L"", right = count > 2 ? args[2] : L"";
    LocalFree(args);
    const bool leftLoaded  = !left.empty() && loadFile(Left, left);
    const bool rightLoaded = !right.empty() && loadFile(Right, right);
    if (leftLoaded && rightLoaded) {
        showDiff();
    }
}

int MainWindow::run() const {
    ACCEL keys[] = {
        {FVIRTKEY, VK_F5, IdToggle},
        {FVIRTKEY, VK_ESCAPE, IDCANCEL},
        {FVIRTKEY, VK_F7, IdPrevious},
        {FVIRTKEY, VK_F8, IdNext},
        {FVIRTKEY | FCONTROL, 'A', IdSelectAll},
        {FVIRTKEY | FCONTROL, '1', IdOpenLeft},
        {FVIRTKEY | FCONTROL, '2', IdOpenRight},
    };
    const HACCEL accelerators = CreateAcceleratorTableW(keys, static_cast<int>(std::size(keys)));
    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (TranslateAcceleratorW(hwnd_, accelerators, &message) || IsDialogMessageW(hwnd_, &message)) {
            continue;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    DestroyAcceleratorTable(accelerators);
    return static_cast<int>(message.wParam);
}

LRESULT MainWindow::handle(const UINT message, WPARAM w, const LPARAM l) {
    switch (message) {
    case WM_CREATE:
        onCreate();
        return 0;
    case WM_SIZE:
        if (w != SIZE_MINIMIZED) {
            layout();
        }
        return 0;
    case WM_GETMINMAXINFO:
        reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize = {scale(916), scale(320)};
        return 0;
    case WM_DPICHANGED:
        {
            dpi_ = HIWORD(w);
            updateFonts();
            const auto* r = reinterpret_cast<const RECT*>(l);
            SetWindowPos(
                hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
            layout();
            return 0;
        }
    case WM_SETFOCUS:
        SetFocus(showingDiff_ ? view_.hwnd() : panes_[Left].edit);
        return 0;
    case WM_MOUSEWHEEL:
        if (showingDiff_) {
            return SendMessageW(view_.hwnd(), message, w, l);
        }
        break;
    case WM_DROPFILES:
        onDrop(reinterpret_cast<HDROP>(w));
        return 0;
    case WM_COMMAND:
        onCommand(LOWORD(w), HIWORD(w));
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd_, message, w, l);
}

HWND MainWindow::control(const wchar_t* const className, const wchar_t* const text, const DWORD style, const int id) {
    return CreateWindowExW(0, className, text, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | style, 0, 0, 0, 0, hwnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
}

void MainWindow::onCreate() {
    dpi_ = static_cast<int>(GetDpiForWindow(hwnd_));
    for (const ToolbarItem& item : kToolbar) {
        control(L"BUTTON", item.text, WS_TABSTOP | item.style, item.id);
    }
    CheckDlgButton(hwnd_, IdSideBySide, BST_CHECKED);

    for (const Side side : {Left, Right}) {
        const int id              = IdOpenLeft + static_cast<int>(side);
        const wchar_t* const text = side == Left ? L"&Open..." : L"Open...";
        panes_[side].open         = control(L"BUTTON", text, WS_TABSTOP | WS_GROUP, id);
        panes_[side].label        = control(L"STATIC", L"", SS_NOPREFIX | SS_PATHELLIPSIS, IdLabel);
    }
    constexpr DWORD kEditStyle = WS_TABSTOP | WS_BORDER | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_WANTRETURN
                               | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_NOHIDESEL;
    for (const Side side : {Left, Right}) {
        const HWND edit   = control(L"EDIT", L"", kEditStyle, IdEditLeft + static_cast<int>(side));
        panes_[side].edit = edit;
        SendMessageW(edit, EM_SETLIMITTEXT, 0x7FFFFFFE, 0);
        SetWindowSubclass(edit, editProc, 1, 0);
        updateLabel(side);
    }
    view_.create(hwnd_, IdView, instance_);
    view_.onBlockChanged = [this] { updateStatus(); };
    status_              = control(L"STATIC", L"", SS_NOPREFIX | SS_ENDELLIPSIS, IdStatus);

    updateFonts();
    DragAcceptFiles(hwnd_, TRUE);
    showEditors();
}

void MainWindow::updateFonts() {
    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof metrics;
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0, static_cast<UINT>(dpi_));
    UniqueFont ui(CreateFontIndirectW(&metrics.lfMessageFont));
    UniqueFont mono(CreateFontW(-MulDiv(10, dpi_, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas"));
    const auto apply = [](const HWND hwnd, const UniqueFont& font) {
        SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font.get()), TRUE);
    };
    for (const ToolbarItem& item : kToolbar) {
        apply(GetDlgItem(hwnd_, item.id), ui);
    }
    for (const Pane& pane : panes_) {
        apply(pane.open, ui);
        apply(pane.label, ui);
        apply(pane.edit, mono);
    }
    apply(status_, ui);
    view_.setFont(mono.get(), dpi_);
    uiFont_   = std::move(ui); // the old fonts are only freed once nothing uses them
    monoFont_ = std::move(mono);
}

void MainWindow::layout() {
    RECT client;
    GetClientRect(hwnd_, &client);
    const int margin = scale(8), rowHeight = scale(26), statusHeight = scale(24);
    const int fileRow = margin + rowHeight + scale(8), content = fileRow + rowHeight + scale(6);
    const int width = client.right, half = width / 2;
    const int contentHeight = std::max(0, static_cast<int>(client.bottom) - content - statusHeight);

    int x = margin;
    for (const ToolbarItem& item : kToolbar) {
        x += scale(item.gap);
        MoveWindow(GetDlgItem(hwnd_, item.id), x, margin, scale(item.width), rowHeight, TRUE);
        x += scale(item.width);
    }
    for (const Side side : {Left, Right}) {
        const Pane& pane    = panes_[side];
        const int left      = side == Left ? margin : half + scale(4),
                  right     = side == Left ? half - scale(4) : width - margin;
        const int labelLeft = left + scale(72);
        MoveWindow(pane.open, left, fileRow, scale(64), rowHeight, TRUE);
        MoveWindow(
            pane.label, labelLeft, fileRow + scale(5), std::max(0, right - labelLeft), rowHeight - scale(6), TRUE);
        const int editLeft = side == Left ? 0 : half + scale(2), editRight = side == Left ? half - scale(2) : width;
        MoveWindow(pane.edit, editLeft, content, editRight - editLeft, contentHeight, TRUE);
    }
    MoveWindow(view_.hwnd(), 0, content, width, contentHeight, TRUE);
    MoveWindow(status_, margin, client.bottom - statusHeight + scale(4), std::max(0, width - 2 * margin),
        statusHeight - scale(4), TRUE);
    InvalidateRect(hwnd_, nullptr, TRUE);
}

void MainWindow::onCommand(const int id, const int notification) {
    switch (id) {
    case IdToggle:
        if (showingDiff_) {
            showEditors();
        } else {
            showDiff();
        }
        break;
    case IDCANCEL: // Esc
        if (showingDiff_) {
            showEditors();
        }
        break;
    case IdSideBySide:
    case IdInline:
        view_.setInline(id == IdInline);
        break;
    case IdIgnoreSpace:
    case IdIgnoreCase:
        options_.ignoreWhitespace = IsDlgButtonChecked(hwnd_, IdIgnoreSpace) == BST_CHECKED;
        options_.ignoreCase       = IsDlgButtonChecked(hwnd_, IdIgnoreCase) == BST_CHECKED;
        refreshDiff();
        break;
    case IdPrevious:
        if (showingDiff_) {
            view_.goToBlock(view_.currentBlock() - 1);
        }
        break;
    case IdNext:
        if (showingDiff_) {
            view_.goToBlock(view_.currentBlock() + 1);
        }
        break;
    case IdSwap:
        swapSides();
        break;
    case IdCopy:
        copyDiff();
        break;
    case IdOpenLeft:
        chooseFile(Left);
        break;
    case IdOpenRight:
        chooseFile(Right);
        break;
    case IdSelectAll:
        for (const Pane& pane : panes_) {
            if (GetFocus() == pane.edit) {
                SendMessageW(pane.edit, EM_SETSEL, 0, -1);
            }
        }
        break;
    case IdEditLeft:
    case IdEditRight:
        if (notification == EN_CHANGE && !settingText_) {
            onEdited(static_cast<Side>(id - IdEditLeft));
        }
        break;
    default:
        break;
    }
}

void MainWindow::onEdited(const Side side) {
    Pane& pane = panes_[side];
    if (pane.path.empty()) {
        return;
    }
    const bool empty = GetWindowTextLengthW(pane.edit) == 0;
    if (!empty && pane.edited) {
        return;
    }
    pane.edited = !empty;
    if (empty) {
        pane.path.clear();
    }
    updateLabel(side);
}

// One file goes to the pane it was dropped on. Two files are compared right away.
void MainWindow::onDrop(const HDROP drop) {
    std::array<std::wstring, 2> paths;
    const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
    for (UINT i = 0; i < std::min<UINT>(count, 2); ++i) {
        paths[i].resize(DragQueryFileW(drop, i, nullptr, 0));
        DragQueryFileW(drop, i, paths[i].data(), static_cast<UINT>(paths[i].size()) + 1);
    }
    POINT point{};
    DragQueryPoint(drop, &point);
    DragFinish(drop);
    SetForegroundWindow(hwnd_);

    if (count >= 2) {
        if (loadFile(Left, paths[0]) && loadFile(Right, paths[1])) {
            showDiff();
        }
    } else if (count == 1) {
        RECT client;
        GetClientRect(hwnd_, &client);
        if (loadFile(point.x >= client.right / 2 ? Right : Left, paths[0])) {
            refreshDiff();
        }
    }
}

void MainWindow::showDiff() {
    const HCURSOR oldCursor = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    Comparison comparison(windowText(panes_[Left].edit), windowText(panes_[Right].edit), options_);
    showingDiff_              = true;
    const BOOL hasDifferences = !comparison.blocks().empty();
    view_.setComparison(std::move(comparison));
    for (const Pane& pane : panes_) {
        ShowWindow(pane.edit, SW_HIDE);
    }
    ShowWindow(view_.hwnd(), SW_SHOW);
    SetDlgItemTextW(hwnd_, IdToggle, L"&Edit text (Esc)");
    SetFocus(view_.hwnd());
    for (const int id : {IdPrevious, IdNext, IdCopy}) {
        EnableWindow(GetDlgItem(hwnd_, id), hasDifferences);
    }
    SetCursor(oldCursor);
}

void MainWindow::showEditors() {
    showingDiff_ = false;
    for (const Pane& pane : panes_) {
        ShowWindow(pane.edit, SW_SHOW);
    }
    ShowWindow(view_.hwnd(), SW_HIDE);
    SetDlgItemTextW(hwnd_, IdToggle, L"&Compare (F5)");
    SetFocus(panes_[Left].edit);
    for (const int id : {IdPrevious, IdNext, IdCopy}) {
        EnableWindow(GetDlgItem(hwnd_, id), FALSE);
    }
    updateStatus();
}

void MainWindow::refreshDiff() {
    if (showingDiff_) {
        showDiff();
    }
}

void MainWindow::setEditText(const Side side, const std::u16string& text) {
    settingText_ = true;
    SetWindowTextW(panes_[side].edit, asWide(text.c_str()));
    settingText_ = false;
}

bool MainWindow::loadFile(const Side side, const std::wstring& path) {
    std::wstring error;
    std::optional<LoadedText> file = loadTextFile(path, error);
    if (!file) {
        MessageBoxW(hwnd_, (L"Could not open this file:\n" + path + L"\n\n" + error).c_str(), kTitle, MB_ICONWARNING);
        return false;
    }
    setEditText(side, file->text);
    Pane& pane       = panes_[side];
    pane.path        = path;
    pane.description = toWide(file->description);
    pane.edited      = false;
    updateLabel(side);
    return true;
}

void MainWindow::chooseFile(const Side side) {
    std::wstring path(32768, L'\0');
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof dialog;
    dialog.hwndOwner   = hwnd_;
    dialog.lpstrFile   = path.data();
    dialog.nMaxFile    = static_cast<DWORD>(path.size());
    dialog.lpstrFilter = L"All files\0*.*\0Text files\0*.txt;*.md;*.csv;*.json;*.xml;*.log\0";
    dialog.lpstrTitle  = side == Left ? L"Open the original file" : L"Open the changed file";
    dialog.Flags       = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&dialog)) {
        return;
    }
    path.resize(std::wcslen(path.c_str()));
    if (loadFile(side, path)) {
        refreshDiff();
    }
}

void MainWindow::swapSides() {
    const std::u16string left = windowText(panes_[Left].edit), right = windowText(panes_[Right].edit);
    setEditText(Left, right);
    setEditText(Right, left);
    std::swap(panes_[Left].path, panes_[Right].path);
    std::swap(panes_[Left].description, panes_[Right].description);
    std::swap(panes_[Left].edited, panes_[Right].edited);
    updateLabel(Left);
    updateLabel(Right);
    refreshDiff();
}

void MainWindow::copyDiff() {
    if (!showingDiff_ || view_.comparison().blocks().empty()) {
        return;
    }
    const auto name = [this](const Side side, const char16_t* const fallback) {
        return std::u16string(panes_[side].path.empty() ? fallback : asUtf16(panes_[side].path.c_str()));
    };
    const bool copied =
        copyToClipboard(hwnd_, view_.comparison().unifiedDiff(name(Left, u"original"), name(Right, u"changed")));
    SetWindowTextW(status_, copied ? L"Copied the differences to the clipboard in unified diff format."
                                   : L"Could not copy. Another program may be using the clipboard.");
}

void MainWindow::updateLabel(const Side side) const {
    const Pane& pane = panes_[side];
    std::wstring s   = side == Left ? L"Original: " : L"Changed: ";
    if (pane.path.empty()) {
        s += L"paste text, or drop a file here";
    } else {
        s += pane.path + (pane.edited ? L" (edited here)" : L"") + L"   (" + pane.description + L")";
    }
    SetWindowTextW(pane.label, s.c_str());
}

void MainWindow::updateStatus() {
    if (!showingDiff_) {
        SetWindowTextW(
            status_, L"Paste or open two texts, then press Compare (F5). Files are only read, never changed.");
        return;
    }
    const Comparison& c = view_.comparison();
    std::wstring s;
    if (c.blocks().empty()) {
        s = L"No line differences";
    } else {
        const Stats stats = c.stats();
        s = L"Difference " + std::to_wstring(view_.currentBlock() + 1) + L" of " + std::to_wstring(c.blocks().size())
          + L"   |   Lines: " + std::to_wstring(stats.changed) + L" changed, " + std::to_wstring(stats.removed)
          + L" removed, " + std::to_wstring(stats.added) + L" added";
    }
    if (options_.ignoreWhitespace || options_.ignoreCase) {
        s += L", ignoring ";
        s += !options_.ignoreCase ? L"whitespace" : !options_.ignoreWhitespace ? L"case" : L"whitespace and case";
    }
    const TextLines &left = c.text(Left), &right = c.text(Right);
    if (left.count() > 0 && right.count() > 0 && left.endsWithNewline() != right.endsWithNewline()) {
        s += L"   |   Only one text ends with a line break";
    }
    SetWindowTextW(status_, s.c_str());
}
