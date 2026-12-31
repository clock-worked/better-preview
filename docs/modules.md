# The script's modules

Pure Luau modules in `scripts/lib/`, no `vise` in them and no `require` of each other: `scripts/better_preview.luau` loads them, reads the game and draws.
They return a plain table. No `export type` (the tests bundle them into functions). All state is passed in and nothing passed in is changed.
A kit is 8 lower case hex digits; `who` is "l" or "j"; colours are {r, g, b} from 0 to 1.

## better_preview_pictures

`Pictures.new({ list, ... })` joins the generated lists (format: `art/make_index.py`) and returns `p`. Nobody else knows the format, key prefixes or layer numbers.

    Part    = { path (file name without folder or .png), layer, x, y, w, h, colour?, hair: boolean }   -- hair: takes the hair's colour, left out on a bald head
    Picture = { kit, who, slot, parts, heel ("" | "mid" | "high"), top, bottom, hides_hair, hood: booleans }
    slot    = "hat" | "headband" | "headphones" | "mask" | "glasses" | "armor" | "parachute" | "hair" | "pack" | "clothes"

- `p.of(kit, variant?)`: Picture or nil. A second id of a piece (`same:<kit>`) gives the other one's. Worn another way: `<kit>_<variant>` if listed, with its hood (`_u`, over everything; `hood` is true), the hair in a cap's opening (`_g`) and a cap's brim behind the head (`_r`). Else, for a cap backwards, the general cap in the colours of `back:<kit>`. Else the first picture.
- `p.hair(style, under_hat, variant?)`: Picture or nil (nil under a hat if nothing of it shows). A headband that belongs to the style (`<kit>_w`) is its second part, in its own colours; not under a hat. `p.is_hair(kit)`. `p.dye(kit)`: colour or nil.
- `p.hair_colour(style, dye)`: colour or nil (nil: no such style, or bald).
- `p.doll(who, heel)`: Part.
- `p.named(words, who)`: kits of hats, glasses, masks and armor of that name, with a picture first; the other character's if `who` has none.
- `p.holds(pack)`: the kits a pack is made of, all with a picture, or nil. `tuck:<kit>` in the list: a tucked picture was made of the first one; `p.of` gives it for every state it has no picture of but the first one's.
- `p.pack_of(kits, who)`: the first of these kits that is a pack of this character, or nil. `p.pack_labelled(label, who)`: the same by the text label of its name (`label:<who>:<label>`), in every language. `p.pack(words, who)`: by its English name.
- `p.shown(kit, words?, who)`: the kit itself if it has a picture, else the first with a picture of that name, else the kit.
- `p.rim(kit)`, `p.goes_in(kit)`, `p.is_open(kit)`, `p.shortened(kit, boots)`: tall boots and trousers, made by `art/make_legs.py`. `Figure.dress` puts the boots over or under the trousers and gives the part a `cut` {split, left, right}: hidden from that row on, or if below 0 shown only from there on. It goes to the plugin as three more numbers after `<alpha>`.
- `p.labelled(label, who)`: the same by the text label of the tile's name, for parachutes: `["tile:l:02874ce7"]`.
- A parachute has a picture for each character: `<kit>`, and `<kit>_j`, which `p.fitted` takes for Jason.
- `p.fitted(picture, who)`: a copy on that character's head (or body, for armor). Numbers from `["fit:head"]="0.959 21 33"` (size, right, down: Lucia = Jason * size + offset)
  and `["fit:body"]="0.945 0.957 21.9 45.9"` (width, height, right, down). Clothes, hair and packs stay as they are.

## better_preview_figure

