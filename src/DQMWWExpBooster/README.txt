DQMWWExpBooster v1.0.0 - DRAGON QUEST MONSTERS: The Withered World (PC / Steam)
==============================================================================

Multiplies the EXP your party earns from defeating enemies. Default is 2x; switch multipliers
in game with hotkeys. Keys and multipliers can be changed in a settings file.

REQUIRES
  UE4SS experimental v4.0.0-29 or newer, installed in
  DragonQuestMonsters4\Binaries\Win64\

INSTALL
  Extract the zip into the game folder (the one that contains DragonQuestMonsters4\) and
  overwrite if asked.

DEFAULT KEYS
  F7         toggle the EXP boost on/off (original EXP values come back when off)
  Shift+F1   1.5x
  Shift+F2   2x   (default)
  Shift+F3   3x
  Shift+F4   5x
  Shift+F5   10x
  Shift+F6   20x
  Changes apply within ~2 seconds to battles started afterwards. Picking a multiplier also turns
  the boost on, and shows it in the top-left corner for 3 seconds. Your choice is saved and kept across restarts.

CHANGING KEYS / MULTIPLIERS
  Edit ue4ss\DQMWWExpBooster_keys.ini (created the first time the game runs with the mod),
  then restart the game. Example:

    default = 2x          ; multiplier used until you pick one
    toggle  = F7          ; on/off key ("none" = unbound)
    show_text = yes       ; show the multiplier on screen when it changes (yes / no)
    1.5x    = SHIFT+F1    ; multiplier = key, add or remove lines freely (1x - 100x)
    4x      = CTRL+ALT+4

  Modifiers: SHIFT, CTRL, ALT. Keys: F1-F12, A-Z, 0-9, NUM_0-NUM_9, HOME, END, PAGE_UP,
  PAGE_DOWN, INS, DEL, arrow keys (UP_ARROW, ...). Mistakes are reported in UE4SS.log.
  Delete the file to get the defaults back. Updating the mod never overwrites it.

HOW IT WORKS
  The game keeps a copy of its enemy table in memory. The mod finds each enemy's row there and
  multiplies its EXP value. No game files are changed. The first scan takes 15-60 seconds after
  launch; the boost applies to battles started after that.

FILES (in DragonQuestMonsters4\Binaries\Win64\ue4ss\)
  DQMWWExpBooster_keys.ini     your key / multiplier settings
  DQMWWExpBooster.ini          current state (on/off, multiplier)
  DQMWWExpBooster_rows.txt     enemy rows exported from the game's table
  DQMWWExpBooster_native.log   what the helper did - include this with any bug report

COMPATIBILITY
  Works alongside ScoutBoost and Enemy HP Display.

UNINSTALL
  Delete ue4ss\Mods\DQMWWExpBooster\ and the four DQMWWExpBooster files listed above.
