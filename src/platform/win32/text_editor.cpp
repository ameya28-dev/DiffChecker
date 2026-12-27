#include "platform/win32/text_editor.hpp"

#include <algorithm>
#include <cstring>
#include <string_view>

#include "core/text_decoding.hpp"
#include "core/unicode.hpp"
#include "platform/win32/win32_util.hpp"

namespace {

    constexpr GUID kTextDocumentId{0x8CC497C0, 0xA1DF, 0x11CE, {0x80, 0x98, 0x00, 0xAA, 0x00, 0x47, 0xBE, 0x5D}};
    constexpr UINT kUtf16CodePage = 1200;
    constexpr int kExtraLines     = 50; // coloured above and below what is on screen

    enum MenuId { MenuUndo = 1, MenuRedo, MenuCut, MenuCopy, MenuPaste, MenuDelete, MenuSelectAll };

    using Font      = std::unique_ptr<ITextFont, ComRelease>;
    using TextRange = std::unique_ptr<ITextRange, ComRelease>;

    bool isDown(const int key) {
        return GetKeyState(key) < 0;
    }

    void setColor(ITextDocument& document, const long begin, const long end, const Color color) {
        ITextRange* range = nullptr;
        if (FAILED(document.Range(begin, end, &range))) {
            return;
        }
        const TextRange ownedRange(range);
        ITextFont* font = nullptr;
        if (FAILED(range->GetFont(&font))) {
            return;
        }
        const Font ownedFont(font);
        font->SetForeColor(static_cast<long>(RGB(color.red, color.green, color.blue)));
    }

    LRESULT textLength(const HWND hwnd) {
        const GETTEXTLENGTHEX measure{GTL_PRECISE | GTL_NUMCHARS, kUtf16CodePage};
        return SendMessageW(hwnd, EM_GETTEXTLENGTHEX, reinterpret_cast<WPARAM>(&measure), 0);
    }

    bool hasSelection(const HWND hwnd) {
        CHARRANGE selection{};
        SendMessageW(hwnd, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&selection));
        return selection.cpMin != selection.cpMax;
    }

    DWORD CALLBACK readChunk(const DWORD_PTR source, BYTE* const target, const LONG size, LONG* const copied) {
        auto& rest         = *reinterpret_cast<std::u16string_view*>(source);
        const size_t count = std::min(rest.size(), static_cast<size_t>(size) / sizeof(char16_t));
        std::memcpy(target, rest.data(), count * sizeof(char16_t));
        rest.remove_prefix(count);
        *copied = static_cast<LONG>(count * sizeof(char16_t));
        return 0;
    }

    // Other ways to set text would read text that starts with "{\\rtf" as formatting.
    void insertText(const HWND hwnd, const WPARAM format, std::u16string_view text) {
        EDITSTREAM stream{reinterpret_cast<DWORD_PTR>(&text), 0, readChunk};
        SendMessageW(hwnd, EM_STREAMIN, format | SF_UNICODE, reinterpret_cast<LPARAM>(&stream));
    }

    std::u16string readText(const HWND hwnd, const DWORD lengthFlags, const DWORD textFlags) {
        const GETTEXTLENGTHEX measure{lengthFlags | GTL_PRECISE | GTL_NUMCHARS, kUtf16CodePage};
        const LRESULT length = SendMessageW(hwnd, EM_GETTEXTLENGTHEX, reinterpret_cast<WPARAM>(&measure), 0);
        std::u16string s(static_cast<size_t>(std::max<LRESULT>(0, length)), u'\0');
        GETTEXTEX request{};
        request.cb       = static_cast<DWORD>((s.size() + 1) * sizeof(char16_t));
        request.flags    = textFlags;
        request.codepage = kUtf16CodePage;
        const LRESULT copied =
            SendMessageW(hwnd, EM_GETTEXTEX, reinterpret_cast<WPARAM>(&request), reinterpret_cast<LPARAM>(s.data()));
        s.resize(static_cast<size_t>(copied));
        return s;
    }

} // namespace

