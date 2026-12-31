--!strict
-- Better Preview: shows the trunk outfit or item highlighted on the wheel in the wheel's middle.
-- better_preview.asi says what the wheel shows.
-- This file reads the game and draws the name; the plugin draws the figure. What is highlighted, what is shown and which pictures there are is decided in the modules (docs/modules.md).
local Highlight = require("better_preview_highlight")
local Figure = require("better_preview_figure")
local Pictures = require("better_preview_pictures")
local clothes = require("better_preview_clothes")
local more = require("better_preview_clothes_more")
local states = require("better_preview_states")
local names = require("better_preview_clothes_names")
local pictures = Pictures.new({ clothes, more, states, names })

type Item = { kit: string, variant: string?, shown: string }

local FOLDER = "better_preview/"
local NONE = "0x0000000000000000"
local READER = "VISE::_GET_OUTFIT_COLLECTION_ITEM"
-- Measured on a 3413 x 1440 screenshot: the wheel's middle, and the room between its top and bottom tiles (0.39).
local HEIGHT = 0.298 -- of the screen, for the part below. The figure is 9% smaller than before, to make room for the feet
local CENTRE = 0.488 -- of the screen's height, from the top
local TOP, BOTTOM = 80, 900 -- the part of the 614 x 922 picture that holds the mannequin
local MIDDLE = 307
-- The tiles of the Items page, clockwise from the top: their middles in screen heights, from the screen's middle (x) and
-- top (y), measured on screenshots. Masks, headgear, headwear, outfits, bags, gear, eyewear, smokes.
local TILES = {
    { 0, 0.2369 }, { 0.2136, 0.3379 }, { 0.2695, 0.4881 }, { 0.2136, 0.6378 },
    { 0, 0.7394 }, { -0.2136, 0.6378 }, { -0.2695, 0.4881 }, { -0.2136, 0.3379 },
}
local TILE_W, TILE_H = 0.1765, 0.1105
-- Our checkmark, Better Shopping's: the tile is covered, the game's own checkmark with it.
local CHECK_H, CHECK_GAP = 0.024, 0.005 -- its height, and the room between the name and it
-- check_<height>.png, from art/make_check.py: the nearest is drawn as it is, for VISE scales pictures without smoothing them.
local CHECKS = { 17, 22, 26, 29, 35, 38, 43, 52, 69 }
local BLANK = " "
local JASON, LUCIA = 0x072B3FF4, 0xD058819F
local ASK_AGAIN = 5 -- seconds
local PARACHUTE = 0x02874CE7 -- the item, and the label of its name
local FIRST_CARRIED, ITEM_OF = "0xB0D3D66927F932D5", "0x5EBD4F93250CD485" -- _GET_OBJECT_ITEM_HASH
local DETAILS = false -- true: vise.log tells what was highlighted, worn and drawn

local wheel: any = { open = false, who = 0, outfit = 0 } -- the plugin's last message
local read: any = { mode = "none", on_items = false, on_outfits = false, tile = 0, hide = {} } -- and what it means
local figure_key = "" -- of the figure the plugin shows, "" = none
local wait_s = 0 -- until the game is read again
local hidden: { [number]: string } = {} -- labels blanked while the wheel is open, with the game's words
local fonts: { [number]: number } = {} -- by size
local named: { [string]: number } = {} -- the name labels of pieces without a picture, from the plugin. 0 = has none
local asked: { [string]: number } = {} -- when
local clock = 0
local last_variant: { [string]: string } = {} -- how the player had each piece on last: a cap taken off is shown that way
local me = "l" -- whose clothes the player has on: l or j
local armor = "" -- the body armor highlighted last
local own_label, own = 0, {} :: { [string]: boolean } -- which kits of the highlighted name the player owns, asked once
local active = 0 -- the saved outfit the game says the player has on
local pack_on = false -- the player has on all of the highlighted pack
local check_s = 0
local helper = false -- better_preview.asi answered
local hello_s, hellos = 0, 0
local can_read, refusals = false, 0 -- whether VISE offers READER, and how often it did not
local last_failure = ""
local last_lines: { [string]: string } = {}

