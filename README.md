# Boltgun 2 Horde Mode Patcher

Play **Sanctum of Slaughter**, the first Boltgun’s 12-round Horde arena, from Boltgun 2’s main menu.

## Requirements

- **Windows x64**. [Wine and Proton](docs/Patcher.md#linux-and-proton) are untested.
- **Boltgun** (tested on Steam build `14893097`).
- **Boltgun 2** (tested on Steam build `26378813`).

## Install

[Download BoltgunHordePatcher.exe](https://github.com/sabishii-bit/WH40K-Boltgun2-Horde-Mode/releases/latest/download/BoltgunHordePatcher.exe) for Windows x64. If you [build from source](docs/Patcher.md#build-from-source), the executable is in the `build` folder.

1. Make sure Boltgun 2 is not running, then run `BoltgunHordePatcher.exe`.
2. Confirm both game folders. Use **Find in Steam** to scan again or **Browse** to select a folder. The games can be on different drives.
3. Select **Check files**, then **Install mod**. The patcher backs up `Boltgun2.exe` before updating the launcher.

## Play

Launch Boltgun 2 through Steam, select **Horde Mode**, then choose Malum or Nyra and a difficulty. Select **Continue** when prompted.

In a [Steam test on one Windows PC](tests/Parity.md#load-and-gameplay-checks), version 1.1.0 took 12.9 seconds to load the arena and 11.9 seconds to restart. Times vary by system.

## Update or remove

Close Boltgun 2 and reopen the patcher.

- **Update mod** installs a new version. If you moved Boltgun, select its new folder before updating.
- **Restore original** restores the launcher backup and disables the mod. Only Boltgun 2 is needed for this step.

## Compatibility

The mod acts as a compatibility layer between the two games. It reads the arena and wave data from Boltgun and uses Boltgun 2’s engine to run Horde Mode.

Each time you start or restart a run, the mod reads the original assets, converts them in memory and rebuilds the arena in Boltgun 2.
