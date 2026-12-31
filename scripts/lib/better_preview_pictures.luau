--!strict
-- What the mod can draw for a kit. The only module that knows the generated lists (art/make_index.py): their format, key prefixes and layers.
-- Lines are read when asked for, so everything returned is the caller's own to change.
type Colour = { number } -- red, green, blue, from 0 to 1
type Part = { path: string, layer: number, x: number, y: number, w: number, h: number, colour: Colour?, hair: boolean }
type Picture = { kit: string, who: string, slot: string, parts: { Part }, heel: string, top: boolean, bottom: boolean, hides_hair: boolean, hood: boolean }

local BACKWARDS = "1465a09b" -- the variant of a cap worn backwards
local SLOTS: { [number]: string } = {
    [55] = "armor", [56] = "parachute", [72] = "mask", [75] = "hair", [78] = "mask", [80] = "glasses", [88] = "headband", [90] = "hat", [95] = "headphones", [99] = "pack",
}
local HIDES_HAIR: { [number]: boolean } = { [78] = true, [90] = true } -- a mask over the whole head, a hat
local ON_HEAD: { [string]: boolean } = { hat = true, headband = true, headphones = true, mask = true, glasses = true }
-- Lucia = Jason * size + offset, for lists without these lines
local HEAD, BODY = "0.959 21 33", "0.945 0.957 21.9 45.9"

local function colour_of(hex: string): Colour
    local n = tonumber(hex, 16) or 0
    return { bit32.extract(n, 16, 8) / 255, bit32.extract(n, 8, 8) / 255, bit32.band(n, 255) / 255 }
end

local function numbers(line: string): { number }
    local out: { number } = {}
    for _, word in string.split(line, " ") do
        table.insert(out, tonumber(word) or 0)
    end
    return out
end

local Pictures = {}

