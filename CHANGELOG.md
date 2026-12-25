# Changelog

What changed in each version, newest first. See README.md for the feature tour
and NOTICE.md for the project's history.

ModView Mini-Studio grew out of ModView 3.1 and starts its own numbering at
1.0.0. The 3.x sections below are ModView 3's.

## [2.2.0] - 2026-12-25

- **Wing Clipper** (Studio > Wing Clipper, toolbar Wing Clipper): put wings from your own model file (`.obj`, `.glm` or `.md3`) on a character and make them flap. Sliders for size, place, tilt and the beat, with a live preview; saved as a new character with a skeleton of its own, so other models are not affected.
- **Animation editor** (Studio > Animation editor, toolbar Animations), first version: pick an animation and a body part, set keys with sliders, watch it play next to the original, and put it in the game for that character only. Work can be kept in a `.msanim` file.
- **Shaders in plain words**: write "blue glow around the body, slow pulse" in the shader editor and press Turn into a shader. The pictures the effects need are made for you and saved along with the shader.
- **TUTORIAL.md:** three new worked examples on Kyle with pictures: a glow written in plain words, flapping wings (with an example wing to download) and a changed run.
- **Mini-Studio is a 64-bit program now.** Releases come as `windows-x64` (the standard one) and `windows-x86` (for a 32-bit Windows, for Wine, or if you prefer it). The 64-bit version says so when it starts, with a **Don't remind me again** tick, and **Help > Download the 32-bit Version...** gets the other one at any time (the 64-bit one from the 32-bit version). Updates stay with the version you use. **On a 32-bit Windows, don't use the built-in update of 2.1.1 or older:** it would put the 64-bit version in place, so download the `windows-x86` zip by hand this once.
- **Wing Clipper work is auto-saved** too: after a crash the wing file, its textures and every slider come back.
- **Studio toolbar:** when the buttons don't fit, arrows at both ends (or the mouse wheel) step through them, and in a narrow window the bar goes to a row of its own. **Icons instead of names** is a setting now (File > Settings > Toolbar). Drag the bar by the dots at its start to any edge or let it float, or pick the place from Studio > Studio toolbar or a right-click on it; it stays there the next time. **Reset layout** puts it back.
- **New start-up screen** with the program's own name and version, and a link to ModView 3 by Milamber, which it is built upon. The link is in Help > About too.
- **BUGS.md:** every bug fixed so far, and what is still open.
- The shader editor starts with the texture the model's torso wears.
- **Fixed:** models inside pk3s had no animation names, because `animation.cfg`, `animevents.cfg` and `.frames` files were only read as loose files.
- **Fixed: damaged files no longer end the program.** Cut-short or damaged models, skeletons, `.md3`s, TGA, JPG, PNG, BMP and PCX textures, pk3s, `.msanim` and wing files are looked over before they are used and reported in plain words, and the program stays open (also when the damaged model is the one it was started with). Texture, skin and animation names of any length are safe, and a texture path longer than the game's 63 characters no longer opens one error box after another.
- **Fixed: progressive JPG textures ended the program.** They are read now. A texture problem found while the model is being drawn can't crash it any more either: the window behind the error box started a second drawing inside the unfinished one.
- **Fixed: closing asks about the animation editor and the Wing Clipper too.** Unsaved keys and wings were dropped without a question. Animation keys are also in the auto-save now, so they come back after a crash.
- **Fixed: the built-in update could fail without a word** if "ModView will now close" was left open for half a minute. The new version is now put in place when the program really closes, works in folders with accents or a % in their name, says so when it can't, and an incomplete download is never installed.
- **Fixed:** a layers file whose list of surfaces was longer than 4096 characters lost the rest of it when opened.
- Loose files, shader fixes, layers files, animation work and the remembered scenes are written to a second file first, so a full disk can't destroy the old one. Shader files that can't be read are skipped instead of stopping the rest. A pk3 that would pass the format's limits (65,535 files, 2 GB) is refused instead of written broken.
- **Fixed:** opening a file with a very long path in Notepad could crash the program.
- **Fixed:** closing the main window while a tool in its own window was still asking something could crash the program. The open question comes to the front instead.

## [2.1.1] - 2026-12-20

