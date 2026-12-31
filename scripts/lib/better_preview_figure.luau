--!strict
-- Better Preview: what is shown on the mannequin, from what the player has on and what the wheel has highlighted.
-- `p` is what better_preview_pictures returns. The words and the interface: CONTEXT.md and docs/modules.md.
type Colour = { number }
type Part = { path: string, layer: number, x: number, y: number, w: number, h: number, colour: Colour?, hair: boolean?, alpha: number?, cut: { number }? }
type Picture = { kit: string, who: string, slot: string, parts: { Part }, heel: string, top: boolean, bottom: boolean, hides_hair: boolean, hood: boolean }
type Pictures = {
    of: (kit: string, variant: string?) -> Picture?,
    hair: (style: string, under_hat: boolean, variant: string?) -> Picture?,
    is_hair: (kit: string) -> boolean,
    hair_colour: (style: string, dye: string) -> Colour?,
    doll: (who: string, heel: string) -> Part,
    holds: (pack: string) -> { string }?,
    fitted: (picture: Picture, who: string) -> Picture,
    rim: (kit: string) -> { number }?,
    goes_in: (kit: string) -> boolean,
    is_open: (kit: string) -> boolean,
    shortened: (kit: string, boots: string) -> Picture?,
}
type Item = { kit: string, variant: string?, shown: string }
type Highlighted = { kit: string, variant: string?, shown: string, on: boolean, slots: { [string]: boolean } }
type Facts = {
    who: string,
    worn: { Item },
    armor: string?,
    outfit: { Item }?,
    pack: string?,
    item: Highlighted?,
    hair: string,
    hair_variant: string?,
    dye: string,
}
type Result = { parts: { Part }, whose: string, key: string, with_picture: { string }, without: { string } }

local NOT_ON = 0.45 -- how solid a highlighted item is that the player does not wear
-- What the player keeps on with every outfit. An outfit with something of a group drops all that is worn of it.
local GROUP: { [string]: string } = { hat = "hat", headband = "hat", headphones = "hat", mask = "mask", glasses = "glasses", armor = "armor", parachute = "parachute" }

local Figure = {}

local function picture_of(p: Pictures, item: Item): Picture?
    return p.of(item.shown, item.variant)
end

local function slot_of(p: Pictures, item: Item): string?
    local picture = picture_of(p, item)
    return if picture ~= nil then picture.slot else nil
end

-- Whose clothes these are. Both wear each other's hats and the like, so those do not tell.
function Figure.whose(p: Pictures, items: { Item }, who: string): string
    local lead = 0 -- over 0: more of Jason's
    for _, item in items do
        local picture = picture_of(p, item)
        if picture ~= nil and picture.slot == "clothes" then
            lead += if picture.who == "j" then 1 else -1
        end
    end
    return if lead > 0 then "j" elseif lead < 0 then "l" else who
end

-- Whether the pieces are enough to show an outfit: something for the body and for the legs.
local function complete(p: Pictures, items: { Item }): boolean
    local top, bottom = false, false
    for _, item in items do
        local picture = picture_of(p, item)
        if picture ~= nil then
            top, bottom = top or picture.top, bottom or picture.bottom
        end
    end
    return top and bottom
end

-- The game can list the pack itself among its pieces
local function without_packs(p: Pictures, items: { Item }): { Item }
    local out: { Item } = {}
    for _, item in items do
        if slot_of(p, item) ~= "pack" then
            table.insert(out, item)
        end
    end
    return out
end

-- What the player has on, body armor too: the game does not keep that with the clothes.
local function all_worn(p: Pictures, facts: Facts): { Item }
    local worn = table.clone(facts.worn)
    local armor = facts.armor
    if armor ~= nil then
        for _, item in worn do
            if slot_of(p, item) == "armor" then
                return worn
            end
        end
        table.insert(worn, { kit = armor, shown = armor })
    end
    return worn
end

-- The items to show, and the one of them that is faint.
local function choose(p: Pictures, facts: Facts): ({ Item }, Item?)
    local worn, outfit, pack, item = all_worn(p, facts), facts.outfit, facts.pack, facts.item
    if pack ~= nil then
        local listed = p.holds(pack)
        outfit = without_packs(p, outfit or {})
        if listed ~= nil then -- the game can give the other character's pieces, but it knows how each is worn
            local how: { [string]: string? } = {}
            for _, item in outfit do
                how[item.kit] = item.variant
            end
            outfit = {}
            for _, kit in listed do
                table.insert(outfit, { kit = kit, variant = how[kit], shown = kit })
            end
        elseif p.of(pack) ~= nil and not complete(p, outfit or {}) then
            return { { kit = pack, shown = pack } }, nil
        end
    end
    if outfit ~= nil then
        local list = table.clone(outfit)
        if #outfit == 0 then
            return list, nil -- not readable: better nothing than a hat alone
        end
        local taken: { [string]: boolean } = {}
        for _, piece in outfit do
            local group = GROUP[slot_of(p, piece) or ""]
            if group ~= nil then
                taken[group] = true
            end
        end
        for _, piece in worn do
            local group = GROUP[slot_of(p, piece) or ""]
            if group ~= nil and not taken[group] then
                table.insert(list, piece)
            end
        end
        return list, nil
    end
    if item == nil or item.on or p.of(item.shown, item.variant) == nil then
        return worn, nil
    end
    local faint: Item = { kit = item.kit, variant = item.variant, shown = item.shown }
    local list = { faint }
    for _, piece in worn do
        if not item.slots[slot_of(p, piece) or ""] then
            table.insert(list, piece)
        end
    end
    return list, faint