local function log(line: string)
    vise.log("better_preview: " .. line)
end

-- Only when it says something new about this
local function log_new(about: string, line: string)
    if DETAILS and last_lines[about] ~= line then
        last_lines[about] = line
        log(line)
    end
end

local function words_of(label: number): string?
    if label == 0 or hidden[label] ~= nil then
        return hidden[label]
    end
    local out = buffer.create(512)
    local n = vise.native.call("VISE::_GET_TEXT_LABEL", "u32,buf,i32->i32", label, out, 512)
    return if n > 0 then buffer.readstring(out, 0, n) else nil
end

-- Who is being played, from the game itself: their clothes may all be without a picture. Nil if it names neither.
local function played(): string?
    local ok, character = pcall(vise.native.call, "PLAYER::_GET_PLAYER_CHARACTER_HASH", "i32->u32", 0)
    return if not ok then nil elseif character == JASON then "j" elseif character == LUCIA then "l" else nil
end

local function who(): string
    return if wheel.who == 0 then me elseif wheel.who == JASON then "j" else "l"
end

-- A piece the player or an outfit has. Without a picture of its own, another colour of its name is shown.
local function item_of(kit: string, variant: string?): Item
    local label = named[kit]
    return { kit = kit, variant = variant, shown = pictures.shown(kit, if label ~= nil then words_of(label) else nil, who()) }
end

-- VISE offers READER only if it finds the game's code for it. Without it no clothes can be read: then the plugin is not greeted either, so
-- it leaves the wheel alone. Any other answer, such as one about the thread, does not mean that it is missing.
local function reader_there(): boolean
    if not can_read then
        local ok, err = pcall(vise.native.call, READER, "i32,i32->u64", -1, 0)
        can_read = ok or string.find(tostring(err), "not_found", 1, true) == nil
        refusals += if can_read then 0 else 1
        if refusals == 3 and not can_read then
            log(`no preview: VISE does not offer {READER}, which reads the clothes. The line "{READER} not offered" near the top of vise.log says why. Often another mod changed the same game code, or VISE needs an update.`)
        end
    end
    return can_read
end

-- Asks the plugin what the pieces without a picture are called. The answer comes as an event.
local function learn(items: { Item })
    if not helper then
        return
    end
    local new: { string } = {}
    for _, item in items do
        local kit = item.kit
        if pictures.of(kit) == nil and named[kit] == nil and clock - (asked[kit] or -ASK_AGAIN) >= ASK_AGAIN and #new < 200 then
            asked[kit] = clock
            table.insert(new, kit)
        end
    end
    if #new > 0 then
        local sent, err = pcall(vise.events.emit, "better_preview:ask", { kits = table.concat(new) })
        if not sent then
            log("asking for names failed: " .. tostring(err))
        end
    end
end

-- The game gives each piece as "0x<variant><kit>".
local function read_collection(c: any): { Item }
    local out: { Item } = {}
    for i = 0, 127 do
        local item = vise.native.call(READER, "i32,i32->u64", c, i)
        if item == NONE then
            break
        end
        table.insert(out, item_of(string.lower(string.sub(item, -8)), string.lower(string.sub(item, 3, 10))))
    end
    return out
end

-- A saved outfit. Its collection is the game's own, so it is not released.
local function read_stored(outfit: number): { Item }
    local c = vise.native.call("PERSCHAR::_GET_HANDLE_OF_PERSCHAR_OUTFIT", "u32,u32->i32", wheel.who, outfit)
    return if c ~= 0 and c ~= -1 then read_collection(c) else {}
end