HWND TextEditor::create(const HWND parent, const int id, const HINSTANCE instance) {
    // Stays loaded for as long as the program runs.
    static const HMODULE library = LoadLibraryExW(L"Msftedit.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!library) {
        return nullptr;
    }
    constexpr DWORD kStyle = WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_TABSTOP | WS_VSCROLL | WS_HSCROLL
                           | ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_NOHIDESEL
                           | ES_NOOLEDRAGDROP; // so that dropped files reach the main window
    hwnd_ = CreateWindowExW(0, MSFTEDIT_CLASS, L"", kStyle, 0, 0, 0, 0, parent,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
    if (!hwnd_) {
        return nullptr;
    }
    SendMessageW(hwnd_, EM_EXLIMITTEXT, 0, 0x7FFFFFFE);
    SendMessageW(hwnd_, EM_SETTARGETDEVICE, 0, 1); // never wrap lines
    SendMessageW(hwnd_, EM_SETUNDOLIMIT, 1000, 0);
    IUnknown* ole = nullptr;
    SendMessageW(hwnd_, EM_GETOLEINTERFACE, 0, reinterpret_cast<LPARAM>(&ole));
    // cppcheck-suppress knownConditionTrueFalse ; it does not know that the message sets the pointer
    if (ole) {
        const std::unique_ptr<IUnknown, ComRelease> owned(ole);
        void* document = nullptr;
        if (SUCCEEDED(ole->QueryInterface(kTextDocumentId, &document))) {
            document_.reset(static_cast<ITextDocument*>(document));
        }
    }
    SetWindowSubclass(hwnd_, procedure, 1, reinterpret_cast<DWORD_PTR>(this));
    enableEvents(true);
    return hwnd_;
}

void TextEditor::setFont(const HFONT font, const int dpi) {
    LOGFONTW details{};
    GetObjectW(font, sizeof details, &details);
    weight_ = details.lfWeight;
    enableEvents(false);
    SendMessageW(hwnd_, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    enableEvents(true);
    const int margin = MulDiv(6, dpi, 96);
    SendMessageW(hwnd_, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(margin, margin));
    applyFormat();
    if (document_) {
        const HDC dc      = GetDC(hwnd_);
        const HGDIOBJ old = SelectObject(dc, font);
        TEXTMETRICW metrics{};
        GetTextMetricsW(dc, &metrics);
        SelectObject(dc, old);
        ReleaseDC(hwnd_, dc);
        const auto tab = static_cast<float>(metrics.tmAveCharWidth * kTabWidth); // in pixels
        document_->SetDefaultTabStop(tab * 72.0F / static_cast<float>(dpi));
    }
}

void TextEditor::setTheme(const Theme& theme) {
    theme_ = &theme;
    applyFormat();
}

// Sets what WM_SETFONT resets or leaves out: the colour of plain text, and weights other than normal and bold.
void TextEditor::applyFormat() const {
    const Color back = theme_->background, plain = theme_->text;
    CHARFORMAT2W format{};
    format.cbSize      = sizeof format;
    format.dwMask      = CFM_COLOR | CFM_WEIGHT;
    format.crTextColor = RGB(plain.red, plain.green, plain.blue);
    format.wWeight     = static_cast<WORD>(weight_);
    enableEvents(false);
    if (document_) {
        document_->Undo(tomSuspend, nullptr);
    }
    SendMessageW(hwnd_, EM_SETBKGNDCOLOR, 0, static_cast<LPARAM>(RGB(back.red, back.green, back.blue)));
    SendMessageW(hwnd_, EM_SETCHARFORMAT, SCF_DEFAULT, reinterpret_cast<LPARAM>(&format));
    SendMessageW(hwnd_, EM_SETCHARFORMAT, SCF_ALL, reinterpret_cast<LPARAM>(&format));
    if (document_) {
        document_->Undo(tomResume, nullptr);
    }
    enableEvents(true);
}

void TextEditor::setText(const std::u16string& newText) {
    textChanged();
    enableEvents(false);
    SendMessageW(hwnd_, WM_SETREDRAW, FALSE, 0);
    insertText(hwnd_, SF_TEXT, newText);
    SendMessageW(hwnd_, EM_SETSEL, 0, 0);
    SendMessageW(hwnd_, EM_SCROLLCARET, 0, 0);
    SendMessageW(hwnd_, EM_EMPTYUNDOBUFFER, 0, 0);
    SendMessageW(hwnd_, WM_SETREDRAW, TRUE, 0);
    enableEvents(true);
    InvalidateRect(hwnd_, nullptr, TRUE);
}

std::u16string TextEditor::text() const {
    return readText(hwnd_, GTL_USECRLF, GT_USECRLF);
}

std::u16string TextEditor::textForColors() const {
    return readText(hwnd_, GTL_DEFAULT, GT_DEFAULT);
}

bool TextEditor::isEmpty() const {
    return textLength(hwnd_) == 0;
}

void TextEditor::selectAll() const {
    SendMessageW(hwnd_, EM_SETSEL, 0, textLength(hwnd_));
}

void TextEditor::setColors(EditorColors& colors, const Side side) {
    colors_  = &colors;
    side_    = side;
    colored_ = {};
    colorVisibleLines();
}

void TextEditor::textChanged() {
    colors_ = nullptr;
}

LRESULT CALLBACK TextEditor::procedure(
    const HWND, const UINT message, const WPARAM w, const LPARAM l, UINT_PTR, const DWORD_PTR self) {
    return reinterpret_cast<TextEditor*>(self)->handle(message, w, l);
}

LRESULT TextEditor::handle(const UINT message, const WPARAM w, const LPARAM l) {
    switch (message) {
    case WM_PAINT:
        colorVisibleLines();
        break;
    case WM_GETDLGCODE:
        {
            // Tab is text here. Shift+Tab and Ctrl+Tab move to other controls.
            const LRESULT code = DefSubclassProc(hwnd_, message, w, l);
            if (w == VK_TAB && isDown(VK_SHIFT)) {
                return code & ~static_cast<LRESULT>(DLGC_WANTTAB | DLGC_WANTALLKEYS | DLGC_WANTMESSAGE);
            }
            return code | DLGC_WANTTAB | DLGC_WANTALLKEYS;
        }
    case WM_KEYDOWN:
        if (!isDown(VK_CONTROL) && !isDown(VK_MENU)) {
            if (w == VK_TAB && !isDown(VK_SHIFT)) { // the control ignores it when its parent handles Tab
                insertText(hwnd_, SF_TEXT | SFF_SELECTION, u"\t");
                SendMessageW(hwnd_, EM_SCROLLCARET, 0, 0);
                return 0;
            }
            if (w == VK_INSERT && isDown(VK_SHIFT)) {
                paste();
                return 0;
            }
            if (w == VK_DELETE && isDown(VK_SHIFT)) {
                copy(true);
                return 0;
            }
        }
        if (isDown(VK_CONTROL) && !isDown(VK_MENU) && onControlKey(w)) { // Ctrl+Alt types characters
            return 0;
        }
        break;
    case WM_CHAR:
        if (w == L'\t' || w == 0x7F || (w < L' ' && isDown(VK_CONTROL))) {
            return 0; // already done for WM_KEYDOWN
        }
        if (w >= L' ' && hasSelection(hwnd_)) { // the control would keep a line break at the end of the selection
            const auto typed = static_cast<char16_t>(w);
            if (!isHighSurrogate(typed)) { // half a character has to go through the control
                insertText(hwnd_, SF_TEXT | SFF_SELECTION, {&typed, 1});
                return 0;
            }
        }
        break;
    case WM_PASTE:
        paste();
        return 0;
    case WM_CONTEXTMENU:
        showMenu({GET_X_LPARAM(l), GET_Y_LPARAM(l)});
        return 0;
    default:
        break;
    }
    return DefSubclassProc(hwnd_, message, w, l);
}

// Returns whether the control must not see the key. It has shortcuts for formatting, which plain text cannot have.
bool TextEditor::onControlKey(const WPARAM key) const {
    const bool shift = isDown(VK_SHIFT);
    switch (key) {
    case VK_BACK:
    case VK_DELETE:
    case VK_LEFT:
    case VK_RIGHT:
    case VK_UP:
    case VK_DOWN:
    case VK_HOME:
    case VK_END:
    case VK_PRIOR:
    case VK_NEXT:
        return false;
    case VK_INSERT:
    case 'C':
        copy(false);
        return true;
    case 'X':
        copy(true);
        return true;
    case 'Y':
        SendMessageW(hwnd_, EM_REDO, 0, 0);
        return true;
    case 'Z':
        SendMessageW(hwnd_, shift ? EM_REDO : EM_UNDO, 0, 0);
        return true;
    case 'V':
        paste();
        return true;
    case VK_TAB:
        SetFocus(GetNextDlgTabItem(GetParent(hwnd_), hwnd_, shift ? TRUE : FALSE));
        return true;
    default:
        return true;
    }
}

void TextEditor::copy(const bool andDelete) const {
    CHARRANGE selection{};
    SendMessageW(hwnd_, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&selection));
    const auto length = static_cast<LONG>(textLength(hwnd_));
    if (selection.cpMax > length) { // it includes the control's own end mark, which would add a line break
        SendMessageW(hwnd_, EM_SETSEL, static_cast<WPARAM>(std::min(selection.cpMin, length)), length);
    }
    SendMessageW(hwnd_, andDelete ? WM_CUT : WM_COPY, 0, 0);
}

// Pastes only text, and makes every line break the same.
void TextEditor::paste() const {
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT) || !OpenClipboard(hwnd_)) {
        return;
    }
    std::u16string pasted;
    if (const HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
        if (const auto* chars = static_cast<const wchar_t*>(GlobalLock(data))) {
            pasted = withLineBreaks(asUtf16(chars), LineBreak::CrLf);
            GlobalUnlock(data);
        }
    }
    CloseClipboard();
    insertText(hwnd_, SF_TEXT | SFF_SELECTION, pasted);
    SendMessageW(hwnd_, EM_SCROLLCARET, 0, 0);
}

