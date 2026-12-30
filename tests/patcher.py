"""Exercise the standalone patcher against an offline Boltgun 2 fixture."""
from pathlib import Path
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import tempfile
from scene import check_scene

root = Path(__file__).resolve().parents[1]
generated = root/"build/generated/BoltgunHorde"
parser = argparse.ArgumentParser()
parser.add_argument('--game', type=Path, default=Path(r'W:\Steam\steamapps\common\Boltgun2'))
parser.add_argument('--source', type=Path, help="First game's installation directory")
args = parser.parse_args()
if not args.source:
    pak, = (generated/"source.ini").read_text(encoding="utf-8").splitlines()
    args.source = Path(pak).parents[3]
source = args.source.resolve(strict=True)
source_pak = source/"Boltgun/Content/Paks/Boltgun-WindowsNoEditor.pak"
expected_script = (generated/"Scripts/main.lua").read_bytes()


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


with tempfile.TemporaryDirectory(prefix="patch test 東京 ", dir=root/"build") as temp:
    workspace = Path(temp)
    portable = workspace/"patcher only"
    portable.mkdir()
    patcher = portable/"BoltgunHordePatcher.exe"
    shutil.copyfile(root/"build"/patcher.name, patcher)
    target = workspace/"Boltgun 2"
    exe = target/"Boltgun2.exe"
    backup = target/"Boltgun2.exe.BoltgunHorde.bak"
    bin_dir = target/"Boltgun2/Binaries/Win64"
    bin_dir.mkdir(parents=True)
    ship = bin_dir/"Boltgun2-Win64-Shipping.exe"
    shutil.copyfile(args.game/ship.relative_to(target), ship)
    bootstrap = args.game/backup.name
    shutil.copyfile(bootstrap if bootstrap.exists() else args.game/exe.name, exe)
    original, engine = digest(exe), digest(ship)

    archives = target/"Boltgun2/Content/Paks"
    archives.mkdir(parents=True)
    installed_archives = args.game/archives.relative_to(target)
    for name in ("global.ucas", "Boltgun2-Windows.utoc"):
        shutil.copyfile(installed_archives/name, archives/name)
    data = "Boltgun2-Windows.ucas"
    # The reader needs the real spawn table. Link only this read-only input
    # on NTFS, and copy on cross-volume builds. The launcher and all writable
    # paths above are private copies. Skip the large archive in snapshots.
    archive = installed_archives/data
    try:
        os.link(archive, archives/data)
    except OSError:
        if shutil.disk_usage(archives).free < archive.stat().st_size + 512*1024**2:
            raise RuntimeError("Run the test from the Steam library drive or free space for the archive copy.")
        shutil.copyfile(archive, archives/data)

    def run(action, *options, expected=0):
        command = [patcher, "--"+action, "--target", target, *options]
        result = subprocess.run(command, cwd=portable, timeout=120, capture_output=True,
                                creationflags=subprocess.CREATE_NO_WINDOW)
        assert result.returncode == expected, (command, result.returncode, expected, result.stderr)
        assert list(portable.iterdir()) == [patcher], "Patcher left files next to the EXE"

    def snapshot():
        # Include directories and write times, but never read the large archive.
        return {p.relative_to(target): None if p.is_dir() else (p.stat().st_size, p.stat().st_mtime_ns)
                for p in target.rglob("*")}

    def rejected(*options):
        before = snapshot()
        run("apply", *options, expected=1)
        assert snapshot() == before, ("Failed apply changed target", options)

    mod = bin_dir/"ue4ss/Mods/BoltgunHorde"
    script = mod/"Scripts/main.lua"
    config = mod/"source.ini"
    marker = bin_dir/"ue4ss/WarhammerBoltgunMount.json"
    config_key = str(config.relative_to(marker.parent))

    def simulate_install_config(*paths):
        # Model a previously installed, unmodified bundle. Keep the manifest
        # valid so the patcher must handle the old paths, not a local edit.
        manifest = json.loads(marker.read_text(encoding="utf-8"))
        assert manifest["Files"][config_key] == digest(config).upper()
        config.write_text("".join(str(path) + "\n" for path in paths), encoding="utf-8")
        manifest["Files"][config_key] = digest(config).upper()
        marker.write_text(json.dumps(manifest, separators=(",", ":")) + "\n", encoding="utf-8")

    def apply():
        run("apply", "--source", source)
        run("status")
        assert digest(exe) != original and digest(backup) == original
        assert script.read_bytes() == expected_script
        assert config.read_text(encoding="utf-8").splitlines() == [str(source_pak)]
        assert (mod/"BoltgunMount.exe").is_file() and (mod/"HordeReader.dll").is_file()

    run("status", expected=2)
    before = snapshot()
    run("check", "--source", source)
    assert snapshot() == before, "Check modified the target"
    rejected("--source", workspace/"missing game")
    rejected("--source")
    missing_dll = workspace/"removed decoder"/"old.dll"
    rejected("--source", source, "--oodle", missing_dll)
    # Status has no input validation, so this checks the obsolete flag itself.
    run("status", "--oodle", missing_dll, expected=1)
    assert digest(exe) == original and not backup.exists()

    apply()
    installed = snapshot()
    apply()
    assert snapshot() == installed, "Identical install changed files"

    simulate_install_config(source_pak, missing_dll)
    run("check", "--source", source)
    apply()
    # Read the upgraded one-line config from a different working directory.
    # Compare the embedded helper's actual arena stream with the scene tests.
    with subprocess.Popen([mod/"BoltgunMount.exe", "--scene"], cwd=portable,
                          stdout=subprocess.PIPE, creationflags=subprocess.CREATE_NO_WINDOW) as reader:
        check_scene(reader.stdout)
        assert reader.wait(timeout=30) == 0
    edited = expected_script + b"-- private change\n"
    script.write_bytes(edited)
    rejected("--source", source)
    assert script.read_bytes() == edited
    script.write_bytes(expected_script)

    # The original game may have been uninstalled before the mod is removed.
    simulate_install_config(workspace/"missing game"/source_pak.name)
    run("status")
    run("restore")
    run("restore")
    run("status", expected=2)
    assert digest(exe) == original and digest(ship) == engine and not backup.exists()
    assert not (bin_dir/"dwmapi.dll").exists() and not (bin_dir/"ue4ss").exists()
    print("Passed standalone Unicode install, invalid inputs, repeat install, "
          "legacy upgrade, scene stream, local edit guard and restoration without the source.")
