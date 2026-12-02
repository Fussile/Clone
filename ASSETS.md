# Asset manifest and intake policy

Commercial-use licensing is allowed; CC0 is optional. This supersedes the brief's CC0-only wording for art, models, textures, audio and other third-party assets.

The [crossroads source art](SourceArt/Crossroads) is ready to import into Unreal. See the [import guide](Docs/CrossroadsArt.md).

For each asset record: name/version, creator, source URL, exact license/version, acquisition date, retained license evidence, attribution text, modification notes, game redistribution conditions, and permission to redistribute the raw source.

| Asset | Creator / source | License | Attribution | Raw source redistribution | Repository path |
| --- | --- | --- | --- | --- | --- |
| Basic Human Male | [DNC44 on Sketchfab](https://sketchfab.com/3d-models/basic-human-male-598d1d1866df48f999fabadb017429d1) | CC BY 4.0 | [Survivor attribution](Docs/SurvivorAttribution.txt) | Allowed with attribution | `SourceArt/Crossroads/Survivor/SK_Survivor.glb` |
| Asphalt021 | [ambientCG](https://ambientcg.com/view?id=Asphalt021) | CC0 1.0 | Optional | Allowed | `SourceArt/Crossroads/ambientCG/Asphalt021/` |
| Concrete034 | [ambientCG](https://ambientcg.com/view?id=Concrete034) | CC0 1.0 | Optional | Allowed | `SourceArt/Crossroads/ambientCG/Concrete034/` |
| Ground036 | [ambientCG](https://ambientcg.com/view?id=Ground036) | CC0 1.0 | Optional | Allowed | `SourceArt/Crossroads/ambientCG/Ground036/` |
| Defense sidearm | [9mm Pistol by TORI106](https://sketchfab.com/3d-models/9mm-pistol-43bc09f5aace4346a8a2b6e1580fc03f) | CC BY 4.0 | [Sidearm attribution](Docs/SidearmAttribution.txt) | Allowed with attribution | `SourceArt/Crossroads/Weapons/SM_CrossroadsSidearm.glb` |
| First-person arms and pistol animations | [FPS pistol animations by Cransh](https://sketchfab.com/3d-models/fps-pistol-animations-0d7a343dcb6f401197a73c91aee93f6d) | CC BY 4.0 | [Viewmodel attribution](Docs/SidearmViewmodelAttribution.txt) | Allowed with attribution | `SourceArt/Crossroads/Weapons/fps_pistol_animations.glb` |
| First-person magazine | [Kama Model 81 magazine by KING MUFFIN](https://sketchfab.com/3d-models/kama-model-81-magazine-9d704c90dfa246afb3d3ea91552d6c45) | CC BY 4.0 | [Magazine attribution](Docs/MagazineAttribution.txt) | Allowed with attribution | `SourceArt/Crossroads/Weapons/SM_Magazine.glb` |
| M3 rifle mesh | [Rifle by Yudin Vadim](https://sketchfab.com/3d-models/rifle-c2c569b6250743c7bf66297413045313) | CC BY 4.0 | [Rifle attribution](Docs/RifleAttribution.txt) | Allowed with attribution | `SourceArt/Crossroads/Weapons/wooden_bolt_rifle.glb` |
| M3 rifle animation reference | [sniper animated by DJMaesen](https://sketchfab.com/3d-models/sniper-animated-eae1ba5b43ae4bc89b0647fb5d8a2d27) | CC BY 4.0 | [Rifle attribution](Docs/RifleAttribution.txt) | Allowed with attribution | `SourceArt/Crossroads/Weapons/sniper_animated.glb` |
| Station zombie | [Zombie (Rigged & Animated) by Aiden Studios](https://sketchfab.com/3d-models/zombie-rigged-animated-131688807ad444609ed9b2ed572dc4aa) | CC BY 4.0 | [Zombie attribution](Docs/ZombieAttribution.txt) | Allowed with attribution | `SourceArt/Crossroads/Enemy/zombie_rigged__animated.glb` |

Acquired November 20, 2026. The ambientCG preview maps were resized from the 1K-JPG releases to 512 px and re-encoded as JPEG for the first blockout. See [ambientCG's license](https://docs.ambientcg.com/license/) for the full terms.

Crossroads preparation imports the bundled GLB. The model was adapted into one mesh with two material slots. It retains the source triangle counts and includes 1K versions of the six embedded base-color, metallic/roughness, and normal textures. The Windows playtest ZIP includes the attribution notice.

The station zombie source is copied byte-for-byte from the `content` branch. Preparation combines its five skinned parts and imports the original skeleton, textures, and three bone animations. The facial morph tracks are omitted from the generated mesh.

This repository is public. Commercial game use alone does not establish permission to publish raw asset files. Check the actual terms before committing; use private delivery and reproducible import instructions when raw redistribution is restricted. Content/Restricted is ignored as a guardrail, not proof of compliance. Git LFS does not make assets private. Store required acknowledgments for inclusion in shipped credits.

### Central Parish, door leaves and roof ladders

The content branch supplies `World/eastern_orthodox_church_old.glb`, `World/door-pack-asset-key-pack-one-material.zip` and `World/roof_ladder_slightly_weathered.glb`. The parish uses the cropped upper church above an authored nave. The door variants use the pack's aged timber, glazed and service leaves, with centered bounds for the gameplay hinges. The reference hospital uses the City Sample NYG Triangle hero building.

### Crossroads resident characters

The nine animated resident GLBs in `SourceArt/Crossroads/Residents` use the [Microsoft Rocketbox avatar and animation library](https://github.com/microsoft/Microsoft-Rocketbox/tree/0943055db6ec570bcef9f2c8b41c9e5467c808f9). Copyright 2020 Microsoft, MIT. The shipped notice is in [Rocketbox-MIT.txt](Content/Credits/Rocketbox-MIT.txt). Retrieved December 2, 2026.

| Game model | Original Rocketbox avatar |
| --- | --- |
| Ellis | Female_Adult_04 |
| Mack | Female_Adult_13 |
| Kit | Medical_Female_03 |
| Pax | Fire_Female_03 |
| Ash | Sports_Female_02 |
| Rowan | Female_Adult_07 |
| Hood | Male_Adult_07 |
| Brick | Male_Adult_10 |
| Track | Male_Adult_17 |

The game models retain the original textured faces, hair, clothing and skin weights. Adaptations include fitted cloth wraps, standardized attachment joints, compressed material maps and in-place loops from the Rocketbox breathing and walking clips. Existing Crossroads equipment is attached in game.
