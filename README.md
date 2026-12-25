# ModView Mini-Studio

> **Built on [ModView by Milamber0](https://github.com/Milamber0/ModView).** His ModView 3 is the base of this project: all of its rendering (shaders, glow, sabers, effects) is still in here. Mini-Studio has since grown past a model viewer into a small studio for skins and colors. **If you want the standard ModView, get it from [Milamber0/ModView](https://github.com/Milamber0/ModView).**

A **64-bit** model viewer and skin workshop for **Star Wars Jedi Knight II: Jedi Outcast** and **Jedi Academy** (`.glm` / `.gla` Ghoul 2 models). On top of what ModView does, it adds:

1. **It reads straight out of `.pk3` files.** No more unpacking assets0-3.pk3 (or any skin/model pack) before you can look at something.
2. **It can recolor models.** Pick a part of a model, change its colors with Photoshop-style layers, watch it change live, and export the result as a ready-to-use skin pack. The model itself is never touched, only its textures.
3. **It has a skin editor and a shader maker.** Edit a `.skin` file as a table with a live preview, tidy and repair it, make a new entry for the multiplayer character menu, and build a `.shader` from a form or from plain words.
4. **It can add flapping wings and change animations.** Both are saved as separate files; the original model is never edited.

ModView itself grew out of Raven Software's original tool (Ste Cork, with Mike Crowns), released under the GPL in the 2013 source drop. What came from ModView 3 is listed in [What ModView 3 already did](#what-modview-3-already-did). Mini-Studio is a separate project, not a GitHub fork, and numbers its own versions from 1.0.0.

**It is free and stays free.** GPL v2, see [NOTICE.md](NOTICE.md).

---

**New here?** [TUTORIAL.md](TUTORIAL.md) walks through every tool step by step, with two worked examples on the game's own Kyle: a green and mustard recolor exported as a menu skin, and a metal shader for his belt.

## Quick start

1. Download the `windows-x64` zip from the [Releases page](../../releases) and unpack it anywhere. `ModViewMiniStudio.exe` is the whole program, nothing to install. Mini-Studio is a 64-bit program; a 32-bit version (`windows-x86`) is there for a 32-bit Windows, for Wine, or if you prefer it.
2. Start it and choose **File > Open from pk3...**.
3. Point the box at your game's `base` folder (for example `...\Jedi Academy\GameData\base`) to list every model in its pk3s, with a filter box. Or point it at **any other folder with pk3s in it** (a downloads or mods folder): only the models in that folder's pk3s are listed, and the shared files they need (skeleton, stock shaders and textures) still come from the game's `base`, which is found next to that folder or asked for once.
4. Double-click a model. Its skins, shaders and textures are read from the pk3s too.

Other ways in:
- Drag a `.pk3` onto `ModViewMiniStudio.exe`, or start `ModViewMiniStudio.exe some.pk3`, to get the same model list.
- **Add pk3...** in that box mounts an extra pk3 on top of the base ones. Handy for a skin pack that lives outside `base`, or for a recolor you just exported.
- Open a `.glm` by path as before (File > Open). If its path contains a `base` folder, the pk3s in it are used automatically.

**Which file wins?** The same rule as the game: a loose file on disk beats anything inside a pk3, and among pk3s the one that sorts later alphabetically beats the earlier one.

Without the game's base assets the models still load, but textures are missing (white), and the preset saber blade colors don't work (the built-in Custom RGB color still does).

---

## Recolor

Everything is in the **Recolor** menu. Nothing you do there changes the original files. Layers are applied on a copy of the texture just before it goes to the graphics card, so you can always go back.

### Layers panel
A list of layers, like Photoshop. **Tick or untick a layer and the model updates immediately.** Add, delete, move up/down, copy. Each layer has a name, an opacity and one of these types:

| Type | What it does |
|---|---|
| Hue / Saturation | Shift hue, saturation and brightness |
| Colorize | Tint toward one chosen color, keeping the original shading |
| Replace color | Swap the picked color for another (use the color-range limit below) |
| Brightness / Contrast | Lighten, darken, add or remove contrast |

Each layer can also be limited to:
- **Surfaces**: tick the model parts it should affect (none ticked = the whole model).
- **A color range**: "only pixels near this color", with a **tolerance** (how far from the color still counts) and a **feather** (how soft the edge is). This is the "by color region" mode: everything red on the cape, say, regardless of which part it is.
- **Smooth** (0-8 pixels): the two ranges above are judged on a median-filtered copy of the texture, so JPEG noise and small specks go with the area around them, while edges between colors stay sharp. Use 2-5 on noisy textures; 0 matches every pixel on its own (crisp, but speckled where the texture is noisy).
- **A brightness range**: "only pixels this bright", from/to (0 = black, 100 = white), with soft edges. It works whatever the color, so "every near-black pixel" (0 to 10) catches dark cloth together with its JPEG noise, which a color range can't. This is how black cloth becomes platinum or gold: lift the 0-10 range, put the detail back with contrast on the lifted band, then tint it.

### Pick mode
Tick **Pick mode** in the panel (or in the menu), then **left-click the model**. Depending on the choice under it:
- **Surface**: the clicked part is added to the selected layer.
- **Color**: the color under the cursor becomes the layer's color range.
- **Both**: both of the above.

Right and middle mouse buttons still turn and zoom the camera while pick mode is on.

### Texture view
A small separate window with the flat texture image:
- a drop-down to choose any texture of the model, and a switch between the original and "with layers";
- the **UV outline** of the surfaces the selected layer covers, so you can see where the parts sit on the image;
- **Dim outside** darkens everything the layer does not touch;
- a cross marks where you last clicked on the model.

### Save, load and export
- **Save layers / Load layers**: your layer stack as a small `.mvrecolor` text file, so you can come back to it.
- **Export recolor** (**Export...** on the Studio toolbar) turns the layers into a skin the game uses. Type a name for the new skin and pick what to make:
  - **An extra skin of this character**: a small pk3 next to the original (named like `<original>_<skin>.pk3`) with the recolored textures (TGA), copies of the model's shaders pointing at them (so specular, glow and other effects survive), `model_<skin>.skin` and its menu picture `icon_<skin>.jpg`. In the game you then have the original **and** the recolor. The original pk3 has to stay installed.
  - **A new separate character**: a renamed copy (`models/players/<new name>/`) with the model, every texture, the shaders and the sounds, plus red/blue team skins, so it works without the original and shows up as a character of its own.
  - **A new version of the original pk3** (`mymodel.pk3` -> `mymodel_v2.pk3`, then `_v3` ...): everything of the original plus the new skin. The old pk3 is moved to `GameData\ministudio_backups`, so the game only loads the new version.
  - **Into the original pk3 itself**: after a warning that lists anything that would be replaced, and with a backup copy in `GameData\ministudio_backups` first.

  - **Skin packs**: point **Save as** at a pk3 that is already there (with the extra-skin choice) and Mini-Studio offers to **add** the new skin to it, so several looks of one character go into one pack (`mymodel_colors.pk3`, say). A skin of the same name in it is replaced.
  - **Metallic, glossy look**: gives every recolored part a shader with a chrome reflection (the game's own `textures/common/env_chrome`) and a strong shine, on top of what its shader already had (both sides drawn, cut-outs ...).
  - **Effect** (in game only, all in the shader; the textures stay as recolored), each with two colours you pick:
    - **Burning**: flames rise over the body (two layers at different sizes and speeds, laid on by height so they go up whichever way the texture is drawn), a flickering outline in the flame colour, and the part's own colour glowing with a slow pulse.
    - **Electric aura**: bolts in the two colours crawl over the body and flash on and off, with two glowing outlines, one flickering and one breathing in and out.
    - The glow spreads past the outline only with dynamic glow on in the game (`r_DynamicGlow 1`; the Vulkan renderer also needs `r_fbo 1`). The fire, lightning and outline pictures are made by Mini-Studio and go into the pk3. A shader holds at most 8 stages, so on parts that already have many, the least important effect stages are left out.
  - **Bake it into the pk3's own textures**: a copy of the mod whose own textures carry the recolor, under the same file names, so every skin and part skin (the species menu's head/torso/legs too) gets the new colors. Layers limited to surfaces only touch those surfaces. Saves as a new pk3; it asks whether to move the old one to `GameData\ministudio_backups`.
  - Every recolored part keeps the shader the original had (both sides drawn for sleeves and capes, depthWrite, shine), also when the skin names the texture with an extension (`timeline_arms.jpg`), and parts without a shader of their own get one from a matching **shader fix** (below).

  The menu picture is taken from the model as it looks in the 3D view (camera, pose, recolor), brightened a little like the game's own portraits. Names the game uses by itself (`default`, `red`, `blue`) are refused, so your original skin always stays as it is. Every pk3 Mini-Studio writes has the folder entries the game's character menu needs to find a model (a pk3 without them, from any tool, can keep a model out of the menu).

---

## Studio menu: skins and shaders

Two editor windows, both **live**: what you change shows on the model straight away, and **nothing is written to disk until you press a Save button**. Closing a window puts the model back the way it was.

### Skin editor / optimizer
Open it from **Studio > Skin editor / optimizer...** (or **Skin editor** on the Studio toolbar) with a model loaded.

- **The table.** One line per surface: the surface name, the texture or shader it uses, and a check. Clicking a line highlights that surface on the model. Colors: green is fine, orange means a duplicate, a surface the model doesn't have, or two lines fighting over one surface, red means the texture or shader can't be found, gray is hidden (`*off`).
- **Editing.** Type a texture or shader path and press **Apply to line(s)**, or use **Textures...** / **Shaders...** to pick from everything that's available in your loose files and pk3s. **Hide (\*off)** hides a surface. **Add missing surfaces** adds the surfaces the model has but the skin doesn't mention. **Delete line(s)** removes lines. **New skin...** starts a fresh skin file.
- **Name tag.** Some skins carry a single word on their first line (often the model's name, on top of its `model_default.skin`) for model browsers to find. The game itself reads that word as a part name, so every line after it shifts and the skin shows grey in game. Mini-Studio keeps the word but writes it as `name,*off`, which the game ignores; the game check warns about the bare form.
- **Optimize.** Tick what you want and press **Optimize now**: fix stray lines and wrong slashes or spaces (a name tag on the first line is kept, see above), remove duplicate lines, remove lines for surfaces the model doesn't have, sort in model order, and optionally drop lines whose texture is missing. The status line tells you how many of each were done. Nothing changes on disk until you save.
- **Multiplayer character menu.** Three helpers for the "my skin doesn't show up in the game's character menu" problem:
  - **Check why it may not show...** reports a missing `model_default.skin`, skins with no `icon_<name>` picture, a model folder name with a space, a missing `sounds.cfg`, and missing textures.
  - **Make this the default skin...** writes the current table as `model_default.skin` (plus a menu picture if there isn't one).
  - **New menu entry...** saves the current table as a **new** skin (`model_<name>.skin`) with its own 128x128 menu picture taken from the model as it looks in the main window right now (turn the model the way you want the picture first). Nothing existing is replaced, the new skin just appears next to the others in the game's menu.
- **Save skin...** and the menu helpers ask where to save: a **new pk3** (recommended; the originals are never touched) or **loose files** in your `base` folder.
- When saving into a new pk3, you are offered a **complete pack** that works on its own: it adds what the skin needs from the mod it belongs to (the model, the textures and `.shader` files the skin uses, the model's `sounds.cfg` and voice files, and a menu picture if the mod has one to copy). Files that come with the game are never copied, and neither are files another mod puts on top of them (those are listed instead). Say No to save only the skin, which then needs the original mod pk3 installed. **Export recolor** offers the same as "a new separate character".

Limits: comments in a `.skin` file are not kept when saving, and the editor can't test the in-game menu itself, only prepare the files the game needs.

### Shader maker / editor
Open it from **Studio > Shader maker / editor...** (or **Shader editor** on the toolbar).

- **In words.** Write what you want, for example `blue glow around the body, slow pulse` or `green fire, soft`, and press **Turn into a shader**. **Words I know...** lists the effects, colours, strengths and speeds. The status line says what was understood. It works from that word list, so anything outside it still has to be written by hand.
- **The form.** Shader name, base texture, then tick what you want: show both sides, cut-out transparency, smooth see-through, a specular map, a chrome/shiny reflection, and a glow map (optionally pulsing or scrolling). **Build the text from the form** writes the matching `.shader` text. It uses the same layout the game's own player shaders use.
- **The text box.** The generated text is just text: change anything by hand. **Load existing shader...** opens a shader from your files to edit it. If the box already holds shaders, building or loading asks whether to **add** the new one after them or replace everything, so one box can hold several shaders.
- **Try it on the model.** Pick a shader in the **Shader to apply** drop-down (it lists every shader in the text box), tick the surfaces that should use it, and press the button: the shader is used on those surfaces immediately, without saving. For **different shaders on different parts of the body**, pick the next shader, tick other surfaces and press the button again; surfaces you did earlier keep theirs. Change the text and press it again to update.
- **Save shader...** writes `shaders/<name>.shader` to a new pk3 or loose files. If you save a skin that uses a shader you made here, the shader file is put in the same pack so they stay together.

---

### Check and tidy shaders
**Studio > Check and tidy the shaders of a pk3...** (or **Check shaders**), and **Check && tidy...** in the shader editor for the text in it. It reads the shader files the way the game does and shows a review before anything is saved:
- **Fixed**: missing or extra braces, a shader that runs into the next one, stray text between shaders (the game takes it as a shader name and loses the next shader), the same shader defined twice (the game only uses the first), and the layout (one keyword per line, tabs, single spaces, a blank line between shaders).
- **To check yourself**: images a `map` line points at that aren't in the pk3 or the game, and keywords the game doesn't know (with a "did you mean ..." for typos like `glwo`).

The tidy files are saved as a new version of the pk3, into the pk3 itself (with a backup), or as a small add-on pk3 that loads after it.

### Shader fixes
**Studio > Shader fixes** (or **Shader fix** on the toolbar) learns a fix from a shader file you trust and applies it to every model built on the same mesh. Example: the "swtorrevan shader fix" fixes shaders for models based on swtorrevan. Learned from the shader of a swtorrevan-based mod that gets it right, it gives swtorrevan's textures `cull disable` (sleeves and capes drawn from both sides, so they don't vanish), depthWrite, a chrome reflection and a shine, and finds every model on the swtorrevan mesh (found by the surface names their skins use, so unrelated models with a "torso" texture are left alone) whose textures have no shader, including recolors like `timeline_arms_deepblue`. Tick the models and **Fix**: the shaders go into one add-on, `zzz_ministudio_shaderfixes.pk3` in the game folder (its shader file is named so the game reads it first). Your pk3s are not changed; delete the add-on to undo. Exports use the fixes too.

![The Shader fixes tab with the swtorrevan shader fix](docs/images/shader-fixes-tab.png)

### Copy shaders from another pk3
**Studio > Copy shaders from another pk3...** (or **Copy shaders**): pick a pk3 (or a `.shader` file), tick the shaders you want, and they are added to the pk3 of the model on screen, with the images they use. Your own shaders are never changed unless you say so: when one of theirs has the same name as one of yours, it asks every time: **keep mine**, **replace mine**, or **add theirs renamed** (`<name>_<source>`). An image of theirs that would clash with one of yours comes in under a new name too. It saves the same three ways as the shader check.

### Merge pk3s
**Studio > Merge pk3s** (or **Merge pk3s** on the toolbar) puts several pk3s into one, for example a handful of recolor exports of the same character, without anything overwriting anything else. Add the pk3s (several at once is fine) and put them in order: the first one keeps its names.

- A later file with the same name and the same contents is kept once.
- A later file with the same name but different contents gets a new name from the **rename pattern** (`{name}_{n}` by default; `{pk3}` puts in the name of the pk3 it came from), and that pk3's own skins and shaders are changed to point at the new name, so every skin still looks as it did. Two exports that were both called `recolor`, say, come out as `recolor` and `recolor_2`, each with its own textures and menu picture.
- A skin, its menu picture and its layers file are renamed together. A shader name that two pk3s define differently (the game would only use one) is renamed in the later one.
- Files the game finds by their exact name (`model.glm`, `animation.cfg`, sounds ...) can't be renamed: the first pk3's copy is used, and the report lists the others.

You get a summary of what will be renamed before anything is written. Afterwards the merged pk3s are moved to `GameData\ministudio_backups` (untick it to keep them), since the game would otherwise load everything twice. Moving files between folders by hand inside a pk3 breaks skins: their lines and shaders still point at the old folder, and a model folder without its `model.glm` shows up grey in game.

### Frankenlab
**Studio > Frankenlab (mix skins)...** builds a new skin out of the skins you already have, and shows every change on the model at once:
1. **Whole parts**: pick the head, torso and legs from any skin of this model, or of another model built on the same mesh (found by the surface names they share; the list shows how close the match is). The split follows the model's own `head_` / `torso_` / `lower_` skins, or its surface tree.
2. **Single surfaces**: select surfaces and take them from any skin, hide them, or show them again.
3. **Save as a new skin**: `model_<name>.skin` with its menu picture. Images and shaders the skin takes from **other** mods are copied in, so it doesn't need them installed.

### Wing Clipper
**Studio > Wing Clipper** (or **Wing Clipper** on the toolbar) puts wings on the character on screen and makes them flap. You bring the wings: a `.obj` (any 3D program can export one), `.glm` or `.md3` file with its textures.

- **Open a file...** or **From a pk3...**, then set each part's **Texture...** and look (feathers cut out, see-through, glowing).
- **The file has one wing** makes the other one. **Lying down?**, **Swap front and back** and **Turn by 90 degrees** put wings right that come in the wrong way round.
- Sliders for size, height, distance to the back, the gap between them, lean and fold; and for the beat: speed, up and down, forward and back, soft tips. **Run** plays the run animation so you can watch it.
- **Save as a new character...** writes a new pk3. The original character is not changed.

The [tutorial](TUTORIAL.md#11-wing-clipper-flapping-wings) goes through it step by step, with an example wing to download.

Good to know: the beat is part of the character's own copy of the skeleton, so it plays while running, walking and fighting. Standing poses are only two frames long, so there the wings just ripple. Other players see the wings only if they have the pk3 too. Only use wing models you are allowed to use.

### Animation editor
**Studio > Animation editor** (or **Animations** on the toolbar) changes how one character moves. This is a first version.

- **Pick another...** chooses the animation. Go to a frame, choose a body part and move a slider: that sets a **key**. Between keys the movement is blended; one key alone changes the whole animation.
- **Play** and **Show the original for comparison** let you judge it. **Save work...** keeps the keys in a `.msanim` file for later.
- **Put it in the game...** writes the character with its own copy of the skeleton into a pk3. Only that character moves differently.

Limits: it changes the poses of existing animations, it can't add new ones or change their length. The timing of hits and jumps is decided by the game. Some animations share frames; the window says which ones change together.

## The Studio pane and toolbar
The tools (layers, texture view, skin editor, shader editor, Frankenlab, Wing Clipper, animation editor) open as **tabs in the Studio pane** on the right of the main window. Drag the bar on its left edge to make it wider or narrower. **Pop out** turns the current tool into a window of its own (for a second screen, say), **Close** closes it. **Studio > Open the tools in the Studio pane** switches this off if you prefer separate windows. A line at the bottom of the pane says what to do next in the current tool.

The **Studio toolbar** has a button (with a tooltip) for every tool:

![The Studio toolbar with names, with icons, and floating](docs/images/studio-toolbar.png)

- **Icons or names:** tick **File > Settings > Toolbar > Icons instead of names** to save room.
- **Move it:** drag it by the dots at its start to any edge of the window, or let it float. Double-clicking the dots switches between docked and floating. **Studio > Studio toolbar** (or a right-click on the bar) has the same places as a list, and hides it.
- **Too narrow for all buttons?** Use the arrows at its ends, or turn the mouse wheel over it.

## Worked example: a swtorrevan reskin, v2 and a color pack
Everything here was made with Mini-Studio itself, as a test of the tools.

**v2.** The model is a dark blood-red reskin of swtorrevan (same model file); its textures had been darkened so much that detail was lost. v2 rebuilds them from swtorrevan's originals with recolor layers (each color family to blood red, greys darker with a dark red cast, the mask plates and capes red through layers limited to those surfaces), baked into the pk3's own textures, so all of the reskin's skins, part skins, icons, sounds and its name tag stay as they were. Three versions: a (the same look, cleaner), b (silver metal kept), c (brighter).

![The reskin before, and v2 a, b and c](docs/images/reskin-v2-looks.png)

![The textures: swtorrevan's original, the reskin before, v2](docs/images/reskin-v2-textures.png)

**The color pack.** Extra skins in one pack (main color + the dark parts), each with its menu picture and with the reskin's shaders carried over, so sleeves and capes are drawn from both sides. The first round, made over v2's already darkened textures with every pixel matched on its own, came out speckled and blurry. The rebuild starts from swtorrevan's full-detail originals and judges each match on a 5-pixel median-filtered copy, so whole areas change color together without outlines along the edges. Gold + platinum with sky blue accents gets the metallic, glossy shaders and the electric aura in sky blue and gold; neon orange flame keeps neon orange's colors, burns the cape dark like the torso and gets the burning effect. After trying them in game, four stayed in the pack: deep blue, deep purple, gold + platinum with sky accents and neon orange flame.

![Color pack, first round: deep blue, deep purple, neon orange](docs/images/reskin-colors-1.png)

![Color pack, first round: gold + platinum, sky blue + gold, gold + platinum with sky blue accents](docs/images/reskin-colors-2.png)

The rebuild (neon orange itself stayed as it was):

![Color pack rebuilt: deep blue, deep purple, gold + platinum, sky blue + gold, gold + platinum with sky accents, neon orange flame](docs/images/reskin-colors-rebuilt.png)

In game (EternalJK), front and back: v2 and the four skins kept in the pack. The flames rise up the body and the cape of neon orange flame, and the sky blue and gold bolts of the electric aura crawl over gold + platinum:

![v2, deep blue, deep purple, gold + platinum with the sky aura and neon orange flame in game, from the front and the back](docs/images/reskin-ingame-front-back.jpg)

The same two effect skins with the game's dynamic glow on (`r_fbo 1` and `r_DynamicGlow 1` in the console, then `vid_restart`; EternalJK with the Vulkan renderer). The glow spreads the fire and the bolts past the outline, which is what turns them into an aura:

![Gold + platinum with the electric aura and neon orange flame in game with r_fbo 1 and r_DynamicGlow 1, from the front and the back](docs/images/reskin-ingame-glow.jpg)

## Layout: move the 3D view and the toolbar

The new **Layout** menu lets you arrange the main window the way you work:

- **Float the 3D view** pops the render out into a window of its own that you can resize and drag to another screen. Closing that window (or choosing the same item again) puts it back.
- **Dock the 3D view** on the right, left, above or below the model tree. A bar between the two can be dragged to change their sizes.
- Both **toolbars** can be dragged to any edge of the window, or left floating: the main one by its grip, the [Studio toolbar](#the-studio-pane-and-toolbar) by the dots at its start.
- **Reset layout** puts everything back (3D view on the right, toolbars on top, remembered window sizes forgotten).

All the windows added by this version (layers panel, texture view, skin and shader editors, the pk3 browser, Settings and the pick boxes) have space around their buttons and can be resized; their controls stretch with them. Sizes, positions, the dock side and the toolbars' places are remembered in `ModView_layout.ini` next to `ModViewMiniStudio.exe` (in your Documents folder if that folder can't be written to). Nothing is written to the registry for this. Delete the file to start fresh.

## Unsaved work and auto-save

Mini-Studio keeps track of work you haven't saved yet: recolor layers (until you save a layers file or export), changes in the skin editor, text in the shader editor, keys in the animation editor and wings in the Wing Clipper.

- **Closing Mini-Studio** with unsaved work asks: *Yes* saves each piece in turn (you pick where), *No* closes and throws it away, *Cancel* keeps you working. If you cancel one of the save dialogs, Mini-Studio stays open so nothing is lost.
- **Closing the skin editor** with changes asks the same way for that skin.
- **Auto-save:** every 2 minutes, and when Windows shuts down or logs off, the unsaved work is copied to a `ModView_session` folder next to `ModViewMiniStudio.exe` (in your Documents folder if that folder can't be written to). It never goes into the game folder or a pk3. For wings it remembers where your wing file and its textures are, so leave those where they were.
- **After a crash** (or if Mini-Studio was ended or Windows shut down), the next start says what was kept and for which model. *Yes* opens that model again and puts the layers, skin lines, shader text, animation keys and wings back, still marked as unsaved. *No* throws the kept work away. *Cancel* asks again next time.

A normal close always removes the auto-save, so the question only comes up when Mini-Studio did not close normally. Two copies of Mini-Studio open at once each keep their own auto-save.

## File > Settings > Extra

One optional thing that has to touch the Windows registry: an **"Open in ModView Mini-Studio"** entry in the right-click menu of `.pk3` files. It lives in its own tab so that nothing happens unless you decide to.

- **Add right-click entry**: asks first, saves a backup `.reg` file of the key's current state, then adds the entry (one key, current user only, no administrator rights needed).
- **Remove it (revert)**: removes the entry again (also backed up first).
- **Back up registry key...** and **Restore from backup...**: save the state of that key whenever you like, and put a saved state back. Restore refuses any file that mentions a registry key other than Mini-Studio's own.

Automatic backups go in a `registry_backups` folder next to `ModViewMiniStudio.exe` (or in your Documents if that folder can't be written to).

## File > Settings > Saving

The game's character menu lists a skin (`model_<name>.skin`) only when a menu picture (`icon_<name>.jpg`, `.tga` or `.png`) sits next to it; without one the skin still works from the console (`/model <model>/<name>`) but isn't in the list. Many mods leave the picture out for their main skin.

**Add missing menu pictures when saving a pk3** is on by default: every pk3 Mini-Studio writes (exports, new versions, saves into a pk3, skin editor, Frankenlab) gets a picture for each `model_` skin in it that has none, taken from the model in that skin (the recolor you are working on is paused for it, so it shows the skin as it is). Skins of another model than the one on screen, and new skins whose textures exist only in that pk3, are listed in the save report instead. Untick it here to turn it off, or untick **Menu picture** in the Export window for one export.

## File > Settings > Skeleton

Player models need the game's skeleton, `models/players/_humanoid/_humanoid.gla` (plus its `animation.cfg` and `animevents.cfg`). That is Raven's game file, so it is **not included** with Mini-Studio. Instead you can keep a copy from your own game:

- **Copy from my game** copies those three files out of your game's pk3s into a `skeletons` folder next to `ModViewMiniStudio.exe` (or in Documents). If no game folder is known yet, it asks for your `base` folder. The copy stays on your PC.
- **Open the folder** opens it, so you can also put your **own** `_humanoid.gla` / `animation.cfg` / `animevents.cfg` there (an edited skeleton, for example). **Delete the copy** removes them.
- Choose when the copy is used: **only when the game's skeleton can't be found** (the default: models look exactly as in game), or **always instead of the game's** (to try an edited skeleton).

With a copy in place, models open even from a folder that has no game around it: Open from pk3 then reads that folder on its own (stock shaders and textures from the game will be missing, but the model, its skins and its animations work).

---

## Screenshots

All taken from this build, using the stock Kyle Katarn model read straight out of the game's `assets1.pk3` (nothing unpacked).

**A model opened from a pk3**, no extracted files:

![Mini-Studio showing Kyle Katarn loaded from a pk3](docs/images/viewer-from-pk3.png)

**File > Open from pk3...** lists every model in the pk3s of your `base` folder, in three columns: the model, the pk3 it comes from and that pk3's date. Click a column title to sort by it (again to reverse it), for example by date to find the mods you added last; the filter box narrows the list. Here it is sorted by pk3:

![The Open model from pk3 dialog](docs/images/open-from-pk3.png)

**The Recolor menu:**

![The Recolor menu](docs/images/recolor-menu.png)

**The layers panel** with one Hue / Saturation layer ticked, pick mode on, and the parts of the model it is limited to:

![The Recolor layers panel](docs/images/layers-panel.png)

**Before and after**, the same layer ticked off and on:

![Kyle before and after a hue-shift layer](docs/images/before-after.png)

**The texture view** shows the flat image with the layers applied (here the legs/torso texture), updating as you edit:

![The texture view window next to the model](docs/images/texture-view.png)

**File > Settings > Extra**, the optional right-click entry for `.pk3` files, with its add / revert / backup / restore buttons:

![The Extra settings tab](docs/images/settings-extra.png)

---

## What ModView 3 already did

For reference, the features that come from Milamber's ModView 3 (see the notes in [CHANGELOG.md](CHANGELOG.md)):

- **Shader rendering**: the Quake 3 / Jedi Academy `.shader` system, including multi-stage blending, `tcMod`, `rgbGen`, `alphaGen`, environment mapping, detail stages, specular highlights and vertex deformation. Animated shaders move.
- **Dynamic glow** like the game's `r_DynamicGlow`.
- **Lightsaber blades**: glow and core, multi-blade hilts (staff and more), preset colors plus a live custom RGB picker.
- **Effects**: `animevents.cfg` handling and a subset of `.efx` particles, including saber sparks against the floor.
- **Weapons & Lightsabers dialog** to bolt weapons and sabers onto a character.
- **Per-model scene memory** (camera, animation, skin, bolted weapons) in `modview_scenes.json`.
- **Animation search** (`Ctrl+F`), an entity color picker, transparent screenshots.

### Hotkeys

| Key | Action |
|---|---|
| `Ctrl+F` | Search animations |
| `Ctrl+Q` | Toggle shader rendering |
| `Ctrl+M` | Toggle shader animation |
| `Ctrl+Y` | Toggle glow debug view |
| `Ctrl+C` | Copy a screenshot with transparent background |
| `Shift+C` | Save a transparent screenshot to a file |

### Command-line switches

| Switch | Effect |
|---|---|
| `-log` | Write debug logs next to the exe, including `shader_unhandled.txt` (shader keywords ModView couldn't handle) |
| `-changelog` | Show the "What's New" panel, which otherwise appears once after each update |

---

## Linux (and macOS) with Wine

Mini-Studio is a Windows program, but it runs under [Wine](https://www.winehq.org/). Every change is checked by starting it under Wine on Linux (the `linux-wine-check` job on GitHub).

1. Install Wine with 32-bit support, for example on Ubuntu / Debian: `sudo dpkg --add-architecture i386 && sudo apt update && sudo apt install wine wine32:i386`. Other distros: see [WineHQ](https://wiki.winehq.org/Download).
2. Unpack the release zip (`windows-x86`, the one checked under Wine) and start it: `wine ModViewMiniStudio.exe`
3. In **File > Open from pk3**, your Linux folders are on drive `Z:`. The Steam copy of Jedi Academy is usually `Z:\home\<you>\.steam\steam\steamapps\common\Jedi Academy\GameData\base`.
4. To open a pk3 straight from a terminal: `wine ModViewMiniStudio.exe "$(winepath -w /path/to/file.pk3)"`

Under Wine, the .pk3 right-click entry (Settings > Extra) is switched off because it only works in Windows Explorer, and the update check opens the release page instead of installing the update itself. Everything else, including the auto-save, skeleton copy and layout, works the same.

## Good to know

### 64-bit and 32-bit
The 64-bit version is the standard one, and it says so when it starts, until you tick **Don't remind me again**. **Help > Download the 32-bit Version...** saves the 32-bit zip where you want it (in the 32-bit version the same entry gets the 64-bit one). Both do the same things and share their settings, and updates stay with the version you use. Help > About says which one is running.

### Update check
On startup ModView asks GitHub (`api.github.com/repos/alphazuralix/modview-mini-studio/releases/latest`) whether a newer release exists. Nothing else is sent. If there is one, the prompt can download the release's zip, swap in the new `ModViewMiniStudio.exe` and restart, or just open the release page. It has a "don't remind me about this version" box (remembered in the registry, as in ModView 3). The automatic check is skipped for local `-dev` builds; Help > Check for updates works in any build. Only published GitHub releases count: plain commits to the repository are never offered.

### Mini-Studio freezes on startup unless run as administrator
Almost always an audio-overlay program (MSI / Realtek **Nahimic**, sometimes SteelSeries GG, Razer Synapse or Asus Sonic Studio) injecting its on-screen display into the OpenGL window. Add `ModViewMiniStudio.exe` to that program's exclusion list, turn its overlay off, or uninstall it.

### Broken shader files in a pk3
The shader files of all pk3s are read together. A single faulty `.shader` file (for example a missing closing brace) used to be able to swallow the shaders of every file after it. Each file is now checked on its own first, so one bad file can no longer break the rest. If a model looks wrong, start with `-log` and look at `shader_unhandled.txt`. **Studio > Check and tidy the shaders of a pk3** finds and repairs most of these faults in a pk3 for good.

---

## Known problems

[BUGS.md](BUGS.md) lists every bug fixed so far and what may still be wrong.

---

## Building from source

You need Visual Studio 2022 (or the Build Tools) with the C++ workload and **MFC**, and CMake.

```
cmake -S . -B build64 -A x64
cmake --build build64 --config Release
```

The result is `Build\ModViewMiniStudio.exe` (64-bit, MFC and the C runtime linked in statically). For the 32-bit version use `-B build32 -A Win32`; it goes to `Build32\`. New code of this project lives in `code/pk3.*`, `recolor*.*`, `pk3browser.cpp`, `regassoc.*` and `settings_ui.cpp`; more in [RECOLOR_NOTES.md](RECOLOR_NOTES.md).

---

## Credits

- **Raven Software**: the original ModView (Ste Cork, MFC help from Mike Crowns), GPL source release 2013.
- **Milamber**: ModView 3, the rendering, effects and tooling this project is built on.
- **DT85**: the earlier fork that ModView 3 started from.
- Built with the help of **Claude Code**.

Bug reports and ideas: the [Issues page](../../issues).