- **Fixed: a model could open with nothing drawn.** ModView remembers each model's last skin; when a model was closed while the skin editor (or Frankenlab) showed its temporary skin, that name was remembered and put back next time, and since it no longer exists every surface was switched off. Temporary skins are no longer remembered, and a remembered skin the model doesn't have any more is skipped.
- **TUTORIAL.md:** a step-by-step guide to every tool, with worked examples on Kyle (a vegetation green and mustard recolor exported as a menu skin, a metal shader for his belt) and screenshots.

## [2.1.0] - 2026-12-20

- **Fixed: a name tag on a skin's first line made the skin grey in game.** A lone word there (kept for model browsers) is read by the game as a part name and shifts every line after it. The skin editor now writes it as `name,*off` (the word stays, the game ignores it), recognises that form when reading, and its game check warns about the bare form.
- **Merge pk3s** (Studio > Merge pk3s, toolbar Merge pk3s): several pk3s into one with no overwrites. Identical files are kept once; a different file under a taken name gets a new name from a pattern (`{name}_{n}`, `{pk3}`), and the skins and shaders of its pk3 are rewritten to match. Skins move with their menu picture and layers file, clashing shader names are renamed, fixed-name files (model.glm, animation.cfg, sounds) keep the first copy and are reported. Shows what will be renamed first; the merged pk3s can be moved to `ministudio_backups` afterwards.

## [2.0.1] - 2026-12-20

- Documentation and examples no longer name personal mods: the worked example describes a swtorrevan reskin, the Shader fixes example is the "swtorrevan shader fix" for models based on swtorrevan, and the tooltip and hint texts use neutral examples.
- README: in-game front and back shots of the effect skins with dynamic glow on (`r_fbo 1`, `r_DynamicGlow 1`).

## [2.0.0] - 2026-12-20

- **Fixed: recolored sleeves and capes could vanish in game.** When a skin names a texture with its extension (`timeline_arms.jpg`), the export didn't find the texture's shader (the game does: it strips the extension), so the copy lost things like `cull disable`. The lookup now works like the game's, new shader names drop the extension (`torso_timeline.tga_blue` brought back the original shader in game), and Mini-Studio re-reads the shader files after writing a pk3.
- **Shader fixes** (Studio > Shader fixes, toolbar Shader fix): learn a fix from a good shader file (e.g. a "swtorrevan shader fix" that fixes shaders for models based on swtorrevan) and apply it to every model on the same mesh whose textures lack it, into one add-on pk3 (`zzz_ministudio_shaderfixes.pk3`). Exports use matching fixes for parts that have no shader of their own.
- **Export: bake the recolor into the pk3's own textures**, as a new pk3: every skin and part skin gets the colors, the file names stay the same. Whole-model layers reach every texture of the model, also those the current skin doesn't show. PNG textures stay PNG (new PNG writer).
- The **metallic, glossy** option now builds on the part's own shader (both sides drawn, depthWrite ...).
- **Smooth** for recolor layers (0-8 px): the color and brightness match is judged on a median-filtered copy of the texture, so JPEG noise and small specks follow the area around them instead of flipping in and out of the layer, and edges stay sharp (a blur would grey the border between two colors). Fixes the speckled, crispy look recolors of noisy textures had.
- **Export: effects**, picked from an Effect list with two colour buttons:
  - **Burning**: two layers of flames rise over the recolored parts (placed by height with `tcGen vector`, so they go up), a flickering outline and a pulsing glow.
  - **Electric aura**: bolts in two colours crawl and flash over the parts, with two glowing outlines.
  - The fire, lightning and outline pictures are generated and shipped in the pk3 (`ministudio_fire_<skin>.tga`, `ministudio_lightning.tga`, `ministudio_fx_rim.tga`). Effect stages are added only while the shader stays within the game's 8 stages.
- **Menu pictures for every skin, by default** (File > Settings > Saving): the game's character menu lists a `model_<name>.skin` only when `icon_<name>.jpg` sits next to it. Every pk3 Mini-Studio writes now gets a picture for each skin in it that lacks one, taken from the model in that skin with the recolor paused. Turn it off in Settings, or for one export by unticking Menu picture. The skin editor's menu check now pictures each skin in its own look (before, every missing picture showed the skin on screen).
- Skin switches made behind the scenes (menu pictures) no longer pop up missing-texture warnings.
- A single word on a skin's first line is kept as a **name tag** (EternalJK's custom model browser finds models by it); the skin editor no longer flags or removes it.