// Rich edit controls have no menu of their own.
void TextEditor::showMenu(POINT position) const {
    if (position.x == -1 && position.y == -1) { // from the keyboard: show it at the caret
        GetCaretPos(&position);
        ClientToScreen(hwnd_, &position);
    }
    const bool selected = hasSelection(hwnd_);
    const auto enabled  = [](const bool on) { return static_cast<UINT>(on ? MF_ENABLED : MF_GRAYED); };
    const HMENU menu    = CreatePopupMenu();
    AppendMenuW(menu, enabled(SendMessageW(hwnd_, EM_CANUNDO, 0, 0) != 0), MenuUndo, L"&Undo\tCtrl+Z");
    AppendMenuW(menu, enabled(SendMessageW(hwnd_, EM_CANREDO, 0, 0) != 0), MenuRedo, L"&Redo\tCtrl+Y");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, enabled(selected), MenuCut, L"Cu&t\tCtrl+X");
    AppendMenuW(menu, enabled(selected), MenuCopy, L"&Copy\tCtrl+C");
    AppendMenuW(menu, enabled(IsClipboardFormatAvailable(CF_UNICODETEXT) != FALSE), MenuPaste, L"&Paste\tCtrl+V");
    AppendMenuW(menu, enabled(selected), MenuDelete, L"&Delete\tDel");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_ENABLED, MenuSelectAll, L"Select &all\tCtrl+A");
    const int choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, position.x, position.y, 0, hwnd_, nullptr);
    DestroyMenu(menu);
    switch (choice) {
    case MenuUndo:
        SendMessageW(hwnd_, EM_UNDO, 0, 0);
        break;
    case MenuRedo:
        SendMessageW(hwnd_, EM_REDO, 0, 0);
        break;
    case MenuCut:
        copy(true);
        break;
    case MenuCopy:
        copy(false);
        break;
    case MenuPaste:
        paste();
        break;
    case MenuDelete:
        SendMessageW(hwnd_, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(L""));
        break;
    case MenuSelectAll:
        selectAll();
        break;
    default:
        break;
    }
}

