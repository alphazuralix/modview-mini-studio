# Bugs

Every bug found so far in ModView Mini-Studio, and what may still be wrong. Newest first.
[CHANGELOG.md](CHANGELOG.md) has the longer story and the new features.

Found one? Open an [issue](https://github.com/alphazuralix/modview-mini-studio/issues) and say what you did, what you
expected and what happened. The model or pk3 it happened with helps most (a link is fine).

## Open or possible

Nothing here is known to crash the program or lose work in normal use.

| What | State |
|---|---|
| **The built-in update** was rewritten for 2.2.0. Downloading and putting a new version in place are tested one by one; the whole way can only be tried once there is a version after 2.2.0. | Partly tested |
| **The skin editor, shader editor, recolor and Frankenlab windows** were used and searched for risky code in the last bug hunt, but their code wasn't read line by line. Smaller mistakes may be left there. | Possible |
| **Old code with fixed text lengths.** About 20 places from the original ModView still copy text into a space of fixed size. No file was found that gets past the checks before them. | Possible |
| **The 64-bit version is new.** It passed the same tests as the 32-bit one, but it hasn't been used for long. The 32-bit version stays available. | Possible |
| **Out of memory** ends the program (it says so first). Unlikely in the 64-bit version; the 32-bit one can use 2 GB. The auto-save brings most work back. | Known limit |
| **Freezing at start** when an audio overlay (Nahimic, SteelSeries GG and similar) hooks into the window. The cause is outside Mini-Studio; the [README](README.md#good-to-know) says what to do. | Not ours, has a way around |

## Fixed in 2.2.0

**Crashes**
- Cut-short or damaged models, skeletons and `.md3` files closed the program. They are looked over first now, and you get told what is wrong.
- The same for damaged or unusual TGA, JPG, PNG, BMP and PCX textures, and for pk3s with impossible sizes inside.
- Progressive JPG textures closed the program. They are read now.
- A texture problem found while the model was being drawn could crash it: the window behind the error box started a second drawing inside the first.
- Closing the main window while a tool in its own window was still asking something could crash it.
- Very long texture, skin, shader and animation names could crash it.
- Opening a file with a very long path in Notepad (from the program) could crash it.

**Lost work**
- Wings being fitted in the Wing Clipper were gone after a crash. They are auto-saved now, like the rest.
- Closing threw away animation keys and Wing Clipper wings without asking.
- Saving wrote straight over the old file, so a full disk could destroy it. The new file is finished first now.
- A layers file with a list of surfaces longer than 4096 characters lost the rest when opened.
- A pk3 past the format's limits (65,535 files, 2 GB) was written broken. It is refused now.

**Wrong or confusing**
- Studio toolbar buttons that didn't fit ran off the edge of the window. The bar has arrows now.
- Where the Studio toolbar was put was forgotten on closing.
- The built-in update could fail without a word when the closing message stayed open for half a minute.
- Models inside pk3s showed no animation names.
- One shader file that couldn't be read stopped the ones after it from loading.
- A texture path longer than the game's 63 characters opened one error box after another.

## Fixed in 2.1.1

- A model could open with nothing drawn, because a temporary skin of the skin editor was remembered as its last skin.

## Fixed in 2.1.0

- A name tag on a skin's first line made the skin grey in the game.

## Fixed in 2.0.0

- Recolored sleeves and capes could vanish in the game: the export lost their shader when the skin named the texture with its extension.
- Exported skins never showed up in the game's character menu (no folder entry in the pk3, and TGA menu pictures).
- Recolors of noisy textures looked speckled and crispy.
- Making menu pictures popped up missing-texture warnings, and every picture showed the skin on screen instead of its own.

## Fixed in 1.0.1

- Drop-down boxes in the Mini-Studio windows opened an empty list.

## Fixed in 1.0.0

- Damaged or empty pk3s in the game folder could crash the program.
- Saving or exporting could overwrite the pk3 the model came from, and a failed write left a broken pk3 behind.
- A pk3 saved into the game folder only showed up after a restart.
- The skin editor, shader editor and layers panel kept showing (and applying) the previous model's data after another one was opened.
- With the 3D view in its own window, the main window's menus closed at once.
- Closing the layers panel left pick mode on, so the mouse no longer turned the model.
- Cancelling *Open from pk3* after looking at another folder left the model on screen reading the wrong files.
- The Settings window could be resized, but its controls stayed where they were.
- Restoring a registry backup changed things before the whole backup was checked.
- Deleting recolor layers leaked memory, and layer files with out-of-range values were loaded as they were.
- Shader names inside `/* */` comments were listed as shaders.

## Fixed in ModView 3.1

- The order of the lines inside a shader stage changed how it was drawn.
- Skin files with comments in them were rejected, leaving the model without skins.