- **Brightness range for recolor layers** ("only pixels this bright", from/to): picks pixels by how bright they are, whatever their color. With it, black cloth turns into a clean platinum or gold (the color match alone also grabbed the dark red, and left JPEG noise as speckles).
- **Export: add to an existing pk3**, to build a skin pack with several looks in one file, and a **metallic, glossy** option (chrome reflection and strong shine on the recolored parts).

- **Fixed: exported skins that never showed up in the game.** Two causes. (1) The game's character menu only finds a model folder through a folder entry in some pk3, and the pk3s Mini-Studio wrote had none (many mods' own pk3s don't either). Every pk3 Mini-Studio writes now has them. (2) Menu pictures were TGA; they are now JPG like the game's own (`icon_<skin>.jpg`), on black and brightened a little. The skin editor's game check now also flags a line without a comma, which makes the game misread the whole skin (it shows the original textures).
- **New Export window** (Studio > Export recolor): the recolor as an extra skin of the same character (small pk3, the original stays as it is), as a new separate character (renamed copy with everything, plus red/blue team skins), as a new version of the original pk3 (`_v2`, `_v3` ..., the old one moved to `GameData\ministudio_backups`), or into the original pk3 itself (after a warning, with a backup). The names `default`, `red` and `blue` are refused, so the original skin is never replaced by accident.
- **Shader check and tidy-up** (Studio > Check and tidy the shaders of a pk3, and Check && tidy in the shader editor): repairs braces, stray text and duplicate shaders, tidies the layout, and lists missing images and unknown keywords (with "did you mean"), with a before/after review before anything is saved.
- **Copy shaders from another pk3** into the model's pk3, with the images they use; asks on every name clash (keep mine / replace mine / add theirs renamed).
- **Frankenlab** (Studio > Frankenlab): mix a new skin from the skins you have, whole parts (head / torso / legs) first, then single surfaces, from this model or other models on the same mesh; live on the model; saves with the images and shaders it takes from other mods.
- **Studio pane**: the tools open as tabs in a resizable pane on the right of the main window (Pop out makes one a window again), with a "what to do next" line per tool. One **Studio** menu now holds everything Mini-Studio adds (it replaces the Recolor and Skins & Shaders menus), and a **Studio toolbar** has a labelled button with a tooltip for each tool. Windows' modern controls (visual styles) are used throughout.

- Opening a pk3 you already know no longer stops at the Open from pk3 box. This covers the .pk3 right-click entry, Recent Files and dropping a pk3 on the window. A pk3 with one model opens that model. With several models, it opens the one you picked from that pk3 last time; the first time, the box lists only that pk3's models. A skin pack with no model (models/players/<name>/model_<skin>.skin) opens the model it is for, wearing that skin, and so does a pack whose only new skin is next to its model, such as a complete pack. pk3s opened from the box now go into Recent Files too (not the game's own assets pk3s). A Recent Files pk3 that was moved or deleted says so and drops off the list.

- **Open from pk3** now lists the models in columns: Model, pk3 and pk3 date. Click a column title to sort by it, and again to reverse it, for example by pk3 name or newest pk3 first. The choice is remembered. Model names are shown without the `models/players/` part, and Enter in the folder field reads that folder.

## [1.0.1] - 2026-12-20

- Saving a skin into a new pk3 (and Export recolor to pk3) can now make a **complete pack** that works without the original mod: the model, the textures and shader files the skin uses, the model's sound config and voice files, and a menu picture copied from the mod's icon_default when there is one. Before, only the skin file went in, so the pack needed the original mod installed and the pk3 browser did not list it (it had no model). Game files and files from other mods are never copied.

- Fixed: the drop-down boxes in the windows added by Mini-Studio (the layer type in the Layers panel, the skin file in the Skin editor, the shader in the Shader editor) opened an empty list, so you could only change them with the arrow keys. The window-resizing code shrank their open list to nothing.

- Runs on Linux (and macOS) under Wine: the README explains how. Under Wine the .pk3 right-click entry is switched off (it is for Windows Explorer only) and the update check opens the release page instead of installing the update itself. A GitHub job now starts the program under Wine on Linux after every code change.

## [1.0.0] - 2026-12-20

- First release as **ModView Mini-Studio** (program file `ModViewMiniStudio.exe`), built on ModView 3.1 by Milamber. New since ModView 3.1:
  - Models are read straight out of pk3 files (File > Open from pk3, or drag a pk3 onto the exe); loose files still win over pk3s.
  - Recolor layers (hue/saturation, colorize, replace a color, brightness/contrast) limited to surfaces or color ranges, pick mode, a flat texture view, save/load of layers and export to a new skin pk3.
  - File > Settings > Extra: an optional .pk3 right-click entry, with registry backup, restore and revert.
  - Everything below.

