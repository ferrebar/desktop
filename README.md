# Ferrebar desktop

[ferrebar/desktop](https://pkg.ferron-lang.dev/@ferrebar/desktop) · `anvil add ferrebar/desktop`

A Linux host for GPU-drawn Ferron applications. GLFW creates the OS
window. Vulkan paints every control. The same [volume component](https://github.com/ferrebar/mixer/blob/main/src/lib.fer)
can also run as an in-game overlay.

![The volume panel and single-line preset editor](https://raw.githubusercontent.com/ferrebar/desktop/main/examples/mixer/mixer.png)

## Try it

From the source package, use Ferron and Anvil 0.11.0-alpha.5 with a C
compiler. Install the development files for GLFW 3.4, Vulkan, X11, GTK 3,
GLib, ATK, the AT-SPI bridge, FreeType, HarfBuzz, FriBidi and Fontconfig.
Install a system sans-serif font. The [mixer](examples/mixer/src/main.fer)
also links OpenAL Soft and libsndfile. On a system with a different GTK
include layout, inspect `native/includes.py` and regenerate the header
forwarders with the system development packages installed.

```sh
(cd examples/counter && anvil run --release)
(cd examples/mixer && anvil run --release)
(cd examples/frame && anvil run --release)
scripts/package  # requires Python 3.11+
```

In the extracted Linux archive run `./mixdesk` with the shared libraries
above and a Vulkan driver installed. The preview note is embedded. Drag
the slider or use the arrow keys. Tab and Shift+Tab move focus. Enter
or Space activates the button. Edit the preset using Shift selection,
Ctrl+A/C/X/V, Ctrl+Z, Ctrl+Y or Ctrl+Shift+Z. The name lasts for this run.
F12 toggles inspection under the pointer. Escape cancels composition,
clears focus or closes an unfocused window. The mixer supports
`--large` (1.5×), `--reduce-motion` and `--mute` (skip audio device).

## Build an application

Start with the [counter](examples/counter/src/main.fer). Run `anvil add ferrebar/ui` to import the view types directly.

![Two buttons with the first focused](https://raw.githubusercontent.com/ferrebar/desktop/main/examples/counter/counter.png)

1. Keep long-lived data in your own model. Define a message type. Write
   `render(model, cx: mut View[Msg])` to declare controls and
   `update(model: mut Model, msg: Msg)` to apply one message.
2. Create `WindowSpec.new(title, width, height)`. Optional fields include
   `theme`, `background`, `reduced_motion`, `scale`, `escape_closes`,
   `capacity` and `install`. Zero scale follows the OS. The install callback
   receives the device and painter each time the target is created. Use
   it to register [custom materials](https://github.com/ferrebar/ui-vk/blob/main/README.md#material-abi-v1).
3. Call `desktop.run(env, spec, model, render, update)?` on the main
   thread. The report contains the final model and frame statistics.
   `run_with` accepts an extra resource and a pump function. Return true
   from the pump when it changes the model. Post `desktop.wake()` after
   delivering background work while the window is alive.
4. For an existing Vulkan application, use [ui_vk](https://github.com/ferrebar/ui-vk) to record
   the same scene into your own command buffer.

## App gestures and custom chrome

The [Palette example](examples/frame/src/main.fer) combines a native
window, three image swatches, an editor and two shortcuts. Right-click and
press F6 to change the counters. F6 leaves the counters alone while
editing the palette name.

![Palette under Openbox](https://raw.githubusercontent.com/ferrebar/desktop/main/examples/frame/palette.png)

```fer
var spec = WindowSpec.new("Palette", 480, 340)
spec.custom_frame = true
spec.pump_ms = 30
spec.images = [coral, honey, mint]
let report = run_interactive(env, spec, model, render, update, Unit, Some(pump), input, resize)?
```

- `resize(mut model, width: f32, height: f32, custom_frame: Bool)`
  runs before the first render and before layout when the logical size
  changes. A zero-sized framebuffer suspends layout. The last argument
  says whether to draw the window controls.
- `input(mut model, event: InputEvent) -> Response` runs before widgets.
  `Response.new(consume, rebuild)` lets you stop propagation and
  refresh the model independently. Consuming a key press also skips the
  associated character. Blur always resets capture and composition.
- `event.kind` covers Move, Down, Up, Wheel, Press, Repeat, Release and
  Blur. Coordinates `x, y` are logical units from the top left.
  `dx, dy` are GLFW scroll offsets. `time` counts milliseconds since
  launch. Keys and buttons use GLFW codes (left 0, right 1, middle 2).
  Check `ctrl`, `shift`, `alt`, `super_key` and `editing` to avoid
  taking over editor shortcuts.
- Set `spec.coalesce_motion = true` for panels that track the latest pointer
  position. The host dispatches the last move in each consecutive run per
  poll. Buttons, scroll, keys, text and resize events always keep their
  order and preceding coordinates. The default is false so drawing tools
  can consume individual samples.
- Set `response.cursor` to override the widget cursor. Values are
  −1 automatic, 0 arrow, 1 text, 2 pointer, 3 horizontal resize,
  4 vertical resize, 5 grab, 6 grabbing, 7 NW–SE and 8 NE–SW.
- With a positive `pump_ms`, the main thread calls the optional pump
  on the first cycle and periodically thereafter. Missed intervals
  coalesce. Return false to keep the window idle. Zero retains the
  event-driven behavior of `run_with`. Both runners honor this setting.
- `images` holds static RGBA textures in order, starting at ID 1.
  `cx.image` and custom `scene.glyph` masks share those IDs. The text
  provider reserves its own pages after them. Supply `spec.materials`
  for consecutive custom shader IDs starting at 2. Material 1 is the
  built-in meter. On each swapchain creation the host installs these
  materials before calling the optional `install` callback.

System decorations are the default. With `run_interactive` and
`custom_frame = true`, check `event.custom_frame` before handling the
header. On left down over its background return
`Response.window(WindowAction.Drag)`. The host distinguishes a drag
from a double click to toggle maximization. Return `Minimize`,
`Maximize` (toggle) or `Close` over the corresponding controls.
`event.maximized` reports the current state. While restored, the outer
five logical units on all edges are reserved for native resizing.

Custom chrome requires an X11 window manager advertising
`_NET_WM_MOVERESIZE` and horizontal and vertical maximization. The window
manager owns the gesture. On bare X11 and Wayland the host leaves
decorations enabled and reports `custom_frame = false`. GLFW 3.4 does
not expose the Wayland xdg_toplevel and input serial required to hand
the gesture to the compositor. Keep the app header in both modes and
hide its window controls in fallback mode.

## Platform boundary

`desktop.run` owns one window and a swapchain. Each `Session` has its
own surface, input state, editor history and scale. Initialize GLFW with
`desktop.services.open_windows()` for this mode. On Wayland this selects
GLFW fallback decorations so libdecor-gtk cannot register an empty
accessibility root before the application. Tests exercise two
sessions with one GLFW event pump. Applications managing several windows
must drive the separate sessions themselves.

The main thread waits for GLFW events, a UI deadline or a GLib wake.
A poll worker posts empty GLFW events and never calls application code.
The native adapter uses GTK input contexts, with a foreign GDK client
window on X11. Wayland uses GLFW text and the GTK simple compose context.
External IME candidate placement on Wayland is unverified. Editing is
single-line. The ATK bridge exports names, roles, bounds, focus, text,
selection, activation and slider values over AT-SPI. Set `NO_AT_BRIDGE=1`
to disable the external bridge. No GTK widgets are drawn.

## Verify

The Ferron session test needs a display. The other scripts create private
Xvfb displays and the accessibility tests use private D-Bus sessions.
Install Python 3.12+, PyGObject, AT-SPI introspection, pkg-config, Xvfb,
xauth, xdotool, ImageMagick and the OpenAL Soft wave backend. The scripts
use the Arch registry path `/usr/lib/at-spi2-registryd`.

```sh
anvil fmt --check
anvil check --locked
NO_AT_BRIDGE=1 GIO_USE_VFS=local anvil test --locked pkg
(cd examples/mixer && anvil build --release --locked)
(cd examples/frame && anvil build --release --locked)
tests/frame  # requires Openbox and xprop
tests/platform
tests/assist
tests/window
tests/wayland  # optional, requires Sway and swaymsg for a private 2× display
tests/orca  # optional, requires Orca with English role labels
```

The frame test uses a private Xvfb server, first without a window
manager and then with Openbox. It checks idle timers, right-click, focus,
keyboard routing, move, resize, maximize, restore, minimize and close.
The window test checks composition, clipboard, undo/redo, resize, sound,
idle frames and shutdown. The platform harness exercises the native
bridge. The assist test changes the running mixer through AT-SPI. The
Orca test checks generated speech strings in a private debug log.
