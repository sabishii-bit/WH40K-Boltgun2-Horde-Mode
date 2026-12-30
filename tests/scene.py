"""Exercise the same local, in-memory scene pipe that UE4SS uses."""
from pathlib import Path
import math
import struct
import subprocess


def check_scene(pipe):
    def read(size):
        data = pipe.read(size)
        assert len(data) == size, "truncated scene"
        return data

    def word():
        return struct.unpack("<I", read(4))[0]

    def text():
        length = word()
        assert 0 < length <= 4096
        return read(length).decode("utf-8")

    assert word() == 0x344D4742
    labels = {text(): text() for _ in range(word())}
    for key in ("Level1", "Round", "RoundBegins", "BossRound", "RoundComplete",
                "Purge", "PurgeComplete", "EndFail", "EndSuccess", "RoundReached"):
        assert labels["HordeMode_" + key]
    assert "{value}" in labels["HordeMode_RoundComplete"]
    assert labels["SECRET_DISCOVERED"]
    assert labels["HORDEMODE_LEVELSTART_NORMAL_SEQ01_VAR01"]
    for _ in range(11):
        ui = read(word())
        assert ui.startswith(b"\x89PNG\r\n\x1a\n") and ui[25] == 6
    groups, images = word(), word()
    assert groups == 243 and images > 0
    for _ in range(images):
        image = read(word())
        assert image.startswith(b"\x89PNG\r\n\x1a\n")
    total = 0
    doors = set()
    for _ in range(groups):
        kind, pic, n, k, count = struct.unpack("<5I", read(20))
        assert kind in (0, 1) and 1 <= pic <= images
        assert 0 < n < 524288 and k % 3 == 0 and count > 0
        read(32*n)
        assert max(struct.unpack(f"<{k}I", read(4*k))) < n
        total += count
        for _ in range(count):
            *transform, door = struct.unpack("<9fI", read(40))
            assert all(map(math.isfinite, transform)) and all(transform[-3:])
            if door:
                assert door not in doors
                assert all(map(math.isfinite, struct.unpack("<6f", read(24))))
                doors.add(door)
    assert total == 6446
    assert doors == set(range(1, 14)) | set(range(105, 119)) | {200}
    size, half, radius, hp, speed = struct.unpack("<5f", read(20))
    assert math.isclose(size, 28000 / 52, rel_tol=1e-6)
    assert (half, radius, hp, speed, word()) == (175, 100, 10000, 500, 6)
    clips, refs = {}, set()
    for _ in range(word()):
        name = text()
        assert name not in clips
        clips[name] = word()
        for _ in range(clips[name]):
            duration, count = struct.unpack("<fI", read(8))
            assert 0 < duration <= 5 and count in (1, 8)
            frame_refs = struct.unpack(f"<{count}I", read(4*count))
            if 0 in frame_refs:
                assert name == "Escape" and frame_refs == (0,)
            else:
                refs.update(frame_refs)
    assert clips["Idle"] == clips["Movement"] == 4
    assert clips["Smite"] == 6 and clips["Death"] == 17
    assert len(clips) == 14
    textures = word()
    assert refs == set(range(1, textures + 1))
    for _ in range(textures):
        refs.remove(word())
        frame = read(word())
        assert frame.startswith(b"\x89PNG\r\n\x1a\n") and frame[25] == 6
        assert struct.unpack(">II", frame[16:24]) == (256, 256)
    assert not refs
    print(f"Checked {len(clips)} source animation sequences with {textures} shared textures.")
    assert not pipe.read(1)
    print(f"Checked {total} placements, {len(doors)} doors, {images} images and {len(labels)} labels.")


if __name__ == "__main__":
    exe = Path(__file__).resolve().parents[1] / "build/generated/BoltgunHorde/BoltgunMount.exe"
    with subprocess.Popen([exe, "--scene"], stdout=subprocess.PIPE) as process:
        check_scene(process.stdout)
        assert process.wait() == 0