`Figure.dress(p, facts)` returns the figure. Everything about what is shown is decided here.

    Item  = { kit, variant, shown }        -- shown: p.shown(...) of it
    facts = {
        who,                               -- used if the clothes do not tell
        worn = { Item }, armor = kit?,     -- armor: the one that is on, nil = none
        outfit = { Item }?,                -- a saved outfit or a pack's pieces; nil = show what is worn
        pack = kit?,                       -- shown by itself if the outfit's pieces do not cover top and bottom and it has a picture
        item = { kit, variant, shown, on, slots = { [slot] = true } }?,   -- a highlighted single item
        hair, dye,                         -- kits, "" = none
    }
    Figure = { parts = { Part with colour and alpha }, whose, key, with_picture = { kit }, without = { kit } }

- `parts` in drawing order (stable: by layer, then as given). No items at all: `parts` is empty. Items without any picture: the mannequin alone.
- `key` differs whenever anything drawn differs, the variant too.
- With an outfit, worn hats, headbands, headphones, masks, glasses and armor are added, unless the outfit has something of that **group**: {hat, headband, headphones}, {mask}, {glasses}, {armor}, {parachute}.
- An item that is not on is 0.45 solid and replaces the worn pieces of its `slots`. One that is on: what is worn, all solid.
- `whose`: the majority of the clothes with a picture (head things and armor do not count), a tie = `who`. Then `p.fitted` for hats and the like.
- `Figure.whose(p, items, who)`: that same vote, for the caller.

## better_preview_highlight

`Highlight.read(event, words_of, p, who)`: what the wheel event means. `words_of(label)`: text or nil.

    { mode = "none" | "saved" | "worn" | "pack" | "item", on_items, on_outfits, tile, outfit, pack = kit?, pack_by = ("id" | "label" | "name")?, slots?, title = text?, name = text?, hide = { label } }

- `mode` "none": nothing to show (closed, another page, no outfit yet). `title` is drawn in the tile; `name` is what the name label says (nil for a numbered name's own label use).
- `hide`: the labels the script blanks. Page -1 (the plugin cannot read the wheel) shows nothing and hides nothing.
- `Highlight.item(event, read, worn, named, owned, p, who)`: which kit a single tile has: `{ kit, on, how }` or nil. `worn` = { [kit] = true } what is really on, `named` = { [kit] = label },
- `Highlight.is_on(read, active, pack_on)`: whether the highlighted outfit is on, for the checkmark. `active`: the saved outfit the game says is on; `pack_on`: every piece of the pack is worn.
  `owned(kit)` = boolean, asked only when needed and at most once for each kit. The only owned one, else the worn one, else the first owned, else the first of the name. `how` is for the log.

## Events between plugin and script

Examples of every message are in `tests/events/*.json`: the plugin's test must produce those from the plugin, and the script's tests read them.

- `better_preview:hello` {base: "0x..."} script -> plugin: the game's image base.
- `better_preview:wheel` plugin -> script: open, who, outfit, page, tile, title, name, text, saved, number, item, same; and typed, the words of a name typed in More Saved Outfits and Rename (label 5AFCxxxx, "" = not in its file).
  VISE can neither read nor blank those, so the plugin puts the label of "OUTFITS", which the script blanks, in their place in the wheel. It still reports the typed one.
- `better_preview:ask` {kits: "<8 hex digits each>"} script -> plugin; `better_preview:names` {names: "<kit>=<label> ..."} back. A kit the game has no name for comes back as `<kit>=00000000`; if
  the item table cannot be read yet, nothing is answered and the script asks again.
- `better_preview:figure` {parts, place} script -> plugin: what to show until the next one. `parts`: "<picture> <x> <y> <w> <h> <rrggbb> <alpha>;..." in drawing order, in the pixels of the art,
  "" = nothing. `place`: "<x> <y> <scale>": the art's corner in screen heights from the screen's middle (x) and top (y), and the size of one of its pixels. The plugin draws from `better_preview.pack`.
- `item` in `better_preview:wheel`: the very mask, headwear, eyewear or trunk gear highlighted, always one of `same`; 0 = not found, then `Highlight.item` goes by the name and what is owned and worn.
- `same` in `better_preview:wheel` is sent for the outfit tile too: a pack is an item with a name label like a hat, so it is found without its English name.
