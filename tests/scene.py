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

    assert word() == 0x354D4742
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
    groups, images, materials = word(), word(), word()
    assert groups == 341 and images == 218 and materials == 105
    textures = set()
    largest = 0
    for _ in range(images):
        token = word()
        assert 1 <= token <= images and token not in textures
        textures.add(token)
        image = read(word())
        assert image.startswith(b"\x89PNG\r\n\x1a\n")
        largest = max(largest, *struct.unpack(">II", image[16:24]))
    assert largest == 512
    variants = {}
    for _ in range(materials):
        token, bc, normal, mask = struct.unpack("<4I", read(16))
        assert token not in variants and 1 <= token <= materials
        assert bc in textures and {normal, mask} <= textures | {0}
        *tint, r, g, b, a, rough = struct.unpack("<9f", read(36))
        assert all(map(math.isfinite, [*tint, r, g, b, a, rough])) and 0 <= rough <= 1
        variants[token] = (normal, mask, max(r, g, b) > 0)
    total = sections = normals = masks = glow = door_sections = shadow_only = 0
    doors = set()
    for _ in range(groups):
        kind, layers, count = struct.unpack("<3I", read(12))
        assert 0 <= kind <= 3 and 0 < layers <= 1024 and count > 0
        if kind == 2:
            shadow_only += count
        for _ in range(layers):
            pic, n, k = struct.unpack("<3I", read(12))
            assert pic in variants and 0 < n < 524288 and k > 0 and k % 3 == 0
            normal, mask, emissive = variants[pic]
            normals += count if normal else 0
            masks += count if mask else 0
            glow += count if emissive and mask else 0
            for v in struct.iter_unpack("<12f", read(48*n)):
                assert all(map(math.isfinite, v)) and v[-1] in (-1, 1)
            assert max(struct.unpack(f"<{k}I", read(4*k))) < n
        total += count
        sections += count * layers
        for _ in range(count):
            *transform, door = struct.unpack("<9fI", read(40))
            assert all(map(math.isfinite, transform)) and all(transform[-3:])
            if door:
                assert door not in doors
                assert all(map(math.isfinite, struct.unpack("<6f", read(24))))
                doors.add(door)
                door_sections += layers
    print(f"Checked {sections} sections, {normals} normal mapped, {masks} masked, {glow} emissive, {door_sections} on doors.")
    assert total == 6450 and sections == 7709 and door_sections == 125
    assert shadow_only > 0
    assert normals == 7548 and masks == 7588 and glow == 99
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