- File > Settings > **Skeleton**: copy the player skeleton (`_humanoid.gla`, `animation.cfg`, `animevents.cfg`) from your own game into a local `skeletons` folder, or put your own files there, and choose whether the copy is used only when the game's can't be found or always. The skeleton is Raven's game file and is not shipped with the program. With a copy, models open from a folder that has no game around it.
- Open from pk3 works with any folder, not only one called `base`: point it at a mods or downloads folder and it lists just the models in that folder's pk3s, reading the shared files (skeleton, stock shaders) from the game's `base` (found next to it, or asked for once). Cancelling the box also keeps pk3s you had added by hand.

- Unsaved work is protected:
  - Closing ModView with unsaved recolor layers, skin editor changes or shader editor text asks Save / Don't save / Cancel (closing the skin editor with changes asks too).
  - The unsaved work is auto-saved every 2 minutes and when Windows shuts down, to a `ModView_session` folder next to the exe. After a crash the next start offers to open the model again and bring the work back.
- With the 3D view floating in its own window, the main window's menus open again (before, clicking a menu pulled the 3D view window back to the front and the menu closed at once).
- Fixes from a bug and speed review:
  - Damaged or empty pk3 files in the game folder are skipped safely instead of risking a crash.
  - Saving or exporting can no longer overwrite a pk3 ModView is reading from (the mod the model came from); a failed write no longer leaves a broken pk3 behind or destroys the file it was replacing.
  - A pk3 saved into the game folder shows up in ModView at once (before, only after a restart).
  - Recolor export warns when the name would replace an existing skin of the model (default, red, blue, ...).
  - The skin editor, shader editor and layers panel follow a newly opened model instead of showing (and applying) the old one's surfaces and skin.
  - Closing the layers panel turns pick mode off, so the left mouse button turns the model again.
  - File > Settings can now really be resized (its controls follow).
  - Cancelling Open from pk3 after looking at another folder keeps the model on screen reading its own files.
  - Registry restore checks the whole backup before changing anything.
  - Deleting recolor layers no longer leaks memory; layer files with out-of-range values are clamped on load.
  - Shader editor ignores /* */ comments when listing shader names.
  - Faster: slider drags recolor once per pause instead of once per message, layers left at zero are skipped, and brightness/contrast layers skip the color-space conversion.
- New **Layout** menu: float the 3D view into its own window, dock it right, left, above or below the model tree (with a draggable bar), and the toolbar can be docked to any edge or left floating. **Reset layout** undoes it.
- The windows added by this fork got margins around their controls and can be resized (the controls follow). Sizes, positions, dock side and toolbar spot are remembered in `ModView_layout.ini` next to the exe (never the registry).
- New **Skins & Shaders** menu with a **skin editor / optimizer** (table with live preview, cleanup, multiplayer-menu helpers) and a **shader maker / editor** (form, text box, live try-out on the model).
- Saving from either editor goes into a new pk3 or loose files, never into an existing pk3.
- Recolor export can now add a 128x128 menu picture for the multiplayer character menu.
- Shader editor: a "Shader to apply" drop-down, and building or loading a shader can add it to the text instead of replacing it, so several shaders can go on different surfaces.

## [3.1] - 2026-09-13

- Ctrl+C now copies the model with a transparent background, the same as
  Shift+C already did when saving to a file. Asked for on the JKHub release
  page.
- Hair, eyelashes and other cutout surfaces show through instead of drawing as
  solid blocks.
- Shaders that use "deformVertexes bulge" now push the surface outwards instead
  of lying flat against the mesh.
- This list now comes up by itself the first time you run a new version.
- Fixed: the order of the lines inside a shader stage no longer changes how it
  draws.
- Fixed: skin files that have comments in them load. They used to be rejected
  outright, leaving the model with no skins at all.
- Start ModView with "-log" and any shader feature it could not handle is
  written to shader_unhandled.txt next to the program.
- Updating from 3.0 may flash a command window open and shut a few times while
  the old version closes. It is harmless, and it does not happen for updates
  after this one.

## [3.0] - 2026-04-22

The first release of the rebuilt ModView: shader rendering, dynamic glow,
lightsaber blades, effects playback, transparent screenshot export, a CMake
build and automatic update checks. README.md has the full tour, under "What's
new in Modview 3".