-- What fill() puts into a collection of our own
local function read_own(fill: (c: any) -> boolean): { Item }
    local c = vise.native.call("MISC::_REQUEST_OUTFIT_COLLECTION", "->i32")
    local ok, result = pcall(function()
        return if fill(c) then read_collection(c) else {}
    end)
    vise.native.call("MISC::_RELEASE_OUTFIT_COLLECTION", "i32->", c)
    if not ok then
        error(result)
    end
    return result
end

-- What the player has on: their clothes, or their appearance (hair and the like).
local function read_me(copy: string): { Item }
    local ped = vise.native.call("PLAYER::PLAYER_PED_ID", "->h")
    if not vise.native.handle_valid(ped) then
        return {}
    end
    return read_own(function(c)
        vise.native.call(copy, "h,i32->b", ped, c)
        return true
    end)
end

-- An outfit pack: the game puts all of its pieces into a collection when the pack is added to it.
local function read_pack(kit: string): { Item }
    return read_own(function(c)
        return vise.native.call("MISC::_INSERT_OUTFIT_COLLECTION_ITEM", "i32,u64->b", c, "0x00000000" .. string.upper(kit))
    end)
end

local function owned(kit: string): boolean
    if own_label ~= wheel.name then
        own_label, own = wheel.name, {}
    end
    if own[kit] == nil then
        local ok, slot = pcall(vise.native.call, "VISE::_WARDROBE_SLOT_OF", "u64->u32", "0x00000000" .. string.upper(kit))
        own[kit] = ok and type(slot) == "number" and slot ~= 0
    end
    return own[kit]
end

-- Body armor is no clothing: the game keeps it as six numbers for parts of the body. Its colour is the one highlighted last.
local function read_armor(worn: { Item }): string?
    for _, item in worn do
        local picture = pictures.of(item.shown)
        if picture ~= nil and picture.slot == "armor" then
            armor = item.shown
            return nil -- it is among the clothes already
        end
    end
    local ok, total = pcall(function(): number
        local ped = vise.native.call("PLAYER::PLAYER_PED_ID", "->h")
        return if vise.native.handle_valid(ped) then vise.native.call("PED::_GET_PED_TOTAL_ARMOUR", "h->f32", ped) else 0
    end)
    log_new("armor", `armor {if ok then math.round(total) else "not readable: " .. tostring(total)}`)
    if not ok or total <= 0 then
        return nil
    end
    return if armor ~= "" then armor else pictures.named("body armor", "j")[1]
end

-- Nor is a parachute: it is a thing the player carries, and only while the wheel does not say "hidden" (seen in game on 2026-12-30).
-- The game has one item for all colours, so its first picture is shown.
local function read_parachute(): string?
    local ok, on_back = pcall(function(): boolean
        local ped = vise.native.call("PLAYER::PLAYER_PED_ID", "->h")
        local thing = if vise.native.handle_valid(ped) then vise.native.call(FIRST_CARRIED, "h->h", ped) else nil
        return thing ~= nil and vise.native.handle_valid(thing) and vise.native.call(ITEM_OF, "h->u32", thing) == PARACHUTE
    end)
    log_new("parachute", `parachute {if not ok then "not readable: " .. tostring(on_back) elseif on_back then "on the back" else "not on the back"}`)
    return if ok and on_back then pictures.labelled(PARACHUTE, who())[1] else nil
end

-- Saved outfits hold no hair, so the preview always gets the player's own. The style, and the colour put on it.
local function read_hair(): (string, string, string?)
    local names: { string } = {}
    local style, dye = "", ""
    local variant: string? = nil -- tied up or not
    for _, copy in { "MISC::_COPY_APPEARANCE_OF_PED_TO_OUTFIT_COLLECTION", "MISC::_COPY_PED_OUTFIT_TO_COLLECTION" } do
        local ok, items = pcall(read_me, copy)
        if not ok then
            table.insert(names, "failed: " .. tostring(items))
            continue
        end
        table.insert(names, "/")
        for _, item in items do
            table.insert(names, item.kit)
            if style == "" and pictures.is_hair(item.kit) then
                style, variant = item.kit, item.variant
            end
            if dye == "" and pictures.dye(item.kit) ~= nil then
                dye = item.kit
            end
        end
    end
    log_new("hair", `hair {if style ~= "" then `{style}/{variant or "-"}` else "not found"}, colour {if dye ~= "" then dye else "its own"}, in {table.concat(names, " ")}`)
    return style, dye, variant