void TextEditor::colorVisibleLines() {
    if (!colors_ || !document_ || colors_->text(side_).count() == 0) {
        return;
    }
    RECT client;
    GetClientRect(hwnd_, &client);
    POINTL corner{0, client.bottom};
    const LRESULT firstLine  = SendMessageW(hwnd_, EM_GETFIRSTVISIBLELINE, 0, 0);
    const LRESULT begin      = SendMessageW(hwnd_, EM_LINEINDEX, static_cast<WPARAM>(firstLine), 0);
    const LRESULT end        = SendMessageW(hwnd_, EM_CHARFROMPOS, 0, reinterpret_cast<LPARAM>(&corner));
    const TextLines& content = colors_->text(side_);
    const Range visible{content.lineAt(static_cast<int>(begin)), content.lineAt(static_cast<int>(end)) + 1};
    if (visible.begin >= colored_.begin && visible.end <= colored_.end) {
        return;
    }
    const Range wanted{std::max(0, visible.begin - kExtraLines), std::min(content.count(), visible.end + kExtraLines)};
    colored_ = wanted;
    colorLines(wanted);
}

void TextEditor::colorLines(const Range lines) {
    const TextLines& content = colors_->text(side_);
    long count               = 0;
    enableEvents(false); // changing a colour counts as a change
    document_->Freeze(&count);
    document_->Undo(tomSuspend, nullptr);
    const int last = lines.end - 1;
    setColor(*document_, content.start(lines.begin), content.start(last) + static_cast<long>(content.line(last).size()),
        theme_->text);
    for (int line = lines.begin; line < lines.end; ++line) {
        const long start = content.start(line);
        for (const StyledRun& run : colors_->runs(side_, line)) {
            setColor(*document_, start + run.begin, start + run.end, theme_->styled(run.style));
        }
    }
    document_->Undo(tomResume, nullptr);
    document_->Unfreeze(&count);
    enableEvents(true);
}

void TextEditor::enableEvents(const bool enabled) const {
    SendMessageW(hwnd_, EM_SETEVENTMASK, 0, enabled ? ENM_CHANGE : ENM_NONE);
}
