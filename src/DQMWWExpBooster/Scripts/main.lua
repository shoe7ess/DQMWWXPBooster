-- DQMWWExpBooster v1.0.0 for DRAGON QUEST MONSTERS: The Withered World (PC / Steam)
-- Multiplies the EXP your party earns from defeating enemies.
--
-- How it works: the game copies its enemy table (DT_BattleEnemy) into native memory. This script
-- exports each enemy's identifying stats plus its EXP to ue4ss\DQMWWExpBooster_rows.txt and loads
-- native\DQMWWExpBooster.dll, which finds those rows in memory and multiplies the EXP value.
-- Nothing on disk is changed; the original values come back when you toggle it off or restart.
--
-- Default keys: F7 toggles the boost on/off.
--               Shift+F1 = 1.5x, Shift+F2 = 2x, Shift+F3 = 3x, Shift+F4 = 5x, Shift+F5 = 10x, Shift+F6 = 20x
-- Changing the multiplier or toggling shows it top-left for 3 s (show_text in the keys file).
-- Keys, multipliers and the default are set in ue4ss\DQMWWExpBooster_keys.ini (created on first run).
-- Current state: ue4ss\DQMWWExpBooster.ini (enabled / percent). Log: ue4ss\DQMWWExpBooster_native.log

local DT_PATH   = "/Game/DataTable/Parameter/Battle/Enemy/DT_BattleEnemy.DT_BattleEnemy"
-- Files live in the ue4ss folder, NOT in this mod folder (writing inside a mod folder can trigger
-- UE4SS auto-reload mid-run, which crashes this game).
local ROWS_FILE = "ue4ss/DQMWWExpBooster_rows.txt"
local INI_FILE  = "ue4ss/DQMWWExpBooster.ini"
local KEYS_FILE = "ue4ss/DQMWWExpBooster_keys.ini"
local DLL_FILE  = "ue4ss/Mods/DQMWWExpBooster/native/DQMWWExpBooster.dll"

local function log(s) print("[DQMWWExpBooster] " .. s .. "\n") end

-- ---------------------------------------------------------------- key settings file
local DEFAULT_KEYS = [[
; DQMWWExpBooster key settings
; Edit this file, then restart the game (or press Ctrl+R if UE4SS hot reload is on).
; Delete it to get the defaults back. Mod updates never overwrite it.
;
; Key format:   KEY  or  MODIFIER+KEY  or  MODIFIER+MODIFIER+KEY
;   modifiers:  SHIFT, CTRL, ALT
;   keys:       F1-F12, A-Z, 0-9, NUM_0-NUM_9, HOME, END, PAGE_UP, PAGE_DOWN, INS, DEL,
;               UP_ARROW, DOWN_ARROW, LEFT_ARROW, RIGHT_ARROW (any UE4SS Key name works)
;   none        leaves an action unbound

; multiplier used until you pick one with a key below
default = 2x

; turns the boost on/off
toggle = F7

; show the current multiplier in the top-left corner when it changes (yes / no)
show_text = yes

; multiplier = key   (add, remove or change lines freely; anything from 1x to 100x)
1.5x = SHIFT+F1
2x   = SHIFT+F2
3x   = SHIFT+F3
5x   = SHIFT+F4
10x  = SHIFT+F5
20x  = SHIFT+F6
]]

local DIGIT_KEYS = { ["0"] = "ZERO", ["1"] = "ONE", ["2"] = "TWO", ["3"] = "THREE", ["4"] = "FOUR",
                     ["5"] = "FIVE", ["6"] = "SIX", ["7"] = "SEVEN", ["8"] = "EIGHT", ["9"] = "NINE" }
local KEY_ALIASES = { DELETE = "DEL", INSERT = "INS", ESC = "ESCAPE", PGUP = "PAGE_UP", PGDN = "PAGE_DOWN", PAGEUP = "PAGE_UP",
                      PAGEDOWN = "PAGE_DOWN", UP = "UP_ARROW", DOWN = "DOWN_ARROW", LEFT = "LEFT_ARROW", RIGHT = "RIGHT_ARROW" }