end

-- For the log: how each piece is worn, and whether there is a picture of that
local function ways_of(items: { Item }): string
    local ways: { string } = {}
    for _, item in items do
        local picture = pictures.of(item.shown, item.variant)
        table.insert(ways, `{item.kit}/{item.variant or "-"}{if picture == nil then "?" elseif picture.parts[1].path == item.shown then "" else "*"}`)
    end
    return table.concat(ways, " ")
end

-- Reads the game and makes the figure for what is highlighted. No parts: nothing to show.
local function make_figure(): (any, string)
    local worn = read_me("MISC::_COPY_PED_OUTFIT_TO_COLLECTION")
    learn(worn)
    me = played() or Figure.whose(pictures, worn, me)
    local on: { [string]: boolean } = {}
    for _, item in worn do
        on[item.kit] = true
        last_variant[item.kit] = item.variant :: string
    end
    log_new("worn", "worn (* has a picture of its own for that): " .. ways_of(worn))
    local parachute = if #worn > 0 then read_parachute() else nil
    if parachute ~= nil then
        table.insert(worn, { kit = parachute, shown = parachute } :: any)
        on[parachute] = true
    end
    local facts: any = { who = who(), worn = worn, armor = read_armor(worn) }
    if facts.armor ~= nil then
        on[facts.armor] = true
    end
    local mode = read.mode
    if mode == "saved" or mode == "pack" then
        facts.outfit = if mode == "pack" then read_pack(read.pack) else read_stored(read.outfit)
        facts.pack = read.pack
        learn(facts.outfit)
        pack_on = mode == "pack" and #facts.outfit > 0
        for _, item in facts.outfit do
            pack_on = pack_on and on[item.kit] == true
        end
        log_new("holds", `{mode} {read.pack or string.format("%08X", read.outfit)} holds: {ways_of(facts.outfit)}`)
        if #facts.outfit == 0 and (read.pack == nil or pictures.of(read.pack) == nil) then
            return nil, mode -- better nothing than the outfit before
        end
    elseif mode == "item" then
        local found = Highlight.item(wheel, read, on, named, owned, pictures, who())
        log_new("tile", `tile {read.tile} "{read.name or "-"}": {if found ~= nil then `{found.kit} ({found.how}), {if found.on then "on" else "off"}` else "not known"}`)
        if found ~= nil then
            local shown = pictures.shown(found.kit, read.name, who())
            local picture = pictures.of(shown)
            local slots = read.slots
            if picture ~= nil and picture.slot == "armor" then
                armor = shown
            elseif picture ~= nil and picture.slot == "parachute" then -- it has the armor's tile, but goes over it
                slots = { parachute = true }
            end
            facts.item = { kit = found.kit, variant = last_variant[found.kit], shown = shown, on = found.on, slots = slots }
        end
    end
    facts.hair, facts.dye, facts.hair_variant = read_hair()
    return Figure.dress(pictures, facts), mode
end

