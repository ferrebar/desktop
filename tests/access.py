"""Run against the platform test on a private accessibility bus."""
import gi
import time

gi.require_version('Atspi', '2.0')
from gi.repository import Atspi

Atspi.init()
end = time.monotonic() + 7
while time.monotonic() < end:
    desktop = Atspi.get_desktop(0)
    apps = [desktop.get_child_at_index(i) for i in range(desktop.get_child_count())]
    match = next((app for app in apps if app and app.get_name() == "Ferrebar tests"), None)
    if match and match.get_child_count():
        panel = match.get_child_at_index(0).get_child_at_index(0)
        if panel and panel.get_child_count() == 2:
            field = panel.get_child_at_index(0)
            button = panel.get_child_at_index(1)
            assert field.get_name() == "Name" and Atspi.Text.get_text(field, 0, -1) == "Сон"
            assert field.get_state_set().contains(Atspi.StateType.FOCUSED)
            assert button.get_role() == Atspi.Role.PUSH_BUTTON
            assert button.get_name() == "Mute" and Atspi.Action.do_action(button, 0)
            print("PASS live AT-SPI tree, focus, Unicode text and remote activation")
            break
    time.sleep(0.1)
else:
    raise AssertionError("Missing Ferrebar window")
