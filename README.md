# Ferrebar desktop

A Linux host for GPU-drawn Ferron applications. GLFW creates the OS
window. Vulkan paints every control. The same [volume component](../mixer/src/lib.fer)
also runs inside Chimes without the desktop host.

![The volume panel and single-line preset editor](examples/mixer/mixer.png)

## Try it

From the source package, use Ferron and Anvil 0.11.0-alpha.5 with a C
compiler. Install the development files for GLFW 3.4, Vulkan, X11, GTK 3,
GLib, ATK, the AT-SPI bridge, FreeType, HarfBuzz, FriBidi and Fontconfig.
Use system fonts with Cyrillic coverage. The [mixer](examples/mixer/src/main.fer)
also links OpenAL Soft and libsndfile. On a system with a different GTK
include layout, inspect `native/includes.py` and regenerate the header
forwarders with the system development packages installed.

```sh
(cd examples/counter && anvil run --release)
(cd examples/mixer && anvil run --release)
scripts/package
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

Start with the [counter](examples/counter/src/main.fer) or use
`guide/scripts/new-game --desktop ~/Projects/my_app` from the Ferrebar workspace.

![Two buttons with the first focused](examples/counter/counter.png)

1. Keep long-lived data in your own model. Define a message type. Write
   `render(model, cx: mut View[Msg])` to declare controls and
   `update(model: mut Model, msg: Msg)` to apply one message.
2. Create `WindowSpec.new(title, width, height)`. Optional fields include
   `theme`, `background`, `reduced_motion`, `scale`, `escape_closes`,
   `capacity` and `install`. Zero scale follows the OS. The install callback
   receives the device and painter each time the target is created. Use
   it to register [custom materials](../ui_vk/README.md#material-abi-v1).
3. Call `desktop.run(env, spec, model, render, update)?` on the main
   thread. The report contains the final model and frame statistics.
   `run_with` accepts an extra resource and a pump function. Return true
   from the pump when it changes the model. Post `desktop.wake()` after
   delivering background work while the window is alive.
4. For an existing Vulkan game, see [Chimes](../samples/chimes/src/menu.fer).
   It uses the same scene, text provider and painter and records into
   the game's command buffer.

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
tests/platform
tests/assist
tests/window
tests/wayland  # optional, requires Sway and swaymsg for a private 2× display
tests/orca  # optional, requires Orca with English role labels
```

The window test checks composition, clipboard, undo/redo, resize, sound,
idle frames and shutdown. The platform harness exercises the native
bridge. The assist test changes the running mixer through AT-SPI. The
Orca test checks generated speech strings in a private debug log.