function Pictures.new(lists: { { [string]: string } })
    local list: { [string]: string } = {}
    for _, one in lists do
        for key, line in one do
            list[key] = line
        end
    end
    local head, body = numbers(list["fit:head"] or HEAD), numbers(list["fit:body"] or BODY)
    local p = {}

    -- One line: the part, whose it is and the heel it needs
    local function read(key: string): (Part?, string, string)
        local line = list[key]
        if line == nil then
            return nil, "", ""
        end
        local who, layer, x, y, w, h, own, heel = table.unpack(string.split(line, " "))
        local z = tonumber(layer) or 0
        return {
            path = key,
            layer = z,
            x = tonumber(x) or 0,
            y = tonumber(y) or 0,
            w = tonumber(w) or 0,
            h = tonumber(h) or 0,
            colour = if own ~= nil and own ~= "-" then colour_of(own) else nil,
            hair = SLOTS[z] == "hair",
        },
            who,
            heel or ""
    end

    -- The slot and the rest follow the layer of the first part
    local function picture(kit: string, who: string, heel: string, parts: { Part }): Picture
        local z = parts[1].layer
        return {
            kit = kit,
            who = who,
            slot = SLOTS[z] or "clothes",
            parts = parts,
            heel = heel,
            top = z == 25 or z == 28 or z == 29 or z == 35 or (z >= 40 and z <= 50), -- 28 and 29: tucked in
            bottom = z == 30 or z == 35,
            hides_hair = HIDES_HAIR[z] == true,
            hood = false,
        }
    end

    local function single(kit: string, key: string): Picture?
        local part, who, heel = read(key)
        return if part ~= nil then picture(kit, who, heel, { part }) else nil
    end

    -- One white cap for all: its brim is behind the head, and hair shows in the opening over the strap
    local function general_cap(kit: string): Picture?
        local colours = list["back:" .. kit]
        local cap, who = read("cap_b")
        if colours == nil or cap == nil then
            return nil
        end
        local crown, rim = table.unpack(string.split(colours, " "))
        cap.colour = colour_of(crown)
        local parts = { cap }
        local gap, brim = read("cap_b_gap"), read("cap_b_brim")
        if gap ~= nil then
            gap.hair = true
            table.insert(parts, gap)
        end
        if brim ~= nil then
            brim.colour = colour_of(rim)
            table.insert(parts, brim)
        end
        return picture(kit, who, "", parts)
    end

    -- Worn another way than in its first picture: tucked, open, a cap backwards ... Nothing if that is not known or is the first picture.
    local function worn_so(kit: string, variant: string): Picture?
        local key = kit .. "_" .. variant
        local found = single(kit, key)
        if found == nil then
            return nil
        end
        local hood, gap, brim = read(key .. "_u"), read(key .. "_g"), read(key .. "_r")
        if hood ~= nil then
            found.hood = true
            table.insert(found.parts, hood)
        end
        if gap ~= nil then -- hair in the opening of a cap
            gap.hair = true
            table.insert(found.parts, gap)
        end
        if brim ~= nil then
            table.insert(found.parts, brim)
        end
        return found
    end

    function p.of(kit: string, variant: string?): Picture?
        if string.find(kit, "[_:]") then -- mannequins, parts and name lists are no kits
            return nil
        end
        kit = list["same:" .. kit] or kit -- the game has some pieces under two ids
        local so = if variant ~= nil then worn_so(kit, variant) else nil
        if so == nil and variant == BACKWARDS then
            so = general_cap(kit)
        end
        local made = list["tuck:" .. kit] -- can be tucked in, and the picture of that is made: for every state but the one of the first picture
        if so == nil and made ~= nil and variant ~= nil then
            local now, tucked = table.unpack(string.split(made, " "))
            so = if variant ~= now then worn_so(kit, tucked) else nil
        end
        return so or single(kit, kit)
    end

    local inside: { [string]: boolean }, open: { [string]: boolean }, shortens: { [string]: boolean } = {}, {}, {}
    for key, set in { ["legs:in"] = inside, ["legs:open"] = open, ["boots:short"] = shortens } do
        for _, kit in if list[key] ~= nil then string.split(list[key], " ") else {} do
            set[kit] = true
        end
    end

    -- Tall boots: the column between the legs, and the row below the rim on the left and on the right. Nothing if they are not tall.
    function p.rim(kit: string): { number }?
        local line = list["rim:" .. (list["same:" .. kit] or kit)]
        return if line ~= nil then numbers(line) else nil
    end

    -- Whether these trousers go into tall boots. All others hang over them.
    function p.goes_in(kit: string): boolean
        return inside[list["same:" .. kit] or kit] == true
    end

    -- Skirts and split legs: boots show in them.
    function p.is_open(kit: string): boolean
        return open[list["same:" .. kit] or kit] == true
    end

    -- These trousers as the game shortens them over rubber boots. Nothing if it does not.
    function p.shortened(kit: string, boots: string): Picture?
        return if shortens[list["same:" .. boots] or boots] then worn_so(list["same:" .. kit] or kit, "0039274d") else nil
    end

    function p.is_hair(kit: string): boolean
        local found = p.of(kit)
        return found ~= nil and found.slot == "hair"
    end

    function p.hair(style: string, under_hat: boolean?, variant: string?): Picture?
        if not p.is_hair(style) then
            return nil
        end
        local key = if variant ~= nil and list[style .. "_" .. variant] ~= nil then style .. "_" .. variant else style -- tied up
        local found = single(style, if under_hat then key .. "_h" else key)
        local band = if found ~= nil and not under_hat then read(style .. "_w") else nil -- in its own colours, over the hair
        if found ~= nil and band ~= nil then
            table.insert(found.parts, band)
        end
        return found
    end

    function p.dye(kit: string): Colour?
        local hex = list["dye:" .. kit]
        return if hex ~= nil then colour_of(hex) else nil
    end

    function p.hair_colour(style: string, dye: string?): Colour?
        local own = p.hair(style)
        if own == nil then
            return nil
        end
        return (if dye ~= nil then p.dye(dye) else nil) or own.parts[1].colour
    end

    function p.doll(who: string, heel: string?): Part
        local flat = if who == "j" then "doll_jason" else "doll_lucia" -- only Lucia has one for each heel
        local part = if who ~= "j" and heel ~= nil and heel ~= "" then read(flat .. "_" .. heel) else nil
        return part or assert(read(flat), "no mannequin in the list")
    end

    -- The kits of a name, those with a picture first
    local function listed(key: string): { string }
        local with: { string }, without: { string } = {}, {}
        local line = list[key]
        for _, kit in if line ~= nil then string.split(line, " ") else {} do
            table.insert(if list[kit] ~= nil then with else without, kit)
        end
        return table.move(without, 1, #without, #with + 1, with)
    end

    function p.named(words: string, who: string): { string }
        local name = ":" .. string.lower(words)
        local own = listed("as:" .. who .. name)
        return if #own > 0 then own else listed("as:" .. (if who == "j" then "l" else "j") .. name)
    end

    local packs: { [string]: { [string]: boolean } } = { l = {}, j = {} } -- whose, kit
    for key, line in list do
        local who = string.match(key, "^pack:([lj]):")
        for _, kit in if who ~= nil then string.split(line, " ") else {} do
            packs[who :: string][kit] = true
        end
    end

    -- What a pack is made of, each with a picture. Nothing if that is not known.
    function p.holds(pack: string): { string }?
        local line = list["holds:" .. pack]
        return if line ~= nil then string.split(line, " ") else nil
    end

    -- The first of these kits that is a pack of this character
    function p.pack_of(kits: { string }, who: string): string?
        for _, kit in kits do
            if packs[who][kit] then
                return kit
            end
        end
        return nil
    end

    -- Not the other character's: a saved outfit can have the name of a pack of theirs
    function p.pack(words: string, who: string): string?
        return listed("pack:" .. who .. ":" .. string.lower(words))[1]
    end

    -- The same by the text label of its name, which every language shares
    function p.pack_labelled(label: number, who: string): string?
        return listed(string.format("label:%s:%08x", who, label))[1]
    end

    -- Kits of a single tile by the text label of its name, in every language
    function p.labelled(label: number, who: string): { string }
        return listed(string.format("tile:%s:%08x", who, label))
    end

    function p.shown(kit: string, words: string?, who: string): string
        if words == nil or p.of(kit) ~= nil then
            return kit
        end
        local other = p.named(words, who)[1]
        return if other ~= nil and p.of(other) ~= nil then other else kit
    end

    function p.fitted(from: Picture, who: string): Picture
        if from.slot == "parachute" and from.who ~= who then -- drawn for each of them
            return single(from.kit, if who == "j" then from.kit .. "_j" else from.kit) or from
        end
        local to = table.clone(from)
        to.parts = {}
        -- new = old * size + offset
        local sx, sy, dx, dy = 1, 1, 0, 0
        if from.who ~= who then
            if ON_HEAD[from.slot] then
                local size = if who == "l" then head[1] else 1 / head[1]
                sx, sy = size, size
                dx, dy = if who == "l" then head[2] else -head[2] * size, if who == "l" then head[3] else -head[3] * size
                to.who = who
            elseif from.slot == "armor" and who == "l" then -- Lucia has no pictures of armor
                sx, sy, dx, dy = body[1], body[2], body[3], body[4]
                to.who = who
            end
        end
        for _, old in from.parts do
            local part = table.clone(old)
            part.colour = if old.colour ~= nil then table.clone(old.colour) else nil
            part.x, part.y, part.w, part.h = old.x * sx + dx, old.y * sy + dy, old.w * sx, old.h * sy
            table.insert(to.parts, part)
        end
        return to
    end

    return p
end

return Pictures
