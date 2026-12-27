#include "platform/win32/main_window.hpp"

#include <algorithm>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <optional>
#include <string_view>
#include <utility>

#include "core/text_decoding.hpp"
#include "platform/win32/dark_mode.hpp"
#include "platform/win32/file_reader.hpp"

namespace {

    constexpr wchar_t kTitle[] = L"Diff Checker";

    constexpr UINT_PTR kRecolorTimer = 1;
    constexpr UINT kRecolorDelay     = 150; // milliseconds after the last change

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
        IdStatus,
        IdLanguage,
        IdFont,
        IdTheme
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
    if (dark_) {
        if (const auto result = handleDark(message, w, l)) {
            return *result;
        }
    }
    switch (message) {
    case WM_CREATE:
        return onCreate() ? 0 : -1;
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
        SetFocus(showingDiff_ ? view_.hwnd() : panes_[Left].editor.hwnd());
        return 0;
    case WM_MOUSEWHEEL:
        if (showingDiff_) {
            return SendMessageW(view_.hwnd(), message, w, l);
        }
        break;
    case WM_TIMER:
        recolorEditors();
        return 0;
    case WM_SETTINGCHANGE:
    case WM_SYSCOLORCHANGE:
        if (wantsDark() != dark_) {
            updateTheme();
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

bool MainWindow::onCreate() {
    dpi_      = static_cast<int>(GetDpiForWindow(hwnd_));
    settings_ = loadSettings();
    darkBrush_.reset(CreateSolidBrush(kDarkWindow));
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
    for (const Side side : {Left, Right}) {
        if (!panes_[side].editor.create(hwnd_, IdEditLeft + static_cast<int>(side), instance_)) {
            return false;
        }
        updateLabel(side);
    }
    view_.create(hwnd_, IdView, instance_);
    view_.onBlockChanged = [this] { updateStatus(); };
    status_              = control(L"STATIC", L"", SS_NOPREFIX | SS_ENDELLIPSIS, IdStatus);
    font_                = control(L"BUTTON", L"&Font...", WS_TABSTOP | WS_GROUP, IdFont);
    theme_               = control(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP | WS_GROUP, IdTheme);
    for (const std::u16string_view choice : kThemeChoices) {
        SendMessageW(theme_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(choice.data()));
    }
    SendMessageW(theme_, CB_SETCURSEL, static_cast<WPARAM>(settings_.theme), 0);
    language_ = control(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP | WS_GROUP, IdLanguage);
    for (const std::u16string& choice : Documents::languageChoices()) {
        SendMessageW(language_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(choice.c_str()));
    }
    SendMessageW(language_, CB_SETCURSEL, 0, 0);

    updateFonts();
    updateTheme();
    DragAcceptFiles(hwnd_, TRUE);
    showEditors();
    return true;
}

void MainWindow::updateFonts() {
    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof metrics;
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0, static_cast<UINT>(dpi_));
    UniqueFont ui(CreateFontIndirectW(&metrics.lfMessageFont));
    UniqueFont mono(CreateFontW(-MulDiv(settings_.fontSize, dpi_, 720), 0, 0, 0, settings_.fontWeight,
        settings_.fontItalic ? TRUE : FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, settings_.fontFamily.c_str()));
    const auto apply = [](const HWND hwnd, const UniqueFont& font) {
        SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font.get()), TRUE);
    };
    for (const ToolbarItem& item : kToolbar) {
        apply(GetDlgItem(hwnd_, item.id), ui);
    }
    for (Pane& pane : panes_) {
        apply(pane.open, ui);
        apply(pane.label, ui);
        pane.editor.setFont(mono.get(), dpi_);
    }
    apply(status_, ui);
    apply(font_, ui);
    apply(theme_, ui);
    apply(language_, ui);
    view_.setFont(mono.get(), dpi_);
    uiFont_   = std::move(ui); // the old fonts are only freed once nothing uses them
    monoFont_ = std::move(mono);
    recolorEditors();
}

bool MainWindow::wantsDark() const {
    const bool chosen =
        settings_.theme == ThemeChoice::Dark || (settings_.theme == ThemeChoice::System && systemIsDark());
    return chosen && !highContrastIsOn();
}

