--!strict
-- What the wheel has highlighted, from the plugin's "better_preview:wheel" event. Described in docs/modules.md.
local Highlight = {}

local OUTFITS = 0x00E1C0A1 -- the wheel's title while the outfit tile is highlighted
-- "Unsaved Outfit" and "Current Outfit" are what the player has on. The game looks up neither, so event.outfit is the one before.
local WORN: { [number]: boolean } = { [0xCAF69450] = true, [0x71CA3DD5] = true }

type Slots = { [string]: boolean }
-- What each single tile is about: a highlighted piece takes the place of the worn ones there.
local HEADWEAR: Slots = { hat = true, headband = true, headphones = true }
local SLOTS: { [number]: Slots } = { [0] = { mask = true }, [1] = HEADWEAR, [2] = HEADWEAR, [5] = { armor = true, parachute = true }, [6] = { glasses = true } }

type Read = {
    mode: string, -- "none", "saved", "worn", "pack" or "item"
    on_items: boolean,
    on_outfits: boolean,
    tile: number,
    outfit: number,
    pack: string?,
    pack_by: string?, -- "id", "label" or "name"
    slots: Slots?,
    title: string?,
    name: string?,
    hide: { number },
}
type Found = { kit: string, on: boolean, how: string }

-- words_of(label) must give the game's own words for a label the script has blanked too.
function Highlight.read(event: any, words_of: (number) -> string?, p: any, who: string): Read
    -- Page -1: the plugin cannot read the wheel. Then nothing shows, for it would stand on every page, over the game's names.
    local on_items = event.open == true and event.page == 1
    local on_outfits = on_items and event.title == OUTFITS
    local read: Read = {
        mode = "none",
        on_items = on_items,
        on_outfits = on_outfits,
        tile = event.tile,
        outfit = event.outfit,
        hide = {},
    }
    if not on_items then
        return read
    end
    local function words(label: number): string?
        return if label ~= 0 then words_of(label) else nil
    end
    if words(event.title) ~= nil then
        table.insert(read.hide, event.title)
    end
    local label = words(event.name)
    if label ~= nil then
        table.insert(read.hide, event.name)
    end
    -- A numbered name is no label: the name label is still that of the outfit before. The second one of a name has number 1.
    if event.text then
        local saved = words(event.saved)
        read.title = if saved == nil or saved == "" then "Saved outfit" else `{saved} {event.number + 1}`
    else
        read.title = label
        -- A name typed in More Saved Outfits and Rename. It is no name of a pack, so read.name stays nil.
        if label == nil and on_outfits and event.typed ~= nil then
            read.title = if event.typed ~= "" then event.typed else "Saved outfit"
        end
    end
    if not (on_outfits and event.text) then
        read.name = label
    end
    if not on_outfits then
        local slots = SLOTS[event.tile]
        read.mode = if slots ~= nil then "item" else "worn"
        read.slots = if slots ~= nil then table.clone(slots) else nil
        return read
    end
    -- A pack is not looked up either: the items of that name tell, or the label of the name, in every language. Else the English name.
    if not event.text and WORN[event.name] then
        read.mode = "worn"
        return read
    end
    if read.name ~= nil then
        read.pack = if event.same ~= nil and event.same ~= "" then p.pack_of(string.split(event.same, " "), who) else nil
        read.pack_by = "id"
        if read.pack == nil then
            read.pack, read.pack_by = p.pack_labelled(event.name, who), "label"
        end
        if read.pack == nil then
            read.pack, read.pack_by = p.pack(read.name, who), "name"
        end
    end
    read.mode = if read.pack ~= nil then "pack" elseif event.outfit ~= 0 then "saved" else "none"
    return read
end

-- event.item is the very one highlighted. If the plugin could not find it there is only its name, which all colours share: then the
-- player's own one is taken.
function Highlight.item(event: any, read: Read, worn: { [string]: boolean }, named: { [string]: number }, owned: (string) -> boolean, p: any, who: string): Found?
    if read.name == nil then
        return nil
    end
    if event.item ~= nil and event.item ~= 0 then
        local kit = string.format("%08x", event.item)
        return { kit = kit, on = worn[kit] == true, how = "the one highlighted" }
    end
    local pictured: { string } = p.named(read.name, who)
    if #pictured == 0 then
        pictured = p.labelled(event.name, who)
    end
    local all = if event.same ~= nil and event.same ~= "" then string.split(event.same, " ") else pictured
    local on: string? = nil
    for kit, is_on in worn do
        if is_on and (table.find(all, kit) or named[kit] == event.name) and (on == nil or kit < on) then
            on = kit
        end
    end
    -- A second owned one matters only if one is worn: then the worn one is meant.
    local own: { string } = {}
    for _, kit in all do
        if #own < (if on ~= nil then 2 else 1) and owned(kit) then
            table.insert(own, kit)
        end
    end
    local kit: string?, how: string
    if on ~= nil and #own ~= 1 then
        kit, how = on, if #own == 0 then "worn, none owned" else "worn, several owned"
    elseif #own > 0 then
        kit, how = own[1], if on ~= nil then "the only one owned" else `first owned of {#all}`
    else
        kit, how = pictured[1], `none owned, first of {#pictured}`
    end
    return if kit ~= nil then { kit = kit, on = worn[kit] == true, how = how } else nil
end

-- Whether the highlighted outfit is the one the player has on. active: the saved outfit the game says is on; pack_on: all of the pack is.
function Highlight.is_on(read: Read, active: number, pack_on: boolean): boolean
    if read.mode == "saved" then
        return read.outfit ~= 0 and read.outfit == active
    end
    return read.on_outfits and (read.mode == "worn" or (read.mode == "pack" and pack_on))
end

return Highlight
