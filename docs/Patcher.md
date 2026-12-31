# Patcher reference

[Quick start](../README.md) · [Command line](#command-line) · [Linux and Proton](#linux-and-proton) · [Build](#build-from-source) · [Tests](#run-the-tests)

## Game detection and files

The patcher checks the Windows registry and common Steam folders, then reads `libraryfolders.vdf` and the app manifests for Boltgun (`2005010`) and Boltgun 2 (`3115160`). It also checks the default folder names. If it finds several copies, select the pair you want.

The first game’s [Steam depot](https://steamdb.info/depot/2005011/) contains `Boltgun/Content/Paks/Boltgun-WindowsNoEditor.pak`. The map’s `_DLC/Horde` path is **inside this archive**. An isolated install, update, scene load and restore passed with that archive as the only Boltgun 1 input. Keep the full game installed for playback of the original UI sounds.

**Check files** inspects the installation without changing it. The patcher checks the launcher and game build hashes and rejects unrelated loaders or locally modified mod files. A Steam repair can undo the patch.

| File or folder | Purpose |
| --- | --- |
| `Boltgun2.exe` | Launcher resource 202 passes `-BoltgunHorde` to the game. |
| `Boltgun2.exe.BoltgunHorde.bak` | Original launcher used by **Restore original**. |
| `Boltgun2\Binaries\Win64\ue4ss\Mods\BoltgunHorde\source.ini` | Absolute path to the first game’s archive, stored as one UTF-8 line. |
| `Boltgun2\Binaries\Win64\ue4ss\UE4SS.log` | Search for `[Horde]` when troubleshooting. |

Paths are relative to the folder containing `Boltgun2.exe`. Updating or restoring moves the previous mod to an inactive folder.

## Command line

Run `BoltgunHordePatcher.exe` with one action. Use `--source DIR` for Boltgun and `--target DIR` for Boltgun 2 to override detection.

| Action | Result |
| --- | --- |
| `--gui` | Open the window with optional preset paths. Running without arguments also opens it. |
| `--check` | Validate the files without installing. |
| `--apply` | Install or update the mod. |
| `--restore` | Restore the original launcher and disable the mod. |
| `--status` | Check only the launcher. Exit codes are 0 for patched, 2 for original and 1 for an error. |

For a local prebuilt bundle, use `--apply --bundle DIR` without `--source`. The folder must contain current `generated` and `ue4ss-release` directories.

## Linux and Proton

There is no native Linux build. Under Wine, the patcher looks for Steam libraries through the Z drive. Use the same Wine prefix and drive mappings for the patcher and Boltgun 2. Launcher updates, UE4SS startup, named pipes and audio remain untested on Proton.

If Proton ignores the local loader, [UE4SS maintainers](https://github.com/UE4SS-RE/RE-UE4SS/issues/1189) suggest adding `WINEDLLOVERRIDES="dwmapi.dll=n,b" %command%` to the game’s Steam launch options. Remove the override when restoring the launcher.

## Build from source

Use Visual Studio 2022 with Desktop development with C++, the Windows SDK, CMake 3.22+ and Rust 1.88+ with Cargo for `x86_64-pc-windows-msvc`.

Before configuring CMake, unpack [UE4SS experimental](https://github.com/UE4SS-RE/RE-UE4SS/releases/tag/experimental-latest) into `build\ue4ss-release` with `dwmapi.dll` and the `ue4ss` folder at its root. Without those files at configure time, the patcher needs the loader folder beside it at install time.

- Tested UE4SS version `v4.0.0-86-g5ae7451e`
- Archive SHA-256 `6b383d91d4b25a261e47bfc08289f9062d2e1b7c2ccd920b79d40f5629a1f482`

From the repository root, set `$games` to the Steam folder containing both games. CMake uses this setting to enable integration tests. If the games are on separate drives, omit `-DBOLT_GAMES` and set the two paths individually for the Python checks.

```powershell
$games = 'C:\Program Files (x86)\Steam\steamapps\common'
cmake -S . -B build\msvc -G "Visual Studio 17 2022" -A x64 "-DBOLT_GAMES=$games"
cmake --build build\msvc --config Release --parallel
```

The output is `build\BoltgunHordePatcher.exe`. Cargo builds [lztans 0.1.1](https://github.com/patodois/lztans) from the lockfile. The reader statically links the decoder for PAK and IoStore blocks and embeds the [MIT notice](../decoder/lztans-LICENSE-MIT.txt).

## Run the tests

Run CTest from the repository root.

```powershell
ctest --test-dir build\msvc -C Release --output-on-failure
```

The optional checks below use 64-bit Python 3.11+ and Lupa. Close Boltgun 2 first. The audio test requires an audio output and mutes its own sounds. The patcher test installs and restores against a temporary copy. Keep the generated data private.

```powershell
$source = Join-Path $games 'Boltgun'
$target = Join-Path $games 'Boltgun2'
.\build\msvc\Release\BoltgunMount.exe --source $source --target $target --output build\generated
python tests\scene.py
python tests\reader.py --audio
python -m pip install --target build\lua lupa
python tests\gameplay.py
python tests\lifecycle.py
python tests\patcher.py --source $source --game $target
```

The scene tests check placements, textures, actors and labels. The Lua tests simulate waves, rewards, movement, spawn retries and recovery. See the [parity review](../tests/Parity.md) for live testing.

## Publish a release

Keep only the latest published release on GitHub. Upload **BoltgunHordePatcher.exe** and its **.sha256** file, publish the release as latest, then download both files through the public links. Check the executable against the local build and the published checksum before deleting older GitHub releases and their attachments. Keep the Git tags, source history and local release archives.

## How the arena loads

The tested games use Unreal Engine 4.27.2 (CL 68871) and 5.7.4 (CL 178136). The sequel cannot run the original UE4 map and scripts directly. The C++ reader builds Lua tables and a navigation graph from the level, then matches enemy types to the sequel’s spawn tables.

The mod reuses a hidden main-menu button and the normal character and difficulty screens. It loads `HiveCity_C` as a host and builds the arena 120,000 cm above it. `HordeReader.dll` starts the reader without a console. A local named pipe streams the loading card, meshes, textures and HUD text. The reader validates the connecting process ID.

The reader indexes archive paths once per launch. Up to four workers convert images in memory while the game builds the level. The MSVC build passes textures and mesh sections to Unreal through the bundled UE4SS interface. The mod falls back to Lua if the native import is unavailable. No converted assets are saved to disk.

Nearby copies of the same mesh share a component when their materials, shadows and collision settings match. The mod keeps each moving door separate. The game still has to create the host world, upload textures and build collision on each run.

Movement follows the arena graph and accounts for closed doors. The mod uses velocity to update enemy facing and walk animations, yielding to attacks, taunts and flinches. See the [parity review](../tests/Parity.md#final-boss-evidence) for the Sorcerer encounter.

## Arena lighting

The reader combines placed lights with their Blueprint defaults. It also reads the original unbound post-process volume for ambient color, exposure, bloom and ambient occlusion. During Horde runs the mod turns off the host level’s outdoor volume. The replacement volume belongs to the arena world and disappears on level travel.

The original baked lightmaps use UE4 mesh identifiers and UV layouts. The reader estimates reflected light from the high-quality atlases in 49 regions. That preserves broad changes in color and brightness. It cannot reproduce individual baked shadows. Movable lights handle direct shadows in Boltgun 2.

Candles and skull piles use Boltgun 2’s sprite props at the original actor positions. Light positions can differ from the candle bases, especially where several candles share one light. The mod disables the sequel’s extra candle lights. Hanging braziers use the sequel’s basket material and torch flames at the original attachment points. Their chains and baskets are decorative. The exit doors control collision and the purge field disappears when they open.

Each mesh section has its own material. The reader imports color, normal and packed maps up to 512 pixels per side, converts the masks for Boltgun 2 and preserves per-instance tints. The sequel’s material exposes one roughness value per section, so the reader uses the mean of the original roughness channel. The six purple light shafts use the sequel’s beam shader with the original tint, scale and animation speed.

The reader and Lua runtime share the BGM5 scene format. Update them together using **Update mod**. The 1.0.0 reader uses BGM4.
