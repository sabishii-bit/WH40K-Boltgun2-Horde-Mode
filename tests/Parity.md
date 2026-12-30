# Horde parity review

Reviewed against the local UE 4.27.2 and UE 5.7.4 builds on December 30, 2026. The reference is the first game's Horde_1 level, its encounter data, and the gameplay code that consumes them. The sequel loads the arena through a compatibility layer. No game assets or save files are included in these results.

## Live verification

The built-in lztans reader produced the same loading card (481,290 bytes) and scene (23,332,592 bytes) as the previous reader on these game builds. SHA-256 matched for both streams after the update in the Steam installation. The installed configuration had one line containing the first game's archive path. The patcher showed **Update needed** before migration and **Installed** afterward. The executable, launcher, backup and 41 normal save files retained their original hashes. These were reader and patcher checks, without launching a gameplay session.

The launcher patch was also tested through Steam. The normal startup command contained the added Horde flag and no user-directory or silent-test options. The main menu registered Horde Mode. A separate isolated Steam run loaded Malum on Medium, collected the opening Boltgun and reached wave one. The campaign ID was empty in the host, both gameplay shortcut thresholds read 2.0, and the quick-save threshold returned to 0.5 on the menu. The test profile had no changed save files. Separate direct-travel runs using Nyra also left the test saves unchanged. Physical shortcut keys were not sent to the desktop.

A separate pause test measured the native 1080-unit button overlay, 684-unit list and 150-unit bottom margin. The four Horde buttons occupied 390 units with the first row anchored 246 units below the top on both opening and reopening. The game reported Time, Kills and Difficulty visible and both sets of Secrets and Seal rows collapsed. Calling the campaign restoration routine on the same widget restored all seven buttons, bottom alignment and the collectible rows. These checks read live widget state on a 16:9 window.

Two accelerated runs exercised the installed mod from the main menu on a separate profile. Each run used the native character and difficulty selection events. The test moved the pawn to the podium, simulated switch proximity, shortened the inter-wave waits, protected the test pawn and applied damage programmatically. It forced a guard event to exercise that path. The counts vary with the weighted enemy rolls.

| Character | Difficulty | Regular waves | Boss events | Podium visits | Key rooms | Exit enemies | Total tracked enemies |
|---|---|---:|---:|---:|---:|---:|---:|
| Malum | Medium | 48 | 4 | 12 | 3 | 11 | 671 |
| Nyra | Hard | 48 | 4 | 12 | 3 | 18 | 680 |

Both reached Purge Complete. Malum's test returned to the menu after the ambush. Nyra's continued to the end trigger, displayed Purge Successful and returned through the regular exit handler. These were instrumented gameplay tests. Normal pacing, physical switch input, every walkable surface, subjective visual fidelity and combat balance require separate playtesting. The overnight game session ran with sound disabled.

## Findings and regression coverage

| Risk | What the review found | Result |
|---|---|---|
| Campaign saves | A prior normal launch had a host-level autosave in a campaign slot. The shipping build ignored the autosave toggle. | Use direct travel with the campaign slot temporarily cleared in memory. Suppress manual controls during Horde and restore them on return. No save repair or deletion. |
| Failed travel | Returning to a new menu world before pawn initialization left the mod in the loading state. | Reset the menu on failed travel. Test both original and replacement worlds. |
| Death | A frozen world clock could prevent the death branch from running. | Process death before throttling. Use real time for the four-second return delay. |
| Key rooms | Sliding doors lost collision on the first frame. Rewards appeared only after activation. | Wait for 100 cm of panel travel before releasing collision and navigation. Prepare room contents alongside the key. |
| Wave timing | The scheduler waited for the spawn queue to drain. The source starts its timer after the countdown animation lead-in. | Separate portal requests from timers. Use 30001 / 60000 seconds of lead-in plus a five-second countdown. |
| Completion | The source managers use rounded remaining percentages per wave. | Ordinary groups clear at 10 percent or less. Bosses require a kill. Tests cover one of nine, one of ten, two of nineteen and two of twenty. |
| Optional encounters | The first game has nine one-shot corpse triggers and a narrow exit trigger. | Read their bounds and points from the level. Sweep the player's movement between ticks. The guard roll is 40 percent. The corridor has no Easy spawns. |
| Sorcerer | The UE5 cook lacks the configured pawn. A matching native class or registered tag alone does not make it spawnable. | Mount the local frames and animate a separate visual over a UE5 combat actor. Check the underlying sprite is hidden and the source frames bind. |

## Final boss evidence

The round 12 boss slot specifies one Sorcerer accompanying wave three. The live actor reported 10,000 health, toughness 6, speed 500, capsule half-height 175 and radius 100. Close-range tests recorded taunt, movement, ranged and casting sequences while the actor acquired a target and attacked. During the Hard run, a 2,250 damage hit triggered the 15 percent damage threshold within eight seconds. The boss telegraphed its destination for about 1.5 seconds, teleported, then raised a Heavy Stubber Cultist, two Tactical Marines and a Terminator. Death released the final gate. These observations come from game state and frame bindings, without screen capture.

A separate targeted test recorded the Possession cast converting an Autogun Cultist to a Nurgling. The same test advanced past a redundant munitions reward and checked that the old pickup no longer collided with the pawn. The external UI sound helper stayed off under the engine's silent launch flag.

## Remaining differences

* The sequel supplies the combat pawn, aiming, projectile and melee damage systems. Sprite shading, animation-to-attack synchronization, resurrection targets, possession and teleport effects are approximations. Soul Shield is missing. The full UE4 attack state machine does not run in UE5.
* Ordered spawn requests use the sequel's portals and a safety limit of 64 tracked combatants. The requested preference for off-camera spawns and portal warnings is retained. No extra final-kill slowdown was added.
* Hero-specific equipment, HUD layout and font, voice lines, lighting, collision, pathfinding, secret interactions and results presentation still have differences. The mod does not create native Horde records or achievements.

Run the [verification checks](../docs/Patcher.md#run-the-tests) after regenerating the mod. The live test driver is excluded from the installed script.
