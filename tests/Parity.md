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

## Pink Horror splits

The original spawner checks for a navigation mesh at the orb's landing point. The host map's mesh does not reach the mounted arena. In an isolated Steam test, both orbs bounced for five seconds and expired without spawning an enemy.

The mod now spawns one Blue Horror per orb at its first reachable floor bounce if the native spawn failed. Like other summons, the children add to the kill counter without changing the original wave quota.

In a repeat test on Exterminatus, one Pink Horror produced two Blue Horrors. Two simultaneous deaths produced four alongside an ordinary Blue Horror. All six children had the native split flag and moved. The ordinary Blue Horror kept its original flag. Killing all ten enemies left no active enemies or pending splits. The test used scripted damage, extra player health and muted audio. The game did not report a completed spawn animation for the children.

## Enemy behavior

The audit covered all 20 wave types and the optional Ambull. In isolated Steam encounters on Exterminatus, each type entered an attack. The test used a stationary Malum, scripted damage, extra health and muted audio. It shortened the first relocation timer for the Terminator and Lord of Change. The test ended with 37 kills and no active enemies.

After adding the individual attack timers, a second run on Easy recorded attacks from all 21 types. The live attack components matched all 44 expected Easy settings, including the disabled native flight action that the mod handles separately. The checks establish that the settings took effect. They do not establish identical attack frequency or combat balance.

* An Aspiring Champion that qualified for resurrection returned as a Chosen Champion. The Great Unclean One created Nurglings both during combat and after death. The mod now registers these pawns for pursuit and kill counting. They do not increase the wave quota.
* The two Plague Toad sizes left the floor and landed in separate tests. Both use the sequel's native jump arc. Ground routing uses each pawn's capsule height. Steering yields to native attacks, taunts, retreats and Screamer dives.
* The reader separates 22 ground and 10 flight-only teleport zones. The Terminator, Sorcerer and Lord of Change use connected ground destinations. The Terminator and Lord of Change both attacked again after landing. The automated test also checks recovery when the destination becomes blocked.
* The reader maps 70 attack settings, including difficulty overrides, to 19 wave types and the optional Ambull. The Sorcerer uses a separate implementation. Where the sequel splits a move into separate range variants, they use the same source timer.
* Seventeen enemies have an extra Horde pickup roll. The reader keeps the original 4% or 5% chance and repeated entries in each loot pool. A forced roll produced a miniature relic. All six miniature pickup types spawned with collision enabled. The test did not measure drop rates across normal play.

The following checks use the original cooldowns in seconds. An enemy may wait longer for an attack to finish or a target to come into range.

| Enemy | Checks |
|---|---|
| Cultists | Autogun 3, weapon jam 5, plasma 2, heavy stubber 2, sergeant shotgun 2 |
| Tactical Marine | Ranged 3, knife 2. On Easy, ranged 2.5 and grenade 35. On Exterminatus, ranged 1, knife 0.5 and grenade 10. |
| Champions | Plasma 4 and melee 2. Only the Aspiring Champion changes to 3 and 1.5 on Exterminatus. |
| Terminator | Reaper 4 and teleport 30. Easy uses Reaper 6 and disables teleport. |
| Plague Toads and Bloat Drone | Bile 3, lesser bile 2, tongue 2, drone spitter 6 |
| Nurgling | Chase leap 0.4, close claw 1, slop 15 |
| Pink and Blue Horrors | Fireball 2, claw 1.5, two Blue Horrors on a successful split |
| Flamers | Flickering Flames 2. The Exalted Flamer also has Blue Fire 3. On Easy it loses Blue Fire and uses Flickering Flames 3. |
| Screamer and Ambull | Lamprey Bite 1.5, Ambull melee 1. The optional Ambull keeps its no-burrow variant. |
| Great Unclean One | The Exterminatus test recorded Puke Bile and Nurglings Crawl Forth with timers of 6 and Doomsday Bell disabled. |
| Lord of Change | Baleful Sword 4, ranged attacks 10, flight 45 or 30 on Easy and Exterminatus |

## Game Over

Boltgun's `W_UI_17_Level_Complete_Horde` uses the same counters as its live HUD. After a death, **Purge Ended** shows Round Reached, Time, Heretics Killed and Difficulty. The timer starts when the player takes the opening Boltgun. Results show hundredths of a second. The mod uses the original labels and the sequel's matching font, gradients and sound cues. It keeps the sequel's death panel and places the results to its right.

The reveal uses real time while gameplay is paused. Round, time and kills count up at 2.5–3, 3.5–5 and 5.5–6.5 seconds respectively. Difficulty appears at 8 seconds. The native controls return at 9 seconds with focus on Quit to Menu.

In Boltgun, the Horde results widget calls `Complete Current Stage` from both `OnKeyDown` and `OnMouseButtonDown`, including during the opening and inter-row delays. Each press completes one row. The next press after Difficulty reveals the buttons and focuses Quit to Menu.

The sequel's paused menu can consume input before the player controller sees it. During the reveal, the helper checks the focused game's window thread for keyboard and mouse buttons and polls XInput for controller buttons. Holding a button advances once. The menu waits for the final press to be released so the same input cannot activate Quit.

Two isolated Steam encounters exercised five simulated presses each, first during the initial delay and then during the rolling values. Both completed in order, kept the buttons hidden through the last press and restored them on release. Restart produced fresh results and Quit restored campaign state. The window was in the background, so the test supplied synthetic button states to the same input logic. Physical devices and very short taps between frames remain unverified.

An isolated Steam run on Hard collected the opening weapon and killed three enemies. The HUD and results agreed on three kills, and the displayed time was 00:06.28. After Restart Level, death before the pickup showed round 1, 00:00.00, zero kills and Hard. Quit to Menu restored campaign state. A separate visual check used round 11, 1,234 kills and Exterminatus to check the layout. The game ran muted and the lifecycle test simulated skip input.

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
* Eyes of Change uses the sequel's attack instead of the original enemy transformations. The sequel still controls attack selection, damage, projectile behavior and summon counts. Relocation effects, landing damage and path choices are approximations.
* Ordered spawn requests use the sequel's portals and pause at 64 tracked combatants. Native summons can exceed that count. The requested preference for off-camera spawns and portal warnings is retained. No extra final-kill slowdown was added.
* Hero-specific equipment, HUD layout and font, voice lines, lighting, collision, pathfinding, secret interactions and results presentation still have differences. The mod does not create native Horde records or achievements.

Run the [verification checks](../docs/Patcher.md#run-the-tests) after regenerating the mod. The live test driver is excluded from the installed script.