void MainWindow::updateTheme() {
    dark_              = wantsDark();
    const Theme& theme = dark_ ? darkTheme() : lightTheme();
    setDarkTitleBar(hwnd_, dark_);
    setDarkMenus(dark_);
    for (HWND child = GetWindow(hwnd_, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        setDarkControl(child, dark_);
    }
    for (Pane& pane : panes_) {
        pane.editor.setTheme(theme);
    }
    view_.setTheme(theme);
    recolorEditors();
    RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
}

std::optional<LRESULT> MainWindow::handleDark(const UINT message, const WPARAM w, const LPARAM l) const {
    switch (message) {
    case WM_ERASEBKGND:
        {
            RECT client;
            GetClientRect(hwnd_, &client);
            FillRect(reinterpret_cast<HDC>(w), &client, darkBrush_.get());
            return 1;
        }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORLISTBOX:
        SetTextColor(reinterpret_cast<HDC>(w), kDarkText);
        SetBkColor(reinterpret_cast<HDC>(w), kDarkWindow);
        return reinterpret_cast<LRESULT>(darkBrush_.get());
    case WM_NOTIFY:
        {
            const auto* const header = reinterpret_cast<const NMHDR*>(l);
            if (header->code == NM_CUSTOMDRAW && (header->idFrom == IdIgnoreSpace || header->idFrom == IdIgnoreCase)) {
                return drawDarkCheckBox(*reinterpret_cast<const NMCUSTOMDRAW*>(l));
            }
            return std::nullopt;
        }
    default:
        return std::nullopt;
    }
}

void MainWindow::chooseFont() {
    LOGFONTW details{};
    GetObjectW(monoFont_.get(), sizeof details, &details);
    details.lfHeight = -MulDiv(settings_.fontSize, static_cast<int>(GetDpiForSystem()), 720); // what the dialog expects
    CHOOSEFONTW dialog{};
    dialog.lStructSize = sizeof dialog;
    dialog.hwndOwner   = hwnd_;
    dialog.lpLogFont   = &details;
    // Columns only line up in fixed-width fonts.
    dialog.Flags = CF_FIXEDPITCHONLY | CF_NOVERTFONTS | CF_NOSCRIPTSEL | CF_FORCEFONTEXIST | CF_INITTOLOGFONTSTRUCT;
    if (!ChooseFontW(&dialog)) {
        return;
    }
    settings_.fontFamily = details.lfFaceName;
    settings_.fontSize   = dialog.iPointSize;
    settings_.fontWeight = details.lfWeight;
    settings_.fontItalic = details.lfItalic != 0;
    saveSettings(settings_);
    updateFonts();
}

void MainWindow::layout() {
    RECT client;
    GetClientRect(hwnd_, &client);
    const int margin = scale(8), rowHeight = scale(26), statusHeight = scale(32);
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
        MoveWindow(pane.editor.hwnd(), editLeft, content, editRight - editLeft, contentHeight, TRUE);
    }
    MoveWindow(view_.hwnd(), 0, content, width, contentHeight, TRUE);
    const int languageLeft = width - margin - scale(150), bottomRow = client.bottom - statusHeight;
    const int themeLeft = languageLeft - scale(8 + 118), fontLeft = themeLeft - scale(8 + 64);
    MoveWindow(
        status_, margin, bottomRow + scale(8), std::max(0, fontLeft - 2 * margin), statusHeight - scale(8), TRUE);
    MoveWindow(font_, fontLeft, bottomRow + scale(3), scale(64), scale(25), TRUE);
    // For a drop-down list, the height includes the list.
    MoveWindow(theme_, themeLeft, bottomRow + scale(4), scale(118), scale(400), TRUE);
    MoveWindow(language_, languageLeft, bottomRow + scale(4), scale(150), scale(400), TRUE);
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
        if (const HWND list = GetFocus();
            (list == language_ || list == theme_) && SendMessageW(list, CB_GETDROPPEDSTATE, 0, 0)) {
            SendMessageW(list, WM_KEYDOWN, VK_ESCAPE, 0); // closes the list without choosing
        } else if (showingDiff_) {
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
            view_.goToBlock(view_.viewer().currentBlock() - 1);
        }
        break;
    case IdNext:
        if (showingDiff_) {
            view_.goToBlock(view_.viewer().currentBlock() + 1);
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
    case IdFont:
        chooseFont();
        break;
    case IdTheme:
        if (notification == CBN_SELCHANGE) {
            settings_.theme = themeChoice(static_cast<int>(SendMessageW(theme_, CB_GETCURSEL, 0, 0)));
            saveSettings(settings_);
            updateTheme();
        } else if (notification == CBN_CLOSEUP && showingDiff_) {
            SetFocus(view_.hwnd());
        }
        break;
    case IdLanguage:
        if (notification == CBN_SELCHANGE) {
            onLanguageChosen();
        } else if (notification == CBN_CLOSEUP && showingDiff_) {
            SetFocus(view_.hwnd()); // so that the arrow keys and the wheel scroll again
        }
        break;
    case IdSelectAll:
        for (const Pane& pane : panes_) {
            if (GetFocus() == pane.editor.hwnd()) {
                pane.editor.selectAll();
            }
        }
        break;
    case IdEditLeft:
    case IdEditRight:
        if (notification == EN_CHANGE) {
            onEdited(static_cast<Side>(id - IdEditLeft));
        }
        break;
    default:
        break;
    }
}