local function log_figure(figure: any, mode: string)
    if not DETAILS then
        return
    end
    log(string.format("%s %08X, with a picture: %s", mode, if mode == "saved" then read.outfit else 0, table.concat(figure.with_picture, " ")))
    for i = 1, #figure.without, 20 do
        log("no picture: " .. table.concat(figure.without, " ", i, math.min(i + 19, #figure.without)))
    end
end

-- Has the plugin draw this figure, nil = nothing. True if it is not the one before.
local function show(figure: any?): boolean
    local key = if figure ~= nil then figure.key else ""
    if key == figure_key then
        return false
    end
    figure_key = key
    local parts: { string } = {}
    for _, p in if figure ~= nil then figure.parts else {} do
        local c = p.colour or { 1, 1, 1 }
        local cut = if p.cut ~= nil then " " .. table.concat(p.cut, " ") else ""
        table.insert(parts, string.format("%s %g %g %g %g %02X%02X%02X %g%s", p.path, p.x, p.y, p.w, p.h, math.round(c[1] * 255), math.round(c[2] * 255), math.round(c[3] * 255), p.alpha, cut))
    end
    local scale = HEIGHT / (BOTTOM - TOP)
    local place = string.format("%.7g %.7g %.7g", -MIDDLE * scale, CENTRE - (TOP + BOTTOM) / 2 * scale, scale)
    vise.events.emit("better_preview:figure", { parts = table.concat(parts, ";"), place = place })
    return true
end

-- Blanks one of the game's texts. The wheel's own name and "OUTFITS" stand where the preview goes.
local function hide(label: number)
    local words = words_of(label)
    if hidden[label] == nil and words ~= nil and vise.native.call("VISE::_SET_TEXT_LABEL", "u32,str->b", label, BLANK) then
        hidden[label] = words
    end
end

local function give_back()
    for label in hidden do
        vise.native.call("VISE::_CLEAR_TEXT_LABEL", "u32->b", label)
    end
    hidden = {}
end

vise.on_unload(function(reason)
    if reason ~= "shutdown" then
        pcall(show, nil)
        pcall(give_back)
    end
end)

vise.events.on("better_preview:wheel", function(now: any)
    if type(now) ~= "table" or not can_read then
        return
    end
    if not helper then
        helper = true
        log("the plugin answered")
    end
    if now.open ~= wheel.open then
        log_new("open", "wheel " .. (if now.open then "open" else "closed"))
        own_label = 0 -- the player may have bought something since
    end
    wheel = now
    wait_s = 0 -- anything it tells may change the picture
    local ok, err = pcall(function()
        read = Highlight.read(now, words_of, pictures, who())
        if now.open then
            log_new("wheel", string.format("page %d tile %d title %08X name %08X saved %08X#%d: %s \"%s\"", now.page, now.tile, now.title, now.name, now.saved, now.number, read.mode, read.title or "-"))
        end
        if read.pack ~= nil then
            log_new("pack", `pack "{read.name}": {read.pack}, found by its {read.pack_by}`)
        end
        for _, label in read.hide do -- the plugin has the game read both texts again, so the blanks show at once
            hide(label)
        end
        if #read.hide == 0 then
            give_back()
        end
    end)
    if not ok then
        read.title = nil
        log("the wheel's message failed: " .. tostring(err))
    end
end)

vise.events.on("better_preview:names", function(answer: any)
    if type(answer) ~= "table" or type(answer.names) ~= "string" then
        return
    end
    for kit, digits in string.gmatch(answer.names, "(%x+)=(%x+)") do
        local label = tonumber(digits, 16) or 0
        named[kit] = label
        local words = words_of(label)
        log_new("name", `no picture of {kit} "{words or "-"}", shown as {pictures.shown(kit, words, who())}`)
    end
    wait_s = 0
end)

vise.on_tick(function(dt: number)
    clock += dt
    if not vise.native.available() then
        return
    end
    hello_s -= dt
    if hello_s <= 0 and not reader_there() then
        hello_s = 5
        return
    end
    if not can_read then
        return
    end
    if not helper and hello_s <= 0 then
        hello_s = 5
        hellos += 1
        if hellos == 4 then
            log("plugins/better_preview.asi does not answer, so there is no preview. Is it there, and is the game build 1.0.2.1?")
        end
        local ok, base = pcall(vise.native.call, "VISE::_GAME_IMAGE_BASE", "->u64")
        if ok and type(base) == "string" then
            vise.events.emit("better_preview:hello", { base = base })
        end
    end
    if not (wheel.open and read.mode ~= "none") then
        show(nil)
        wait_s = 0
        return
    end
    check_s -= dt
    if check_s <= 0 and wheel.open and read.on_outfits then
        check_s = 0.2
        local ok, now = pcall(vise.native.call, "PERSCHAR::_GET_ACTIVE_PERSCHAR_OUTFIT_HASH", "u32,b->u32", if who() == "j" then JASON else LUCIA, false)
        now = if ok and type(now) == "number" then now else 0
        if now ~= active then
            active = now
            wait_s = 0 -- other clothes
        end
    end
    wait_s -= dt
    if wait_s > 0 then
        return
    end
    wait_s = if wheel.open and not read.on_outfits then 0.5 else 3
    local ok, figure, mode = pcall(make_figure)
    if not ok and last_failure ~= tostring(figure) then -- not again at every try
        last_failure = tostring(figure)
        log("reading the clothes failed: " .. last_failure)
    end
    if not ok or figure == nil then
        show(nil)
        return
    end
    if show(figure) then
        log_figure(figure, mode)
    end
end)

local function font_of(size: number): number?
    if fonts[size] == nil then
        fonts[size] = vise.ui.load_font(FOLDER .. "BarlowSemiCondensed-Medium.ttf", math.clamp(size, 6, 128)) or 0
    end
    return fonts[size]
end

-- The name in the highlighted tile: over the outfit tile's hanger, or above another tile's own picture.
local function draw_name(name: string, sw: number, sh: number)
    local middle = TILES[read.tile + 1]
    if middle == nil then
        return
    end
    local w, h = TILE_W * sh, TILE_H * sh
    local x, y = sw / 2 + middle[1] * sh - w / 2, middle[2] * sh - h / 2
    local on = read.on_outfits and Highlight.is_on(read, active, pack_on)
    if read.on_outfits then
        vise.ui.draw_rect(x, y, w, h, 0.16, 0.16, 0.20, 1)
        log_new("check", string.format("checkmark %s: %s %08X, active %08X", if on then "on" else "off", read.mode, read.outfit, active))
    end
    local font = font_of(math.floor(sh * (if read.on_outfits then 0.021 else 0.013)))
    -- Words go on as many lines as the tile's width asks for.
    local lines: { string } = {}
    local room = w * 0.94
    for word in string.gmatch(string.upper(name), "%S+") do
        local longer = if #lines > 0 then lines[#lines] .. " " .. word else word
        if #lines > 0 and vise.ui.measure_text(longer, font) <= room then
            lines[#lines] = longer
        else
            table.insert(lines, word)
        end
    end
    local _, line_h = vise.ui.measure_text("A", font)
    -- The checkmark stands under the name, and the two together in the middle
    local check = CHECKS[1]
    for _, high in CHECKS do
        if math.abs(high - CHECK_H * sh) < math.abs(check - CHECK_H * sh) then
            check = high
        end
    end
    local below = if on then CHECK_GAP * sh + check else 0
    local at = if read.on_outfits then y + (h - below - line_h * #lines) / 2 else y + h * 0.02
    for _, line in lines do
        local tw = vise.ui.measure_text(line, font)
        vise.ui.draw_text(x + (w - tw) / 2 + 1, at + 1, line, 0, 0, 0, 0.8, font)
        vise.ui.draw_text(x + (w - tw) / 2, at, line, 1, 1, 1, 1, font)
        at += line_h
    end
    if on then
        local wide = math.round(check * 90 / 76)
        vise.ui.draw_image(FOLDER .. "check_" .. check .. ".png", math.round(x + (w - wide) / 2), math.round(at + CHECK_GAP * sh), wide, check, 1, 1, 1, 1)
    end
end

vise.ui.on_hud(function()
    local sw, sh = vise.ui.viewport_size()
    if sh <= 0 then
        return
    end
    if read.title ~= nil and wheel.open and read.on_items then
        draw_name(read.title, sw, sh)
    end
end)

log("loaded")
