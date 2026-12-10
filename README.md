# Survival Co-op

UE5.8 C++ survival-crafting project inspired by the mechanics and atmosphere of 7 Days to Die A16–A18. Original implementation; working title pending. `Survival` is a provisional code identifier.

## Play on Windows

Download `Survival-Windows-x64.zip` from [Releases](https://github.com/Fussile/Clone/releases) when a playtest is published. Extract the entire ZIP and open `Survival.exe`. GitHub's **Code → Download ZIP** and **Source code (zip)** downloads contain the Unreal project for developers.

Crossroads starts outside the Southern Crossroads gas station. Follow the [region map](Docs/CrossroadsRegion.svg) to the warehouse, the city loop, and General Hospital. Use **WASD** and the mouse to move and look, **Space** to jump, **Left Shift** to sprint, **C** to toggle crouch, **Z** to toggle prone, **V** to switch to third person, and **E** to search the building materials crate in the shop.

**Crossroads Metro (single-player).** Press **E** at a station lift, stair entrance or service hatch to enter. The North–South line runs from South Garrison through Crossroads Central to Regional Mall. Change at Central for West Works or University on the Crosstown line. Trains are out of service. Walk the tracks, watch for infected, and look for ladders in the maintenance passages to return to the surface.

In deep water, look and move to swim, hold **Space** to rise, or hold **C** to dive. Watch the **O2** meter when your head goes under. Surfacing restores oxygen. Wet clothing dries gradually on land and increases the calorie cost of cold weather. Search fallen logs for timber, or exposed geodes for stone.

**Water and fieldcraft.** Press **E** while wading to drink, or use an empty bottle to collect untreated water. Raw water has an 80% illness chance. Straining it with cloth or a reusable filter pump reduces that to 65%. Illness drains food and water for one minute. Boil raw or strained water at a campfire or electric stove with a pot installed. At a chemistry set, carry the pot. Drinking clean water restores 42 thirst and returns a bottle when space permits.

**Stations.** In **I → Crafting**, make a station kit, put it on the belt, aim at level ground, and left-click. Press **E** on the station to open crafting. Use the equipment buttons to fit or remove modules. Machine recipes use a lathe, mill, or sawmill. Chemistry recipes use a catalyst, decanter, or pressure chamber. Fit a crucible to refine ore, and add blower bellows to save fuel on batches. The forge accepts a mold for future casting recipes. A radiator grill unlocks campfire meals. A stove oven unlocks baked meals and an efficient power supply cuts batch energy use. Printer recipes consume standard or reinforced filament. The printer also accepts the efficient power supply. Look for machining, chemistry, and steelworking manuals in office loot.

**Gathering and recovery.** Press **E** at a tree trunk to gather timber and fibers, or use a stone axe for a larger yield. Geodes supply stone and ore. Vehicles and hardware containers supply plastic and scrap. Fieldcraft recipes include a spear, a building hammer, woven clothing and a bedroll. To recycle equipment, select one in the pack and choose **Scrap one**. Unequip a garment to scrap it. Recovery is 20% per constituent, with fractions carried forward between items.

Press **B** to open the build menu. Choose blocks, floors, stairs, or a door frame. Finish the plan to create a wood frame. Equip a primitive hammer and **right-click** the piece to add wood infill, reinforce it, then upgrade through scrap metal, iron, and forged steel. **Left-click** places a blueprint on the 1.05 m grid. Press **E** to finish a blueprint or **X** to remove it. Stairs rise one full cube. A grounded timber wall can carry five cubes out from its upper block. A door frame reserves two stacked cells and mounts on the edge nearest the aim point. Rotate the frame twice with **R** to reverse its swing direction while keeping the same edge. Craft a timber door in the pack and press **E** on the finished frame to install it. Press **E** again to open or close the door.

Search the darker case inside the shop for the sidearm, then move it from the backpack into a toolbelt slot. With the build menu closed, **left-click** fires, **right mouse** aims down sights, and **R** reloads. With a firearm equipped, look down at least 45° and hold **R** to choose ammunition. Move the mouse toward an icon and release **R** to reload. Dim icons have no reserve. Releasing over the centre cancels. Rounds damage finished structures. **E** repairs a damaged piece, and **K** dismantles it in build mode.

Press **E** to search a container. Walk away to pause the countdown and press **E** again when you return. Once it opens, drag stacks to organize the loot grid, **Shift**-click to transfer a stack, or press **R** to take everything that fits. Press **I** to open the backpack alongside the container and drag individual stacks into specific slots. Press **I** to open the pack and crafting menu. The pack holds stacks. Drag a stack to move or merge it, and **Ctrl**-drag to split it. **Right-click** uses an item, and **double-click** or **Shift**-click moves an eligible stack into the toolbelt. Drag between the backpack and toolbelt to move or swap stacks, or press **1–6** with a backpack stack selected. Select a slot with a number key or the mouse wheel in play, then left-click to use the selected item. Open the **Crafting** tab to search recipes for bandages, doors, and field dressings. Movement and cold increase food expenditure, and spending stamina increases water loss. A full day takes 75 real minutes. Each season lasts 14 game days, beginning in fall. Daylight ranges from six hours in winter to eighteen in summer. Zombies investigate sight and sound, attack player-built obstacles, and can break through world doors and shutters. Earning XP and reaching new carried-loot values attract scouts. Their arrival gives you warning before a larger horde can attack after dark. Level and recent backpack and toolbelt value determine its strength. **F5** restarts Crossroads. In a development build, open the console with **~** and enter `SetTimeOfDay 21.5` to jump to 21:30 on the current day. As host, use `SetSeason Winter` and `SetWeather Snow` to preview snowfall, then aim at an exposed patch within four metres and enter `ShovelSnow` to clear it. New snowfall fills the patch again. `SetWeather Clear` stops precipitation. `SetSeason Spring` starts the thaw and `SetWeather Auto` restores the weather cycle. **G** tests a level-scaled horde at midnight.

The dark locker at the back of the shop holds a bolt-action rifle, rifle ammunition and a builder's guide. Move the rifle to the toolbelt and select its slot. **Left-click** fires and cycles the bolt, and **R** reloads from the rifle's separate reserve. Hold **right mouse** for first-person ADS. The pistol aligns both iron sights, and the rifle magnifies the scene inside its scope. The survivor carries the weapon in third person. Spare weapon parts appear in supply caches. Select either weapon and choose **Modify** or press **M**. Drag a matching part onto a slot to install or swap it. Remove a part to return it to the backpack. Every required slot must be filled to aim, fire, or reload. Rifle quality is the average of the installed parts and sets its base damage.

Open **I**, then **Skills**. The catalog uses rank caps and knowledge requirements from the archived [Alpha 16.4 progression data](https://github.com/tassoneroberto/7dtd-assets/blob/main/alpha16.4/Config/progression.xml). Physical, coordination, and basic crafting skills improve through practice. Each character level awards six points to spend in the knowledge trees. Open **Stats** to see rank and progress for skills learned through practice. In **Character**, drag the portrait to rotate it. Read the builder’s guide, scavenger’s field notes, or field dressing schematic from the Backpack or skill detail pane to learn one rank directly. Field Dressings can also be unlocked by spending points in the Survival tree. Planned systems show their requirements in the appropriate tree.

**Caps Lock** toggles a 100 m/s standing movement speed in editor and Development builds. The HUD shows when test speed is enabled.

Loot rolls when the first player finishes searching a container. The **Character** tab shows loot GameStage, which is character level plus completed days survived during the current life, with the day bonus capped at the character's level. Each source has a weighted item pool and a point budget that grows with GameStage. The budget also uses the source's difficulty multiplier and minimum value. The roll spends as close to its target as the available items and slots allow. Weapons and parts use quality **1–999**. Each weapon has its own parts, loaded ammunition, and mods.

| Source | Stage 1 budget | Typical contents |
| --- | ---: | --- |
| Mailbox | 15 | Cloth and reading material |
| Vehicle | 36 | Provisions, medical supplies, and clothing |
| Checkpoint supply crate | 92 | Supplies and pistol parts |
| Police armory | 250 | Commonly two low-quality pistols with supplies |
| Military armory | 120 minimum | A guaranteed pistol, with stronger weapons and parts at higher stages |

Item values, pools, and profile defaults are in `Source/Survival/Private/SurvivalLootBudget.cpp` and `SurvivalGear.h`. A placed crate can raise its minimum with `MinimumLootValue` and change the regional scaling with `LootDifficultyMultiplier`. Authored contents count toward the budget and duplicate limit. A second copy of a non-stackable item rolls at one-eighth weight, regardless of quality. Random loot stops at two copies per item. Precise spending depends on the available loot and grid space.

Press **E** to search marked supply containers, refrigerators and safes. Break environmental props for small material drops. Geodes yield stone and ore, while machinery yields scrap and a spring. Leaving and returning to a World Partition cell preserves remaining loot and slot arrangement until the shared server refresh, every three in-game days of active world time by default. Set `LootRefreshDays` in `Config/DefaultGame.ini` to change the interval.

## Building and hunting in single-player

Craft a kit, move it to the toolbelt, select it, aim at a clear floor and press primary action. Use **E** to rest at a bedroll, bed or chair. A claim block protects player construction and storage within 32 metres from daily weathering, including the supports holding up protected pieces. Damage and demolition still work. Placed base objects live in the persistent level for the current world session.

Small boxes hold 8 slots, crates 16 and lockers 32. Open one with **E**. Drag from the backpack to store a stack, or Ctrl-drag to store half. Shift-click a stored stack to withdraw it, or press **R** to take everything that fits. Player storage is exempt from scavenging loot refreshes.

Pack a solar panel or generator with **Alt+E**. Select its inventory kit on the toolbelt and aim at level ground to see the blue placement silhouette. **P** places the selected kit. A generator keeps its fuel and engine condition when packed.

Equip a siphoning kit and press **Shift+E** on an abandoned car to recover one can of low-quality benzine. Refine the can at a chemistry set or use it directly. Choose a fuel grade from the vehicle hood after putting cans in the trunk. **Shift+E** fuels a generator, using refined benzine first, then low-quality benzine, then a power cell. **Ctrl+E** spends one gear to restore up to 40 percentage points of generator condition.

Place a work lamp and a battery within 12 metres. Press **E** on the lamp, then **E** on the battery to wire them. A solar panel or fueled generator can charge the same battery. The lamp goes dark when charge runs out and relights when power returns.

Hunt pigs, bears, wolves, elk, snakes, roosters, bluebirds, doves and pigeons. Strike a carcass with the hunting knife or a chopping tool until its HP reaches zero. The final strike awards the harvest, and the hunting knife gives the largest yield. In single player, excess materials drop beside the body. Unharvested carcasses expire after two minutes. Roast game meat over a basic campfire or install a cooking pot to make game stew with fat and water. Zombie corpses yield infected tissue and bones.

## Development roadmap

### Respawn and introduction

Implement the opening sequence and respawn flow after the core mechanics are complete. Use the team's introduction when it is ready.

| Outcome | Design |
| --- | --- |
| Single-player, first recoverable incapacitation | Wake up in a raider holding cell after a short, skippable scene. Keep character progress. Escape with the option to recover confiscated carried gear nearby. Once the survivor reaches safety and recovers, they can survive another capture. |
| Single-player, full death | A fatal outcome or another incapacitation before recovery triggers a full death. The survivor respawns with injuries cleared and character progress intact. World time and events continue. Carried gear drops at the death site. |
| Multiplayer | The affected player wakes at a hostile camp while the world and other players continue, including when the host's character dies. On a recoverable incapacitation, confiscated gear is nearby. On a full death, injuries clear and carried gear follows the same recovery rules as in single-player. |

After the first incapacitation, stabilize injuries with the lowest-tier applicable treatment. Preserve any higher-tier treatment already applied. If the survivor cast their broken arm before being downed by a zombie, the cast stays in place. Apply this rule to injuries individually so capture preserves prior care without granting free upgrades.

On full death, backpack contents, toolbelt items and equipped gear drop together. The player can return and take any of them before scavengers arrive. When the recovery window closes, scavengers haul whatever remains to a small bandit camp. Give the player a lead to that camp and keep the stash recoverable there. Place it so a survivor can reach it by stealth with empty hands. Recovering the gear is optional, so the player can also rebuild from scratch. Tune the recovery window in playtests.

### Base building and zombie breaches

The current grid-building system has blueprints, material upgrades, repairs, and support-driven collapse. Zombies can already damage finished player-built pieces and break world doors and shutters in their immediate path. Most authored shells are static, and the current pursuit logic can get stuck outside a building or underneath a player on a higher floor.

- Build on the existing support system with clearer snap and support previews, useful defensive pieces, and readable damage and repair states.
- Give zombies routes into and through occupied buildings. Let them use reachable entrances and stairs, attack a barrier on that route, and continue once the opening is clear.
- Give defensible world buildings authored breach points such as doors, shutters, windows, and weak wall panels. Keep the major shell intact and let players reinforce those openings to buy time. Test a boarded-up storefront and an upper-floor holdout before rolling the system out to more POIs.

### Content still in production

- Perk-system overhaul pending the team's Excel workbook.
- Item sprites, heavier weapons, and additional modifications.
- Handcrafted points of interest, including routes and breach points for buildings players can fortify.

## Build a playtest ZIP

On Windows with Unreal Engine 5.8 and its supported C++ toolchain installed, run this from the repository root in PowerShell. Use your own UE 5.8 installation path.

```powershell
powershell -ExecutionPolicy Bypass -File .\Tools\package_windows.ps1 -EngineRoot 'C:\Program Files\Epic Games\UE_5.8'
```

Pass `-Configuration Development` to the packaging script to enable the test speed in a standalone build.

The script builds the editor target, imports the starter art, bakes and saves the region if needed, and cooks a standalone Windows build that opens the region. It writes `Dist/Survival-Windows-x64.zip` with app-local prerequisites. Before publishing, extract the ZIP on a Windows PC without Unreal Editor and run the [region playtest](Docs/StandardWorld.md#m4-editor-playtest). Attach the verified ZIP to a GitHub Release for the commit you built.

For editor-only work, build and open `Survival.uproject`. The first editor launch prepares and opens the region. Wait for `Crossroads: region ready. You can press Play.` in the Output Log on the first launch. Subsequent launches open the saved region. If preparation fails, the editor displays the error and writes the traceback to `Saved/Logs/Survival.log`. The full region retries the next time you open the editor. See the [region guide](Docs/StandardWorld.md) for the route and the [blockout guide](Docs/CrossroadsBlockout.md) for the original defense test map.

To update an existing checkout from a GitHub source ZIP, close Unreal Editor and merge the ZIP into the project root, overwriting matching files. Keep `Content/CitySampleBuildings`, `Content/OvergrownFactoryENV`, and the existing generated content. Rebuild the **Development Editor** target and reopen the project. Crossroads detects the changed bake scripts and refreshes the existing map.

The regional appearance bake reads Black Alder from `Content/BlackAlder` with its `MSPresets` dependencies, Landscape Pro surface textures from `Content/STF`, and the High tier of `Forest_Floor_wgyhdgy` from `Content/Fab/Megascans/Surfaces`. The Output Log names the terrain scans and counts the planted alders. A change to these packs refreshes the biome stage on an already prepared region.

To finish the optional Water Advanced bake, select **Hydro bend - baked river** at the northern hydro intake. In the river component choose **Live Sim**, press **Reset**, and let the current settle around the three boulders. Use **Bake**, switch to **Water Component With Baked Sim**, and save the generated assets and level. The bend uses ordinary river water until a simulation is baked.

If an incremental bake leaves broken buildings, close Unreal Editor and run this from the project root before reopening the project.

```powershell
powershell -ExecutionPolicy Bypass -File .\Tools\reset_crossroads_world.ps1
```

The script moves the region map, its World Partition packages, generated world art and bake state into `Saved/CrossroadsWorldBackup-*`. It leaves both Fab packs, the source art and the playtest log in place. Add `-WhatIf` to preview the files it will move. The next editor launch rebuilds the region. To restore hand edits, close the editor, move the newly generated copies aside, and copy the backed-up paths to their original locations.

See [architecture](ARCHITECTURE.md), [decisions](DECISIONS.md), [asset manifest](ASSETS.md), and [M0 checklist](Docs/M0.md). Proposed choices remain provisional until confirmed by the developer.
