"""Exercise the deployed launcher without a shell, console or game session.

Use --audio with a working audio output. The test mutes its own source only.
"""
import argparse
import ctypes
from pathlib import Path
import struct
import time

from scene import check_scene


def card(stream):
    def field():
        size, = struct.unpack("<I", stream.read(4))
        assert 0 < size < 16777216
        data = stream.read(size)
        assert len(data) == size
        return data

    assert stream.read(4) == b"BGC1"
    assert all(field().decode("utf8") for _ in range(3))
    png = field()
    assert png.startswith(b"\x89PNG\r\n\x1a\n")
    assert struct.unpack(">II", png[16:24]) == (728, 424)
    assert not stream.read(1)


def effects(stream):
    assert stream.read(4) == b"BGS1"

    def send(code):
        assert stream.write(bytes([code, 0])) == 2

    def position():
        send(6)
        return struct.unpack("<Q", stream.read(8))[0]

    for cue in (1, 2, 3):
        send(cue)
        time.sleep(.25)
        assert position() > 0
        send(4)
        time.sleep(.1)
        paused = position()
        time.sleep(.1)
        assert position() == paused
        send(5)
        time.sleep(.15)
        assert position() > paused
    print("All three UI effects played, paused and resumed with their output muted.")


if __name__ == "__main__":
    args = argparse.ArgumentParser()
    args.add_argument("--audio", action="store_true")
    test_audio = args.parse_args().audio
    path = Path(__file__).resolve().parents[1] / "build/generated/BoltgunHorde"
    dll = ctypes.CDLL(str(path / "HordeReader.dll"))
    for name, check in [("card", card), ("card", card), ("scene", check_scene),
                        ("effects", effects)]:
        if name == "effects" and not test_audio:
            continue
        launch = getattr(dll, "open_" + name)
        launch.argtypes = [ctypes.c_void_p]
        assert launch(None) == 1
        mode = "r+b" if name == "effects" else "rb"
        with open(r"\\.\pipe\BoltgunHorde-" + name, mode,
                  buffering=0 if name == "effects" else -1) as pipe:
            check(pipe)