local function keyByName(name)
    name = DIGIT_KEYS[name] or KEY_ALIASES[name] or name
    local n0 = name:match("^NUM_?(%d)$"); if n0 then name = "NUM_" .. DIGIT_KEYS[n0] end
    local ok, k = pcall(function() return Key[name] end)
    if ok and k ~= nil then return k end
    return nil
end

-- "SHIFT+F1" -> key, {modifiers}, normalised text; "none" -> false; invalid -> nil, error
local function parseBinding(spec)
    spec = spec:gsub("%s+", ""):upper()
    if spec == "" or spec == "NONE" then return false end
    local mods, modNames, keyName, seenMod = {}, {}, nil, {}
    for part in spec:gmatch("[^+]+") do
        local m = (part == "CTRL" or part == "CONTROL") and "CONTROL" or (part == "SHIFT" and "SHIFT") or (part == "ALT" and "ALT")
        if m then
            if not seenMod[m] then seenMod[m] = true; mods[#mods + 1] = ModifierKey[m]; modNames[#modNames + 1] = (m == "CONTROL") and "CTRL" or m end
        elseif keyName then return nil, "more than one key in '" .. spec .. "'"
        else keyName = part end
    end
    if not keyName then return nil, "no key in '" .. spec .. "'" end
    local k = keyByName(keyName)
    if k == nil then return nil, "unknown key '" .. keyName .. "'" end
    modNames[#modNames + 1] = keyName
    return k, mods, table.concat(modNames, "+")
end

local function parsePercent(text)
    local x = tonumber((text:gsub("%s+", ""):gsub("[xX]$", "")))
    if not x then return nil end
    local p = math.floor(x * 100 + 0.5)
    if p < 100 or p > 10000 then return nil end
    return p
end

local function loadKeySettings()
    local f = io.open(KEYS_FILE, "r")
    if not f then
        local w = io.open(KEYS_FILE, "w"); if w then w:write(DEFAULT_KEYS); w:close() end
        f = io.open(KEYS_FILE, "r")
    end
    local text = DEFAULT_KEYS
    if f then text = f:read("*a") or DEFAULT_KEYS; f:close() end
    local cfg = { default = 200, toggle = nil, presets = {}, showText = true }
    local lineNo = 0
    for rawLine in (text .. "\n"):gmatch("([^\r\n]*)\r?\n") do
        lineNo = lineNo + 1
        local line = rawLine:gsub("[;#].*$", "")
        local lhs, rhs = line:match("^%s*([^=]-)%s*=%s*(.-)%s*$")
        if lhs and lhs ~= "" then
            local name = lhs:lower()
            if name == "default" then
                local p = parsePercent(rhs)
                if p then cfg.default = p else log(string.format("keys file line %d: bad default '%s' (use e.g. 2x)", lineNo, rhs)) end
            elseif name == "show_text" then
                local v = rhs:lower()
                if v == "yes" or v == "on" or v == "true" or v == "1" then cfg.showText = true
                elseif v == "no" or v == "off" or v == "false" or v == "0" then cfg.showText = false
                else log(string.format("keys file line %d: show_text should be yes or no", lineNo)) end
            elseif name == "toggle" then
                local k, mods, label = parseBinding(rhs)
                if k == nil then log(string.format("keys file line %d: %s", lineNo, mods))
                elseif k then cfg.toggle = { key = k, mods = mods, label = label } end
            else
                local p = parsePercent(lhs)
                if not p then
                    log(string.format("keys file line %d: '%s' is not a multiplier (use e.g. 3x)", lineNo, lhs))
                else
                    local k, mods, label = parseBinding(rhs)
                    if k == nil then log(string.format("keys file line %d: %s", lineNo, mods))
                    elseif k then cfg.presets[#cfg.presets + 1] = { key = k, mods = mods, label = label, percent = p } end
                end
            end
        end
    end
    return cfg
end

local KEYS = loadKeySettings()
local CONFIG = { PERCENT = KEYS.default }

local enabled, percent, savedDefault = true, CONFIG.PERCENT, nil
local f = io.open(INI_FILE, "r")
if f then
    for line in f:lines() do
        local e = line:match("^enabled=(%d+)"); if e then enabled = (e ~= "0") end
        local p = line:match("^percent=(%d+)"); if p then percent = tonumber(p) end
        local d = line:match("^default=(%d+)"); if d then savedDefault = tonumber(d) end
    end
    f:close()
end
-- the last key choice is kept, unless the default in the keys file was changed since
if not percent or percent < 100 or percent > 10000 or (savedDefault and savedDefault ~= CONFIG.PERCENT) then percent = CONFIG.PERCENT end

local function writeIni()
    local w = io.open(INI_FILE, "w")
    if w then w:write(string.format("enabled=%d\npercent=%d\ndefault=%d\n", enabled and 1 or 0, percent, CONFIG.PERCENT)); w:close() end
end
writeIni()

local function label(p) return string.format("%gx", p / 100) end

-- Load the native helper once per game session (LoadLibrary keeps it loaded across UE4SS reloads).
local okLoad, errLoad = pcall(function()
    local r, err = package.loadlib(DLL_FILE, "*")
    if not r then error(tostring(err)) end
end)
if okLoad then log("native helper loaded") else log("could not load native helper: " .. tostring(errLoad)) end

local function exportRows()
    local dt = StaticFindObject(DT_PATH)
    if not (dt and dt:IsValid()) then pcall(function() dt = LoadAsset(DT_PATH) end) end
    if not (dt and dt:IsValid()) then return false end
    local seen, lines = {}, {}
    dt:ForEachRow(function(rn, row)
        local exp = tonumber(row.exp) or 0
        if exp > 0 then
            local key = string.format("%d %d %d %d %d %d",
                tonumber(row.scout_factor) or 0, tonumber(row.getting_up_factor) or 0,
                tonumber(row.hp) or 0, tonumber(row.mp) or 0, exp, tonumber(row.gold) or 0)
            if not seen[key] then seen[key] = true; lines[#lines + 1] = key end
        end
    end)
    if #lines == 0 then return false end
    local text = table.concat(lines, "\n") .. "\n"
    local old = ""
    local r = io.open(ROWS_FILE, "r"); if r then old = r:read("*a") or ""; r:close() end
    if old ~= text then
        local w = io.open(ROWS_FILE, "w"); if w then w:write(text); w:close() end
        log(string.format("exported %d enemy rows", #lines))
    end
    return true
end

local function tryExport()
    local ok, res = pcall(exportRows)
    if ok and res then return end
    ExecuteInGameThreadWithDelay(5000, tryExport)
end
ExecuteInGameThreadWithDelay(3000, tryExport)


-- ---------------------------------------------------------------- on-screen text
-- A tiny UserWidget (canvas + one TextBlock) added to the viewport. It borrows the font of one of
-- the game's own text blocks so it renders in the same font. Shown for 3 s, then fades out.
local OSD_NAME, OSD_HOLD_MS, OSD_FADE_MS, OSD_STEP_MS = "DQMWWExpBoosterOSD", 3000, 600, 50
local osd = { widget = nil, text = nil, gen = 0 }
local VIS_HIDDEN, VIS_HIT_TEST_INVISIBLE = 2, 3

local function valid(o) return o ~= nil and pcall(function() return o:IsValid() end) and o:IsValid() end

local function borrowFont(tb)
    local src
    for _, t in ipairs(FindAllOf("TextBlock") or {}) do
        local ok, good = pcall(function()
            return t:GetFName():ToString() ~= "OSDText" and t.Font.FontObject ~= nil and t.Font.FontObject:IsValid()
        end)
        if ok and good then src = t; break end
    end
    if src then
        pcall(function() tb:SetFont(src.Font) end)
        pcall(function() tb.Font.FontObject = src.Font.FontObject end)
        pcall(function() tb.Font.TypefaceFontName = src.Font.TypefaceFontName end)
    end
    pcall(function() tb.Font.Size = 26 end)
end

local osdCount = 0
local function removeOldOsd()   -- overlays left over from before a mod reload
    for _, old in ipairs(FindAllOf("UserWidget") or {}) do
        pcall(function()
            if old:GetFName():ToString():find(OSD_NAME, 1, true) == 1 then old:RemoveFromParent() end
        end)
    end
end
ExecuteInGameThread(function() pcall(removeOldOsd) end)

local function createOsd()
    removeOldOsd()
    local gi = FindFirstOf("GameInstance")
    if not valid(gi) then return false end
    osdCount = osdCount + 1
    local unique = string.format("%s_%d_%d", OSD_NAME, os.time(), osdCount)   -- never reuse a name
    local w = StaticConstructObject(StaticFindObject("/Script/UMG.UserWidget"), gi, FName(unique))
    if not valid(w) then return false end
    local tree = StaticConstructObject(StaticFindObject("/Script/UMG.WidgetTree"), w, FName("WidgetTree"))
    w.WidgetTree = tree
    local canvas = StaticConstructObject(StaticFindObject("/Script/UMG.CanvasPanel"), tree, FName("OSDCanvas"))
    tree.RootWidget = canvas
    local tb = StaticConstructObject(StaticFindObject("/Script/UMG.TextBlock"), tree, FName("OSDText"))
    borrowFont(tb)
    pcall(function() tb:SetColorAndOpacity({ SpecifiedColor = { R = 1, G = 1, B = 1, A = 1 }, ColorUseRule = 0 }) end)
    pcall(function() tb:SetShadowOffset({ X = 2, Y = 2 }) end)
    pcall(function() tb:SetShadowColorAndOpacity({ R = 0, G = 0, B = 0, A = 0.85 }) end)
    local slot = canvas:AddChildToCanvas(tb)
    pcall(function() slot:SetAutoSize(true) end)
    pcall(function() slot:SetPosition({ X = 40, Y = 30 }) end)
    pcall(function() w:SetVisibility(VIS_HIDDEN) end)
    osd.widget, osd.text = w, tb
    return true
end

local function showOsd(message)
    if not KEYS.showText then return end
    ExecuteInGameThread(function()
        local ok, err = pcall(function()
            if not (valid(osd.widget) and valid(osd.text)) then
                if not createOsd() then return end
            end
            local w = osd.widget
            if not w:IsInViewport() then w:AddToViewport(10000) end   -- re-add after map changes
            osd.text:SetText(FText(message))
            w:SetRenderOpacity(1.0)
            w:SetVisibility(VIS_HIT_TEST_INVISIBLE)   -- visible, never takes mouse/keyboard input
            osd.gen = osd.gen + 1
            local gen, elapsed = osd.gen, 0
            -- LoopInGameThreadWithDelay is cancelled automatically when the mod reloads
            LoopInGameThreadWithDelay(OSD_STEP_MS, function()
                if gen ~= osd.gen or not valid(w) then return true end   -- a newer message took over
                elapsed = elapsed + OSD_STEP_MS
                if elapsed <= OSD_HOLD_MS then return false end
                local a = 1 - (elapsed - OSD_HOLD_MS) / OSD_FADE_MS
                if a <= 0 then w:SetVisibility(VIS_HIDDEN); return true end
                w:SetRenderOpacity(a)
                return false
            end)
        end)
        if not ok then log("on-screen text failed: " .. tostring(err)) end
    end)
end

local function bind(b, fn)
    if #b.mods > 0 then RegisterKeyBind(b.key, b.mods, fn) else RegisterKeyBind(b.key, fn) end
end

local used, summary = {}, {}
local function claim(b, what)
    if used[b.label] then log(b.label .. " is assigned twice (" .. used[b.label] .. " and " .. what .. "); keeping the first") return false end
    used[b.label] = what; return true
end

if KEYS.toggle and claim(KEYS.toggle, "toggle") then
    bind(KEYS.toggle, function()
        enabled = not enabled
        writeIni()
        log("EXP boost " .. (enabled and "ON" or "OFF") .. " (" .. label(percent) .. ", takes effect within ~2 s)")
        showOsd(enabled and ("EXP Boost: " .. label(percent)) or "EXP Boost: OFF")
    end)
    summary[#summary + 1] = KEYS.toggle.label .. " = on/off"
end

for _, pr in ipairs(KEYS.presets) do
    if claim(pr, label(pr.percent)) then
        bind(pr, function()
            percent, enabled = pr.percent, true
            writeIni()
            log("EXP multiplier set to " .. label(percent) .. " (takes effect within ~2 s)")
            showOsd("EXP Boost: " .. label(percent))
        end)
        summary[#summary + 1] = pr.label .. " = " .. label(pr.percent)
    end
end

log(string.format("loaded. EXP boost is %s at %s. Keys: %s", enabled and "ON" or "OFF", label(percent),
    #summary > 0 and table.concat(summary, ", ") or "none"))
