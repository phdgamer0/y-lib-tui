# Tui: terminal user interfaces for y--

Built on [FTXUI](https://github.com/ArthurSonzogni/FTXUI) (v7.0.3, fetched by the build; no other dependency).
It replaces the old `Ncurses` library.

Everything is an object with methods: you make an element, a component or an app, and call methods on it.

```ymm
import Tui

let app = Tui.App(Tui.AppMode.FULLSCREEN)
let name = Tui.Input("", "your name")
let greet = Tui.Button("Greet", define lambda function(): { app.exit() })
let form = Tui.Vertical([name, greet])

define function draw(): {
    return Tui.Window("Hello", Tui.VBox([
        Tui.HBox(["Name: ", name]),
        Tui.Separator(),
        greet.styled(Tui.Style.CENTER)
    ]))
}

define function main(): {
    app.loop(Tui.Renderer(draw, form))
    println("hello, " + name.text())
}
```

An element printed once, without an App:

```ymm
import Tui

define function main(): {
    Tui.HBox([Tui.Text("ok").bold().color(Tui.Color.GREEN), Tui.Gauge(0.7).width(20)]).border().show()
}
```

## The objects

| Object | Made with | What it does |
|---|---|---|
| `Element` (base) | `Text`, `VText`, `Paragraph`, `Separator`, `Gauge`, `Spinner`, `Graph`, `Filler`, `Empty`, `HBox`, `VBox`, `DBox`, `HFlow`, `VFlow`, `Flexbox`, `GridBox`, `Window`, `Table.to_element()`, `Canvas.to_element()` | styles that return a new element (`bold`, `color`, `border`, `width`, `flex`, `center`, `frame`, `hyperlink`, ...); `to_screen`, `to_text`, `to_ansi`, `show`, `fit_size`, `reflect(box)` |
| `Component` (base) | `Button`, `Checkbox`, `Input`, `Menu`, `MenuEntry`, `Radiobox`, `Dropdown`, `Toggle`, `Slider`, `ResizableSplit`, `Collapsible`, `Maybe`, `Modal`, `Hoverable`, `FloatingWindow`, `Vertical`, `Horizontal`, `Tab`, `Stacked`, `Renderer`, `CatchEvent`, `Custom` | `render`, `on_event`, `styled`, `add`, `child_at`, `take_focus`, `is_focused`, `animate`; and the value of its own class: `Input.text`, `Checkbox.checked`, `Menu.selected`, `Slider.value`, ... |
| `App` | `Tui.App(AppMode.FULLSCREEN)` | `loop`, `run_once`, `exit`, `post`, `post_event`, `track_mouse`, `selection`, `with_restored_io`, `terminal_info` |
| `Screen` | `Screen(w, h)`, `element.to_screen()` | a grid of `Cell`s: `cell`, `set_cell`, `text`, `to_ansi`, `show`, `reset_position`, `set_cursor` |
| `Table`, `TableSelection` | `Table(rows)`, `table.select_row(0)` | borders, separators and styles per row, column, cell or rectangle |
| `Canvas` | `Canvas(width, height)` | dots (2 x 4 per cell) and blocks (2 x 2): `point`, `point_line`, `point_circle`, `block_ellipse`, `text`, `screen`; `Canvas.drawn_by(fn)` follows the window size |
| `Color`, `Cell`, `Gradient` | `Color(r, g, b)`, `Color.RED`, `Color.from_hsv(...)`, `Cell("x", Color.RED)`, `Gradient([...])` | value objects: `==` and `===` compare them; they print |
| `Event` | `Event(Key.RETURN)`, `Event("a")`, `Event.mouse(x, y, ...)` | what a component's function gets: fields `kind`, `key`, `character`, `raw`, `x`, `y`, `button`, `motion`, `shift`, `meta`, `control` |
| `Terminal` | used through the class | `Terminal.size()`, `color_support()`, `set_color_support(...)`, `quirk`, `string_width`, `glyphs` |
| `Animator`, `Box`, `FlexConfig` | `Animator(from, to, seconds)`, `Box()`, `FlexConfig(...)` | an eased number; a place on the screen filled in by `element.reflect(box)`; the settings of a `Flexbox` |

Fixed sets of values are y-- enums: `Tui.BorderStyle.ROUNDED`, `Direction`, `Align`, `Axis`, `Constraint`, `FlexDirection`,
`FlexWrap`, `Justify`, `AlignItems`, `AlignContent`, `CursorShape`, `ColorSupport`, `ColorKind`, `Quirk`, `AppMode`,
`ButtonStyle`, `InputStyle`, `MenuStyle`, `MouseButton`, `MouseMotion`, `Modifier`, `EventKind`, `Key` (special keys:
`Key.ARROW_UP`, `Key.CTRL_C`, `Key.F5`, ...), `Easing`, `Palette` (the 256 terminal colors: `Palette.DARK_OLIVE_GREEN1`)
and `Style` (the styles that need no argument: `Style.BOLD`, `Style.CENTER`; each is also the method of that name in
lower case). `Event.mouse` takes modifiers as separate arguments: `Event.mouse(3, 4, MouseButton.LEFT, MouseMotion.PRESSED, Modifier.SHIFT, Modifier.CONTROL)`.

## Values

- Where a color is asked: a `Color`, a `Palette` member (or an index 0 to 255), or a vector `<r, g, b>` / `<r, g, b, a>`.
  `Color.RED` and the other 15 basic colors follow the terminal's theme. `color.rgb()` gives `<r, g, b>`.
- Where an element is asked: an `Element`, a `str` (shown as text), or a `Component` (shown as it is drawn now).
- A style is a `Style` member or a function from element to element. A cell style is a `Color` (text color), a `Cell`
  (replaces the cell) or a dict that changes only what it names (`{"bold": true, "color": Color.RED}`; keys `color`,
  `bgcolor`, `character`, `bold`, `dim`, `italic`, `inverted`, `underlined`, `underlined_double`, `blink`,
  `strikethrough`, `automerge`).
- Sizes come back as built-in vectors: `Terminal.size()`, `screen.size()`, `element.fit_size()`, `window.position()`.
- Components with many options take a dict with snake_case keys and enum values:
  `Tui.Menu(["a", "b"], 0, {"style": Tui.MenuStyle.HORIZONTAL, "on_change": f})`, or by name: `Tui.Menu(["a", "b"], %style = Tui.MenuStyle.HORIZONTAL, %on_change = f)`
  (strict programs check every option's type). A key nobody asked for, or a value of the
  wrong kind, raises an error that names the key.
- Every wrong call raises a y-- error (a wrong type, a missing `None`, an index outside a list, a table, a canvas
  coordinate beyond +-100000); nothing crashes.

## No init, no cleanup

- The terminal is touched only while `App.loop()` runs (and between `run_once` calls); it is given back when the loop ends,
  an error ends it, or the `App` goes away. Elements, screens and tables never touch it.
- Every object frees what it holds when its last reference goes; `close()` exists but is optional.
- A component made here owns its value (a state kept alive by the component itself): read and change it with the
  methods of its class, never with a variable shared with FTXUI.

## How it runs

- A component's functions (`on_click`, `on_change`, `render`, `event`, ...) run on the program's thread inside
  `loop()` (through the kit's `Caller`), so they may use any variable.
- A y-- error inside one of them ends the loop; `loop()` (or `run_once`, `render`, `on_event`) raises it.
- `component.on_event(Key.RETURN)` and `Event.mouse(x, y)` drive a component without a terminal, for tests.
- Use one element in one place; build another for a second place.

## Building and testing

With `y---lang` and `y-lib-kit` next to this folder: `bash ../y-lib-kit/libtest.sh . ../y---lang` builds the
library, runs `tests/` on the VM, from `.ymc` and as a native executable, and writes `docs/` from the library's
own declarations (`docs/tui.txt`, `docs/tui.man`, `docs/tui.json`). The tests draw off screen (`to_text`, `to_screen`,
and an `App` of mode `FIXED`); they also pass under AddressSanitizer.

## Not covered

- `CaptureMouse` for dragging inside a `Custom` component, and `Parent()` of a component (FTXUI hands out a plain pointer).
- Helpers that y-- has another way for: wide-string conversion, the sorted color table of FTXUI's demo, the terminal
  detection internals (`TerminalInfo` setters, `ComputeColorSupport`; the results are in `Terminal.color_support()` and
  `App.terminal_info()`), `Screen::ApplyShader`.
- Spinner animations have no names in FTXUI: `Spinner(style, frame)` takes the index (0 to 21).
- The tests run the App only in a fixed size without a real terminal; full screen, mouse and Ctrl+Z on a real
  terminal were not run.

## Code of other projects

The library file contains FTXUI 7.0.3 on every system, linked statically. CMake downloads it from GitHub.

- FTXUI 7.0.3. MIT licence: [LICENSE](https://github.com/ArthurSonzogni/FTXUI/blob/v7.0.3/LICENSE).