void MainWindow::onEdited(const Side side) {
    panes_[side].editor.textChanged();
    panes_[side].recolored = false;
    SetTimer(hwnd_, kRecolorTimer, kRecolorDelay, nullptr); // starts again with every key, so typing stays fast
    if (documents_.hasFile(side) && documents_.edited(side, panes_[side].editor.isEmpty())) {
        updateLabel(side);
    }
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
    Comparison comparison(panes_[Left].editor.text(), panes_[Right].editor.text(), options_);
    showingDiff_              = true;
    const BOOL hasDifferences = !comparison.blocks().empty();
    view_.setComparison(std::move(comparison));
    applyLanguages();
    for (const Pane& pane : panes_) {
        ShowWindow(pane.editor.hwnd(), SW_HIDE);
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
        ShowWindow(pane.editor.hwnd(), SW_SHOW);
    }
    ShowWindow(view_.hwnd(), SW_HIDE);
    SetDlgItemTextW(hwnd_, IdToggle, L"&Compare (F5)");
    SetFocus(panes_[Left].editor.hwnd());
    for (const int id : {IdPrevious, IdNext, IdCopy}) {
        EnableWindow(GetDlgItem(hwnd_, id), FALSE);
    }
    recolorEditors();
}

void MainWindow::refreshDiff() {
    if (showingDiff_) {
        showDiff();
    }
}

void MainWindow::setEditText(const Side side, const std::u16string& text) {
    panes_[side].editor.setText(text);
    panes_[side].recolored = false;
}

// Colours the panes for their current text and language.
void MainWindow::recolorEditors() {
    KillTimer(hwnd_, kRecolorTimer);
    if (showingDiff_) {
        return; // showEditors does this later
    }
    for (const Side side : {Left, Right}) {
        if (!panes_[side].recolored) {
            editorColors_.setText(side, panes_[side].editor.textForColors());
            panes_[side].recolored = true;
        }
    }
    editorColors_.update(documents_);
    for (const Side side : {Left, Right}) {
        panes_[side].editor.setColors(editorColors_, side);
    }
    updateStatus();
}

bool MainWindow::loadFile(const Side side, const std::wstring& path) {
    std::wstring error;
    std::optional<LoadedText> file = loadTextFile(path, error);
    if (!file) {
        MessageBoxW(hwnd_, (L"Could not open this file:\n" + path + L"\n\n" + error).c_str(), kTitle, MB_ICONWARNING);
        return false;
    }
    setEditText(side, file->text);
    documents_.loaded(side, asUtf16(path.c_str()), std::move(file->description));
    updateLabel(side);
    recolorEditors();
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

void MainWindow::onLanguageChosen() {
    documents_.chooseLanguage(static_cast<int>(SendMessageW(language_, CB_GETCURSEL, 0, 0)));
    if (showingDiff_) {
        applyLanguages();
        updateStatus();
    } else {
        recolorEditors();
    }
}

void MainWindow::applyLanguages() {
    const Comparison& comparison = view_.viewer().comparison();
    view_.setLanguages(documents_.languages(comparison.text(Left), comparison.text(Right)));
}

void MainWindow::swapSides() {
    const std::u16string left = panes_[Left].editor.text(), right = panes_[Right].editor.text();
    setEditText(Left, right);
    setEditText(Right, left);
    documents_.swapSides();
    updateLabel(Left);
    updateLabel(Right);
    recolorEditors();
    refreshDiff();
}

void MainWindow::copyDiff() {
    const Comparison& comparison = view_.viewer().comparison();
    if (!showingDiff_ || comparison.blocks().empty()) {
        return;
    }
    const bool copied = copyToClipboard(hwnd_, documents_.unifiedDiff(comparison));
    SetWindowTextW(status_, asWide(copied ? kCopiedStatus : kNotCopiedStatus));
}

void MainWindow::updateLabel(const Side side) const {
    SetWindowTextW(panes_[side].label, asWide(documents_.label(side).c_str()));
}

void MainWindow::updateStatus() {
    const Comparison& comparison = view_.viewer().comparison();
    const auto language          = [&](const auto& texts) {
        return documents_.foundLanguage(texts.text(Left), texts.text(Right));
    };
    const std::u16string text =
        showingDiff_ ? comparisonStatus(comparison, view_.viewer().currentBlock(), options_, language(comparison))
                     : editingStatus(language(editorColors_));
    SetWindowTextW(status_, asWide(text.c_str()));
}
