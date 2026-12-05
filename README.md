# Tui: terminal user interfaces for y--

Built on [FTXUI](https://github.com/ArthurSonzogni/FTXUI) (v7.0.3, fetched by the build; no other dependency).
It replaces the old `Ncurses` library.

- **Elements:** text, paragraphs, separators, gauges, spinners, graphs, borders, windows; `hbox`, `vbox`, `dbox`,
  `gridbox`, `flexbox`, `hflow`, `vflow`; flex sizing, frames that scroll, centering; bold, italic, colors from a
  name, `#rrggbb`, RGB, HSV or a gradient; links; the look of selected text.
- **Tables** with borders, separators and styles per row, column, cell or rectangle.
- **Canvas:** dots (2 x 4 per cell) and blocks (2 x 2): points, lines, circles, ellipses, text, colors.
- **Components:** button, checkbox, input (with password and multi-line), menu (with animated underline), radiobox,
  dropdown, toggle, slider, resizable split, collapsible, modal, maybe, hoverable, floating windows; containers
  `vertical`, `horizontal`, `tab`, `stacked`; `renderer`, `catchEvent`, and `custom` for components written in y--.
- **App:** full screen, inline, or fixed size; `loop` or `runOnce` from your own loop; posted functions and events;
  mouse; Ctrl+C / Ctrl+Z handling; giving the terminal back for a shell; terminal facts.
- **Output without an App:** `Tui.render`, `Tui.renderText`, `Tui.show`, and `Tui.draw` to inspect every cell.

```ymm
import Tui

let app = Tui.App("fullscreen")
let name = Tui.input("", "your name")
let greet = Tui.button("Greet", define lambda function(): { app.exit() })
let form = Tui.vertical([name, greet])

define function draw(): {
    return Tui.window("Hello", Tui.vbox([
        Tui.hbox(["Name: ", form.childAt(0).render()]),
        Tui.separator(),
        form.childAt(1).render().center()
    ]))
}

define function main(): {
    app.loop(Tui.renderer(draw, form))
    println("hello, " + name.text())
}
```

An element printed once, without an App:

```ymm
import Tui

define function main(): {
    Tui.show(Tui.hbox([Tui.text("ok").bold().color("Green"), Tui.gauge(0.7).width(20)]).border())
}
```

## How it runs

- A component's functions (`onClick`, `onChange`, `render`, `event`, ...) run on the program's thread inside
  `loop()`, so they may use any variable.
- A y-- error inside one of them ends the loop; `loop()` (or `runOnce`, `render`, `onEvent`) raises it.
- A component made here owns its value: read and change it with its methods (`input.text()`,
  `checkbox.setChecked(true)`, `menu.selected()`, `slider.value()`, ...).
- `component.onEvent("Return")` and `Tui.mouse(x, y)` drive a component without a terminal, for tests.
- Use one element in one place; build another for a second place.

## Building and testing

With `y---lang` and `y-lib-kit` next to this folder: `bash ../y-lib-kit/libtest.sh . ../y---lang` builds the
library, runs `tests/` on the VM, from `.ymc` and as a native executable, and writes `docs/` from the library's
own declarations (`docs/tui.txt`, `docs/tui.man`, `docs/tui.json`).

## Not covered

- `CaptureMouse` for dragging inside a `custom` component, and `Parent()` of a component.
- Helpers that y-- has another way for: wide-string conversion, the sorted color table of FTXUI's demo, the
  terminal detection internals (`TerminalInfo`, `ComputeColorSupport`; the results are in `Tui.colorSupport` and
  `App.terminalInfo`).
- The tests run the App only in a fixed size without a real terminal; full screen, mouse and Ctrl+Z on a real
  terminal were not run.