end

local OVER_LEGS, UNDER_LEGS = 32, 20 -- layers of boots; trousers are 30
local HEM = 25 -- one leg of trousers can end this much higher than the other

-- Tall boots and trousers, as in the game: tight ones go into the boots, the rest hangs over them, and rubber boots shorten some.
local function legs(p: Pictures, items: { Item }): (string?, { number }?, boolean, boolean, number?)
    local boots: string?, rim: { number }? = nil, nil
    for _, item in items do
        local found = p.rim(item.shown)
        if found ~= nil then
            boots, rim = item.shown, found
        end
    end
    local over, into = false, false
    local hem: number? = nil -- where trousers over the boots end
    for _, item in if boots ~= nil then items else {} do
        local picture = picture_of(p, item)
        if picture ~= nil and p.goes_in(item.shown) then
            into = true
        elseif picture ~= nil and picture.bottom and not picture.top then
            over = true
            local whole = p.is_open(item.shown) or p.shortened(item.shown, boots :: string) ~= nil -- the rim shows beside a shortened leg
            hem = if whole then nil else picture.parts[1].y + picture.parts[1].h - HEM
        end
    end
    return boots, rim, over, into, hem
end

function Figure.dress(p: Pictures, facts: Facts): Result
    local items, faint = choose(p, facts)
    if items[1] ~= nil and slot_of(p, items[1]) == "pack" then
        items = { items[1] } -- a whole person already
    end
    local whose = Figure.whose(p, items, facts.who)
    local hair_colour = if facts.hair ~= "" then p.hair_colour(facts.hair, facts.dye) else nil
    local parts: { Part } = {}
    local with_picture: { string }, without: { string } = {}, {}
    local said = { whose } -- for the key

    local boots, rim, over, into, hem = legs(p, items)

    local function add(part: Part, alpha: number)
        if part.hair and hair_colour == nil then
            return -- a bald head shows as it is
        end
        local copy = table.clone(part)
        copy.alpha = alpha
        if part.hair then
            copy.colour = hair_colour
        end
        table.insert(parts, copy)
    end

    local heel, covered, hood, alone = "", false, false, false
    for _, item in items do
        table.insert(said, `{item.kit}/{item.shown}/{item.variant or ""}`)
        if p.is_hair(item.shown) then
            continue -- the player's own is added below
        end
        local picture = picture_of(p, item)
        if picture == nil or (picture.slot == "pack" and #items > 1) then
            table.insert(without, item.kit)
            continue
        end
        table.insert(with_picture, item.kit)
        alone = picture.slot == "pack"
        covered = covered or picture.hides_hair
        hood = hood or picture.hood
        heel = if picture.heel ~= "" then picture.heel else heel
        if boots ~= nil and not p.goes_in(item.shown) then
            picture = p.shortened(item.shown, boots) or picture
        end
        for _, part in p.fitted(picture, whose).parts do
            if item.shown == boots and (over or into) then
                part.layer = if over then UNDER_LEGS else OVER_LEGS
                part.cut = if hem ~= nil then { 0, -hem, -hem } else nil -- no shaft beside the leg
            elseif p.goes_in(item.shown) then
                part.cut = rim
            end
            add(part, if item == faint then NOT_ON else 1)
        end
    end
    if #items > 0 and not alone then -- also if no piece has a picture: the mannequin alone, not the outfit before
        add(p.doll(whose, if whose == "l" then heel else ""), 1) -- only Lucia has a mannequin for heels
        local hair = if facts.hair ~= "" and not hood then p.hair(facts.hair, covered, facts.hair_variant) else nil -- a hood covers it
        if hair ~= nil then
            for _, part in hair.parts do
                add(part, 1)
            end
        end
    end

    local order: { [Part]: number } = {} -- table.sort alone may swap parts of one layer
    for i, part in parts do
        order[part] = i
    end
    table.sort(parts, function(a, b)
        return if a.layer ~= b.layer then a.layer < b.layer else order[a] < order[b]
    end)
    for _, part in parts do
        table.insert(said, table.concat({ part.path, part.layer, part.x, part.y, part.w, part.h, part.alpha or 1, table.concat(part.colour or {}, ","), table.concat(part.cut or {}, ",") }, " "))
    end
    return { parts = parts, whose = whose, key = table.concat(said, "|"), with_picture = with_picture, without = without }
end

return Figure
