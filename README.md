# Boltgun 2 Horde Mode Patcher

Play **Sanctum of Slaughter**, the first Boltgun’s 12-round Horde arena, from Boltgun 2’s main menu.

## Requirements

- **Windows x64**. [Wine and Proton](docs/Patcher.md#linux-and-proton) are untested.
- **Boltgun** (tested on Steam build `14893097`).
- **Boltgun 2** (tested on Steam build `26378813`).

**No paid DLC is required, including Forges of Corruption.** [Focus released Horde Mode as a free update](https://support.focus-entmt.com/hc/en-us/articles/19637153518610-UPDATE-JUNE-18-2024). Keep both games installed while you play. The mod reads the arena from Boltgun’s base game archive.

## Install

[Download BoltgunHordePatcher.exe](https://github.com/sabishii-bit/WH40K-Boltgun2-Horde-Mode/releases/latest/download/BoltgunHordePatcher.exe) for Windows x64. It includes the mod loader and decoder. If you [build from source](docs/Patcher.md#build-from-source), the executable is in the `build` folder.

1. Close Boltgun 2 and run `BoltgunHordePatcher.exe`.
2. Confirm both game folders. Use **Find in Steam** to scan again or **Browse** to select a folder. The games can be on different drives.
3. Select **Check files**, then **Install mod**. The patcher backs up `Boltgun2.exe` before updating the launcher. It leaves the game archives and shipping executable intact.

## Play

Launch Boltgun 2 through Steam, select **Horde Mode**, then choose Malum or Nyra and a difficulty. The arena can take a minute or more to load. Select **Continue** when prompted.

You start with melee only. Pick up your first weapon at the central podium and return after each round for supplies. After rounds 3, 6 and 9, take the key to the matching console to open a reward room. **Horde runs cannot be saved or resumed after quitting.**

## Update or remove

Close Boltgun 2 and reopen the patcher.

- **Update mod** installs a new version. If you moved Boltgun, select its new folder before updating.
- **Restore original** restores the launcher backup and disables the mod. Only Boltgun 2 is needed for this step.

## Compatibility

This mod is experimental. Game updates can break it, and the loader can cause stalls or crashes. Lighting, collision and the Sorcerer fight differ from the original. See the [test results](tests/Parity.md) and [patcher reference](docs/Patcher.md) for details.
