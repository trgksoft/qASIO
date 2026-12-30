// Copyright (C) 2026 Hyunwoo Park
//
// This file is part of qASIO.
//
// qASIO is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// qASIO is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with qASIO.  If not, see <http://www.gnu.org/licenses/>.
//


#ifndef TRGKASIO_DIALOGLAYOUT_H
#define TRGKASIO_DIALOGLAYOUT_H

#include <Windows.h>
#include <string>
#include <vector>

/**
 * Creates the child controls of a window and places them in nested rows and
 * columns. Sizes come from the measured text, so they follow the language and DPI.
 *
 * Lengths are in 96 DPI pixels, except where noted. Controls use the system
 * message font at the window's DPI.
 *
 * In a column, items are as wide as the column. In a row, items have their own
 * width and are centered vertically, and those with `Options::fill` share the rest.
 */
class DialogLayout {
public:
    using Node = size_t;

    /** The outermost column. */
    static constexpr Node kRoot = 0;

    struct Options {
        /** Space before the item: above it in a column, to its left in a row. */
        int gap = 8;
        /** Extra space on the left. */
        int indent = 0;
        /** Takes the remaining width of a row. */
        bool fill = false;
        /** Fixed size; 0 means the natural one. */
        int width = 0;
        int height = 0;
        /** Right-aligns the item in a column, at its own width. */
        bool alignRight = false;
        /** Aligns the item to the top of a row. */
        bool alignTop = false;
        /** Stretches the item to the height of its row. */
        bool fillHeight = false;
    };

    explicit DialogLayout(HWND hWnd, int margin = 0);

    ~DialogLayout();

    DialogLayout(const DialogLayout &) = delete;

    DialogLayout &operator=(const DialogLayout &) = delete;

    Node row(Node parent, const Options &options);

    Node column(Node parent, const Options &options);

    /** One line of text. */
    HWND label(Node parent, const std::wstring &text, const Options &options);

    /** Text that wraps to the width it gets. */
    HWND note(Node parent, const std::wstring &text, const Options &options, int id = -1);

    HWND checkbox(Node parent, int id, const std::wstring &text, const Options &options);

    HWND button(Node parent, int id, const std::wstring &text, const Options &options, bool isDefault = false);

    /** A drop-down list. */
    HWND combo(Node parent, int id, const Options &options);

    /** A one-line input such as an edit or hotkey control. */
    HWND field(Node parent, int id, LPCWSTR className, DWORD style, const Options &options);

    /** A list box; set `Options::height`. */
    HWND listBox(Node parent, int id, const Options &options);

    /** Any other control. Its size is `Options`, or what setPixelSize() sets. */
    HWND control(Node parent, int id, LPCWSTR className, DWORD style, const Options &options);

    /** A scoped view of the layout: every call places into `parent`. */
    class Scope {
    public:
        Scope(DialogLayout &layout, Node parent) : _layout(layout), _parent(parent) {}

        Node row(const Options &options = {}) { return _layout.row(_parent, options); }
        Node column(const Options &options = {}) { return _layout.column(_parent, options); }

        /** Creates a row and runs `fn` inside it; returns the row node. */
        template<typename Fn>
        Node row(const Options &options, Fn fn) {
            auto node = row(options);
            scope(node, fn);
            return node;
        }

        /** Creates a column and runs `fn` inside it; returns the column node. */
        template<typename Fn>
        Node column(const Options &options, Fn fn) {
            auto node = column(options);
            scope(node, fn);
            return node;
        }

        HWND label(const std::wstring &text, const Options &options = {}) {
            return _layout.label(_parent, text, options);
        }
        HWND note(const std::wstring &text, const Options &options = {}, int id = -1) {
            return _layout.note(_parent, text, options, id);
        }
        HWND checkbox(int id, const std::wstring &text, const Options &options = {}) {
            return _layout.checkbox(_parent, id, text, options);
        }
        HWND button(int id, const std::wstring &text, const Options &options = {}, bool isDefault = false) {
            return _layout.button(_parent, id, text, options, isDefault);
        }
        HWND combo(int id, const Options &options = {}) { return _layout.combo(_parent, id, options); }
        HWND field(int id, LPCWSTR className, DWORD style, const Options &options = {}) {
            return _layout.field(_parent, id, className, style, options);
        }
        HWND listBox(int id, const Options &options = {}) { return _layout.listBox(_parent, id, options); }
        HWND control(int id, LPCWSTR className, DWORD style, const Options &options = {}) {
            return _layout.control(_parent, id, className, style, options);
        }

        /** Opens a nested scope under `child`. */
        template<typename Fn>
        void scope(Node child, Fn fn) {
            Scope nested(_layout, child);
            fn(nested);
        }

    private:
        DialogLayout &_layout;
        Node _parent;
    };

    /** Runs `fn` with a Scope rooted at `parent`; calls inside place into it. */
    template<typename Fn>
    void scope(Node parent, Fn fn) {
        Scope scope(*this, parent);
        fn(scope);
    }

    /** Sets a control's fixed size in physical pixels. */
    void setPixelSize(HWND hControl, SIZE size);

    /**
     * Places the controls.
     * @param width client width, in physical pixels
     * @return the client height needed, in physical pixels
     */
    int arrange(int width);

    /** Switches the font and sizes to a new DPI. Call arrange() afterwards. */
    void setDpi(UINT dpi);

    /** The margin around the root column, in physical pixels. */
    int margin() const { return scale(_margin); }

    /** Converts a length from 96 DPI to physical pixels. */
    int scale(int length) const { return MulDiv(length, (int) _dpi, 96); }

private:
    enum class Kind { Row, Column, Label, Note, Checkbox, Button, Combo, Field, Fixed };

    struct Item {
        Kind kind;
        Node parent;
        Options options;
        HWND hWnd = nullptr;
        SIZE pixelSize = {0, 0};
    };

    HWND add(Kind kind, Node parent, int id, LPCWSTR className, const std::wstring &text, DWORD style,
             const Options &options, DWORD exStyle = 0);

    /** @param width wrapping width of a Note, or 0 if it isn't known yet */
    SIZE measure(HDC hdc, const Item &item, int width) const;

    HWND _hWnd;
    int _margin;
    UINT _dpi;
    HFONT _font = nullptr;
    std::vector<Item> _items;
};

#endif //TRGKASIO_DIALOGLAYOUT_H
