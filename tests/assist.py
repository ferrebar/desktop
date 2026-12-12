"""Drive real AT-SPI actions against the same desktop mixer used by the window suite."""
import gi
import os
from pathlib import Path
import subprocess as sp
import tempfile
import time

gi.require_version("Atspi", "2.0")
from gi.repository import Atspi


def wait(read):
    end = time.monotonic() + 10
    while time.monotonic() < end:
        result = read()
        if result:
            return result
        time.sleep(0.075)
    raise AssertionError(f"Timed out at {read}")


def children(node):
    for i in range(node.get_child_count()):
        child = node.get_child_at_index(i)
        if child:
            yield child
            yield from children(child)


def find(role, label):
    return next((n for n in children(Atspi.get_desktop(0))
                 if n.get_role() == role and n.get_name() == label), None)


# Only tests/wayland supplies this private compositor's IPC socket.
sway = os.environ.get("FERREBAR_TEST_SWAY")

with tempfile.TemporaryDirectory() as work, tempfile.TemporaryFile() as log:
    metrics = Path(work) / "stats"
    env = dict(os.environ, FERRON_NATIVE_HANDLE_METRICS_PATH=str(metrics))
    proc = sp.Popen(["target/mixdesk", "--mute"], stdout=log, stderr=log, env=env)
    try:
        Atspi.init()
        if not sway:
            window = sp.check_output(["xdotool", "search", "--sync", "--onlyvisible", "--all",
                                      "--pid", str(proc.pid), "--limit", "1", "--name", "^Ferrebar Mixer$"],
                                     text=True, timeout=10).strip()
            sp.run(["xdotool", "windowfocus", window], check=True)
        vol = wait(lambda: find(Atspi.Role.SLIDER, "Громкость"))
        assert abs(Atspi.Value.get_current_value(vol) - 0.68) < 0.01
        assert Atspi.Value.set_current_value(vol, 0.25)
        wait(lambda: Atspi.Value.get_current_value(vol) == 0.25)
        field = wait(lambda: find(Atspi.Role.ENTRY, "Название пресета"))
        assert Atspi.Component.grab_focus(field)
        wait(lambda: field.get_state_set().contains(Atspi.StateType.FOCUSED))
        assert Atspi.EditableText.set_text_contents(field, "Звук 🎵")
        wait(lambda: Atspi.Text.get_text(field, 0, -1) == "Звук 🎵")
        button = wait(lambda: find(Atspi.Role.PUSH_BUTTON, "Выключить звук"))
        assert Atspi.Action.do_action(button, 0)
        wait(lambda: find(Atspi.Role.PUSH_BUTTON, "Включить звук"))
        if sway:
            sp.run(["swaymsg", "-s", sway, f"[pid={proc.pid}] kill"], check=True)
        else:
            sp.run(["xdotool", "key", "--delay", "90", "Escape", "Escape"], check=True)
        assert proc.wait(timeout=6) == 0
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait()
        log.seek(0)
        report = log.read().decode()
        print(report)
    assert "gain=0 muted=true name=Звук 🎵" in report
    assert "VUID-" not in report and "Validation Error" not in report
    assert "live_handles=0" in metrics.read_text().splitlines()
    print("PASS AT-SPI slider, editable text, Unicode readback, button and shutdown")
