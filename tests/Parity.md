# Horde parity review

Reviewed against the local UE 4.27.2 and UE 5.7.4 builds on December 30, 2026. The reference is the first game's Horde_1 level, its encounter data, and the gameplay code that consumes them. The sequel loads the arena through a compatibility layer. No game assets or save files are included in these results.

## Load and gameplay checks

For load timing, compare the UE4SS log timestamps for `Starting arena` and `Ready at` using the same character and difficulty. For a restart, measure from the restart event. Exclude Steam startup and time spent waiting for input. Check that both native imports are active in the render summary.

On one Windows machine, a 1024 × 576 windowed Steam run with Malum on Exterminatus took 50.0 seconds before the loading optimizations, with the same lighting enabled. The optimized build took 12.9 seconds, then 11.9 seconds after choosing Restart. Six-second samples near the start averaged 59.5 and 60.1 FPS respectively. These runs used an isolated profile and automated input. They do not measure the frame rate of late waves.

The test arena has 6,450 mesh placements and 5,387 collision meshes. Grouping nearby copies yields 2,690 components and 3,563 submitted sections. Verify that the 28 movable doors retain 125 sections, that the player lands at the start, and that opening the first four doors clears the route. Recheck after restarting from Game Over.

The scene stream should compare byte for byte with the previous BGM5 reader on the same installation. The native batch test covers mirrored winding, nonuniform scale, tangent handedness and invalid buffers. Gameplay tests check route selection at cell boundaries and the controller tests cover replacement and death.

## Lighting update

On the tested map, the reader resolved 19 window spotlights, 12 rectangular chandelier lights and nine point lights. The chandelier lights cast shadows. The other primary fixtures disable them in the source data. The map provides 619 enabled accent lights, including 614 with animation data. Where the cook omits intensity units or a flicker interval, the reader uses the legacy unitless setting or a tenth of a second.

The scene test checks 6,450 rendered mesh placements with 7,709 material sections, including all 125 sections of the 28 movable doors. It checks 218 color, normal and packed textures, 105 material variants and 99 emissive sections. The renderer skips two planes that previously received an unrelated opaque material. Separate non-colliding actors render five square and six multi-ray shafts.

The fixture tests match all 619 accent lights to props. Of the 624 candles, 568 have a light radius above zero. Of the 23 skull piles with candles, 20 have a light. Nine standalone hanging braziers have lights of their own. The other 18 share the lights of six chandeliers. The remaining 22 lights belong to standing braziers, barrels and pylons. The tests also check the six suspension points and verify that opening the exit disables both the purge field and its red light.

An isolated Steam session counted 624 visible candle actors, 27 hanging flames and no duplicate candle lights. The test called the exit event directly and captured the doorway before and after. The field had collision disabled, its light dropped to zero and doors 111 and 112 reached their open positions. This check did not require a full playthrough.

The lightmap estimate samples the first coefficient of each mapped region, rejects bright and dark outliers, and omits directional detail. It includes some direct illumination. Exact lightmap playback, the original depth-fog shader and pixel-level material parity remain open. See the [lighting notes](../docs/Patcher.md#arena-lighting).

An isolated Steam run captured nine arena views with all effects enabled and returned to the menu. The game reported 614 animated lights and the arena post-process volume active. A separate comparison found 11 shafts and 12 shadow-casting lights. It captured three pairs of views before the game stopped responding during repeated toggles. The camera and toggle scripts are excluded from the patcher. The cause of the stall is unknown.

## Live verification for 1.0.0

The built-in lztans reader produced the same loading card (481,290 bytes) and scene (23,332,592 bytes) as the previous reader on these game builds. SHA-256 matched for both streams after the update in the Steam installation. The installed configuration had one line containing the first game's archive path. The patcher showed **Update needed** before migration and **Installed** afterward. The executable, launcher, backup and 41 normal save files retained their original hashes. These were reader and patcher checks, without launching a gameplay session.

The launcher patch was also tested through Steam. The normal startup command contained the added Horde flag and no user-directory or silent-test options. The main menu registered Horde Mode. A separate isolated Steam run loaded Malum on Medium, collected the opening Boltgun and reached wave one. The campaign ID was empty in the host, both gameplay shortcut thresholds read 2.0, and the quick-save threshold returned to 0.5 on the menu. The test profile had no changed save files. Separate direct-travel runs using Nyra also left the test saves unchanged. Physical shortcut keys were not sent to the desktop.

A separate pause test measured the native 1080-unit button overlay, 684-unit list and 150-unit bottom margin. The four Horde buttons occupied 390 units with the first row anchored 246 units below the top on both opening and reopening. The game reported Time, Kills and Difficulty visible and both sets of Secrets and Seal rows collapsed. Calling the campaign restoration routine on the same widget restored all seven buttons, bottom alignment and the collectible rows. These checks read live widget state on a 16:9 window.

Two accelerated runs exercised the installed mod from the main menu on a separate profile. Each run used the native character and difficulty selection events. The test moved the pawn to the podium, simulated switch proximity, shortened the inter-wave waits, protected the test pawn and applied damage programmatically. It forced a guard event to exercise that path. The counts vary with the weighted enemy rolls.

| Character | Difficulty | Regular waves | Boss events | Podium visits | Key rooms | Exit enemies | Total tracked enemies |
|---|---|---:|---:|---:|---:|---:|---:|
| Malum | Medium | 48 | 4 | 12 | 3 | 11 | 671 |
| Nyra | Hard | 48 | 4 | 12 | 3 | 18 | 680 |

Both reached Purge Complete. Malum's test returned to the menu after the ambush. Nyra's continued to the end trigger, displayed Purge Successful and returned through the regular exit handler. These were instrumented gameplay tests. Normal pacing, physical switch input, every walkable surface, subjective visual fidelity and combat balance require separate playtesting. The overnight game session ran with sound disabled.

## Game Over

An isolated Steam run left Malum on Game Over for 14 seconds with no input. The game remained paused in the same world. Load Last Save was hidden and disabled. Invoking the native Restart Level handler rebuilt Sanctum of Slaughter with a new pawn at round 1 and the same character and difficulty. After the second death, Quit to Menu activated the main menu with the title screen inactive. The mod restored campaign controls before the next run. These checks used widget callbacks, without physical mouse or controller input.

The lifecycle test advances the paused screen by an hour, removes the dead pawn, exercises a native restart with and without the click callback and checks campaign state restoration.

## Findings and regression coverage

| Risk | What the review found | Result |
|---|---|---|
| Campaign saves | A prior normal launch had a host-level autosave in a campaign slot. The shipping build ignored the autosave toggle. | Use direct travel with the campaign slot temporarily cleared in memory. Suppress manual controls during Horde and restore them on return. No save repair or deletion. |
| Failed travel | Returning to a new menu world before pawn initialization left the mod in the loading state. | Reset the menu on failed travel. Test both original and replacement worlds. |
| Death | A four-second timer forced travel even while Game Over was paused. | Stop combat and audio once. Wait for the native button choice, hide Load Last Save and preserve the original campaign slot across restarts. |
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
