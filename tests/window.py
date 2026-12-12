"""Run the real mixer under Xvfb. All input and clipboard data stays on this display."""
from pathlib import Path
import os
import re
import subprocess as sp
import time
import tempfile
import wave


def x(*args):
    return sp.check_output(["xdotool", *map(str, args)], timeout=8, text=True).strip()


def run(work, mode):
    idle = mode == "idle"
    metrics = work / "stats"
    output = work / "audio.wav"
    config = work / "alsoft.conf"
    config.write_text("[general]\nsample-type=int16\nchannels=stereo\nfrequency=48000\n"
                      f"dither=false\n[wave]\nfile={output}\n")
    env = dict(os.environ, ALSOFT_DRIVERS="wave", ALSOFT_CONF=str(config),
               GIO_USE_VFS="local", GTK_IM_MODULE="gtk-im-context-simple",
               NO_AT_BRIDGE="1", FERRON_NATIVE_HANDLE_METRICS_PATH=str(metrics))
    args = ["target/mixdesk"]
    if idle:
        args.append("--mute")
    elif mode == "large":
        args.extend(["--large", "--reduce-motion"])
    with tempfile.TemporaryFile() as log:
        proc = sp.Popen(args, env=env, stdout=log, stderr=log)
        try:
            w = x("search", "--sync", "--onlyvisible", "--all", "--pid", proc.pid, "--limit", 1,
                  "--name", "^Ferrebar Mixer$")
            x("windowfocus", w)
            time.sleep(1)

            def pixels():
                return sp.check_output(["import", "-window", w, "-depth", "8", "rgb:-"], timeout=5)

            def click(px, py):
                x("mousemove", "--window", w, px, py, "sleep", 0.15, "click", 1)
                time.sleep(0.2)

            def key(*keys):
                x("key", "--delay", 75, *keys)
                time.sleep(0.1)

            start = pixels()
            assert len(set(start)) > 32
            if idle:
                assert len(start) == 460 * 480 * 3
                sp.run(["import", "-window", w, "target/mixer.png"], check=True)
                time.sleep(5)
                assert pixels() == start
            elif mode == "large":
                assert len(start) == 690 * 720 * 3
                click(345, 355)
                key("Tab", "Return")
                key("Escape")
            else:
                click(230, 237)
                assert pixels() != start
                # Keyboard activation of the mute button, then restore gain.
                key("Tab", "Return", "Return", "Tab")
                key("ctrl+a")
                x("type", "--delay", 42, "piano")
                key("ctrl+a", "ctrl+c", "End", "ctrl+v", "ctrl+z", "ctrl+shift+z")
                # Compose a Cyrillic Ж through the system IM context.
                x("keydown", "ctrl", "keydown", "shift", "key", "u", "4", "1", "6", "Return",
                  "keyup", "shift", "keyup", "ctrl")
                time.sleep(0.4)
                key("ctrl+shift+u", "Escape")
                x("windowsize", "--sync", w, 520, 510)
                time.sleep(0.5)
                assert len(pixels()) == 520 * 510 * 3
                key("Escape")
            if proc.poll() is None:
                key("Escape")
            assert proc.wait(timeout=5) == 0
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
            log.seek(0)
            report = log.read().decode()
            print(mode, report, flush=True)
        assert "VUID-" not in report and "Validation Error" not in report
        assert "live_handles=0" in metrics.read_text().splitlines()
        if idle:
            frames = int(re.search(r"(\d+) frames", report).group(1))
            assert frames <= 5, "idle redraw loop"
        elif mode == "large":
            assert "gain=0 muted=true" in report
        else:
            assert "gain=0.5 muted=false name=pianopianoЖ" in report
            with wave.open(str(output), "rb") as wav:
                assert wav.getnchannels() == 2 and wav.getframerate() == 48000
                assert max(memoryview(wav.readframes(wav.getnframes())).cast("h")) > 100
    print("PASS", mode, "live_handles=0")


if __name__ == "__main__":
    for variant in ("edit", "large", "idle"):
        with tempfile.TemporaryDirectory() as directory:
            run(Path(directory), variant)
