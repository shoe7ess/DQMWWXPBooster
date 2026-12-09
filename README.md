# DQMWWExpBooster

Multiplies the EXP your party earns from battles in **DRAGON QUEST MONSTERS: The Withered World** (PC / Steam). The default is **2x**, and you can switch multipliers on the fly in game with hotkeys. Keys and multipliers are fully configurable in the mod's config file.

## Requirements

- [UE4SS experimental v4.0.0-29 or newer](https://github.com/UE4SS-RE/RE-UE4SS/releases/tag/experimental-latest), installed in `DragonQuestMonsters4\Binaries\Win64\`

## Installation

1. Install UE4SS if you haven't already: extract it into `DragonQuestMonsters4\Binaries\Win64\` so that `dwmapi.dll` and the `ue4ss` folder sit next to the game's `.exe`.
2. Download `DQMWWExpBooster-1.0.0.zip`.
3. Extract it into the game's install folder, the one that contains `DragonQuestMonsters4\`. In Steam, right-click the game, then **Manage → Browse local files**.
4. Check that this folder exists:
   `DragonQuestMonsters4\Binaries\Win64\ue4ss\Mods\DQMWWExpBooster\`
5. Start the game. The mod finds the enemy table in memory about 15–60 seconds after launch, and every battle after that gives boosted EXP.

To update, extract the new zip over the old one. Your settings and chosen multiplier are kept.

## Default keybinds

| Key | Action |
|---|---|
| **Shift + F1** | 1.5x EXP |
| **Shift + F2** | 2x EXP (default) |
| **Shift + F3** | 3x EXP |
| **Shift + F4** | 5x EXP |
| **Shift + F5** | 10x EXP |
| **Shift + F6** | 20x EXP |
| **F7** | Toggle the boost on/off |

- Changes take effect within about 2 seconds and apply to the next battle.
- Choosing a multiplier also turns the boost on if it was off.
- The current multiplier appears in white in the top-left corner for 3 seconds, then fades out.
- Your choice is saved and kept after a restart.
- Turning the boost off restores the game's original EXP values.

## Configuring keys and multipliers

The first time the game runs with the mod, it creates `ue4ss\DQMWWExpBooster_keys.ini`. Edit it and restart the game:

## Configuration File Ini Options:
```ini
; multiplier used until you pick one with a key
default = 2x

; turns the boost on/off ("none" leaves it unbound)
toggle = F7

; show the current multiplier in the top-left corner when it changes (yes / no)
show_text = yes

; multiplier = key   (add, remove or change lines freely; 1x to 100x)
1.5x = SHIFT+F1
2x   = SHIFT+F2
3x   = SHIFT+F3
5x   = SHIFT+F4
10x  = SHIFT+F5
20x  = SHIFT+F6
```

- **Modifiers:** `SHIFT`, `CTRL`, `ALT`. Combine them with `+`, e.g. `CTRL+ALT+F1`.
- **Keys:** `F1`–`F12`, `A`–`Z`, `0`–`9`, `NUM_0`–`NUM_9`, `HOME`, `END`, `PAGE_UP`, `PAGE_DOWN`, `INS`, `DEL`, and the arrow keys `UP_ARROW`, `DOWN_ARROW`, `LEFT_ARROW`, `RIGHT_ARROW`. Any UE4SS key name works.
- **Any multiplier from 1x to 100x**, decimals allowed (e.g. `1.25x = ALT+1`).
- Mistakes such as an unknown key or the same key used twice are reported in `UE4SS.log`, and that line is skipped.
- `show_text = no` turns off the on-screen multiplier text.
- Changing `default` takes effect on the next launch.
- Delete the file to get the defaults back. Updating the mod never overwrites it.

## Uninstall

Delete these from `DragonQuestMonsters4\Binaries\Win64\ue4ss\`:

- `Mods\DQMWWExpBooster\`
- `DQMWWExpBooster_keys.ini`
- `DQMWWExpBooster.ini`
- `DQMWWExpBooster_rows.txt`
- `DQMWWExpBooster_native.log`

No game files are modified, so removing the mod fully restores normal EXP.

## Compatibility

Works alongside **[ScoutBoost](https://github.com/shoe7ess/DQMScoutBoost)** and **[Enemy HP Display](https://github.com/shoe7ess/DQM2HealthBarMod)**.

## Troubleshooting

If EXP isn't boosted, check `ue4ss\DQMWWExpBooster_native.log`. A working install shows a line starting `calibrated from … exp at`, followed by a `scan: … new rows set to …% exp` line. Include that log with any bug report.
