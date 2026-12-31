# Better Preview

GTA VI single-player mod (runs through [VISE](https://github.com/letilav0/VISE)).

**Author:** clock-worked

![Better Preview](docs/images/thumbnail.jpg)

The trunk's wheel gives you the name of an outfit, not what it looks like. **Better Preview** shows it in the middle of the wheel before you put it on.

![The wheel](docs/images/wheel.jpg)

## What it does

- **Outfits:** flick through your saved outfits and outfit packs, and the preview changes with each one
- **Hats, glasses, masks, body armor and the parachute:** see-through while off, solid once you wear them
- **Jason and Lucia:** each has their own mannequin, clothes, hairstyle and hair colour
- **Worn your way:** tucked in, open or with the hood up, where there is a picture of it
- **A clear tile:** the outfit's name, with a checkmark on the one you have on

There are pictures of over 6,000 clothes and colours and more than 200 hairstyles. It only shows things: it never changes your clothes or your save.

![Three outfits](docs/images/outfits.jpg)
![Hats, glasses and masks](docs/images/items.jpg)
![Jason and Lucia](docs/images/characters.jpg)
![Hairstyles](docs/images/hairstyles.jpg)
![Outfits](docs/images/collection.jpg)

## Works with Vause's mods

Better Preview is compatible with these mods by **Vause** (Vausito). They are optional and not included:

- **[More Saved Outfits and Rename](https://github.com/Vausito/more-saved-outfits-and-rename):** your extra outfits get a preview, and the tile shows the names you typed
- **[Extended Trunk Outfits](https://github.com/Vausito/extended-trunk-outfits)**
- **[Hair Control](https://github.com/Vausito/hair-control)**

## Requirements

- **GTA VI build 1.0.2.1** on PC
- **[VISE](https://github.com/letilav0/VISE/releases/latest)**. Made and tested with 1.2.2.

> **Do not put this mod in the `mods` folder.** It runs through VISE.

## Install

1. Install [VISE](https://github.com/letilav0/VISE/releases/latest) and start the game once to check that it works.
2. Close the game.
3. Extract the zip into the folder with your launcher's `.exe` (Suspect: the folder with `suspect-native.exe` or `suspect-classic.exe`; LMB: the `bin` folder; VODKA: the folder with `vodka.exe`). You should now have a `packages/better_preview` folder there.
4. Start the game, open a trunk, go to **Items** and highlight an outfit.

There are no keys to learn and nothing to set up.

**Update:** close the game, delete `packages/better_preview`, then install as above.

**Uninstall:** close the game and delete `packages/better_preview`.

## Good to know

- About 70 items have no picture yet, mostly ones without a name in the game and a few uniforms. The preview shows the same item in another colour if it can, and otherwise leaves it out.
- Clothes added by other mods are not shown.
- Jason's Thrillbilly MX Gear has no mannequin picture yet.
- Outfit names in Cyrillic letters do not show properly in the tile.

### Not working?

Open `vise.log` in the game folder. It should have the lines `better_preview: loaded` and `better_preview plugin: ready, 10142 pictures`. If not, check your VISE version and that `packages/better_preview/vise.mod.json` exists.

## Credits

- **[GTA Fits](https://gtafits.com)** for the clothing pictures the previews are drawn from
- **[VISE](https://github.com/letilav0/VISE)** by letilav0
- **[Barlow](https://github.com/jpt/barlow)** by The Barlow Project Authors, SIL Open Font License 1.1
