# ModView Mini-Studio tutorial

A step-by-step guide to everything Mini-Studio does, with five worked examples you can follow along with the game's own Kyle:

- **Worked example 1:** Kyle's shirt in vegetation green and his trousers in mustard yellow, exported as a skin the game lists in its character menu.
- **Worked example 2:** a shader that makes Kyle's belt and shoulder pads shine like metal.
- **Worked example 3:** a pulsing glow, gold sparks and green fire on his shirt, [written in plain words](#worked-example-3-a-glow-in-plain-words).
- **Worked example 4:** [wings on his back](#11-wing-clipper-flapping-wings) that beat while he runs, with an example wing to download.
- **Worked example 5:** [a new way of running](#12-the-animation-editor): leaning forward and looking around.

Examples 1 and 2 were done in Mini-Studio 2.1. Examples 3 to 5 use tools that are new in 2.2.0. The [README](README.md) has the full reference for every option; this page is the "how do I actually do it" version.

**Contents**

1. [Getting started](#1-getting-started)
2. [Finding your way around](#2-finding-your-way-around)
3. [Worked example 1: Kyle in green and mustard](#3-worked-example-1-kyle-in-green-and-mustard)
4. [Recolor layers in depth](#4-recolor-layers-in-depth)
5. [Exporting: every way to save a recolor](#5-exporting-every-way-to-save-a-recolor)
6. [The skin editor](#6-the-skin-editor)
7. [Worked example 2: a metal shader for Kyle's belt](#7-worked-example-2-a-metal-shader-for-kyles-belt)
8. [Shader tools: check and tidy, copy, fixes](#8-shader-tools-check-and-tidy-copy-fixes)
9. [Frankenlab: mixing skins](#9-frankenlab-mixing-skins)
10. [Merge pk3s](#10-merge-pk3s)
11. [Wing Clipper: flapping wings](#11-wing-clipper-flapping-wings)
12. [The animation editor](#12-the-animation-editor)
13. [Settings, auto-save and updates](#13-settings-auto-save-and-updates)
14. [When something goes wrong](#14-when-something-goes-wrong)

---

## 1. Getting started

1. Download `ModViewMiniStudio-<version>-windows-x64.zip` from the [Releases page](../../releases) and unpack it into any folder. (The `x86` one is for a 32-bit Windows, for Wine, or if you prefer it.) `ModViewMiniStudio.exe` is the whole program; there is nothing to install.
2. Start `ModViewMiniStudio.exe`. After an update, a **What's New** window lists the changes once; close it.
3. Choose **File > Open from pk3...**.
4. In **Folder to search**, put your game's `base` folder, for example `...\Jedi Academy\GameData\base`. Mini-Studio remembers it for next time.
5. Type a few letters of the model in **Filter** (for this tutorial: `kyle`). The list shows each model with the pk3 it comes from and that pk3's date; click a column title to sort by it.
6. Pick the row you want (Kyle's is the one from `assets1.pk3`) and press **Open**, or double-click it.

Other ways to open a model:

- **Drag a `.pk3`** onto `ModViewMiniStudio.exe`, or onto the open window. A pk3 with a single model (or one you opened a model from before) opens straight away; otherwise you get the list.
- **Right-click a `.pk3` in Windows Explorer > Open in ModView Mini-Studio**, once you've added that entry in **File > Settings > Extra** (see [section 13](#13-settings-auto-save-and-updates)).
- **File > Recent files** opens a pk3 you used before straight away.
- **File > Open** still opens a loose `model.glm` from disk.

A pk3 doesn't have to be in the game's `base` folder: point **Folder to search** at a downloads or mods folder, or use **Add pk3...** to put one extra pk3 on top. The shared files every player model needs (the skeleton, stock shaders and textures) still come from the game's `base`.

## 2. Finding your way around

**The 3D view**

| Mouse | What it does |
|---|---|
| Left-drag | turn the model |
| `Alt` + left-drag | move it around |
| `Z` + left-drag | roll it |
| Right-drag | zoom in and out |

**The Studio menu and toolbar.** Everything Mini-Studio adds to ModView is in the **Studio** menu, in the order the work usually goes, and on the Studio toolbar as buttons (hover one for a tooltip): **Open pk3, Layers, Texture, Pick, Export..., Skin editor, Frankenlab, Wing Clipper, Animations, Shader editor, Check shaders, Copy shaders, Shader fix, Merge pk3s, Settings**.

**The Studio pane.** The tools open as tabs in a pane to the right of the 3D view. **Pop out** at the top of the pane turns the current tool into a window of its own; **Close** closes it. **Studio > Open the tools in the Studio pane (tabs)** switches between tabs and separate windows.

**Layout.** The **Layout** menu can float the 3D view in its own window (for a second screen), dock it on any side of the model tree, or put everything back with **Reset layout...**. Both toolbars can be dragged to any edge or left floating (the Studio one by the dots at its start), and the arrows on the Studio toolbar show the buttons that don't fit. Window sizes and places are remembered in `ModView_layout.ini` next to the program.

**Skins from the model tree.** Expand the model in the tree on the left to see its skins; double-click one to put it on the model.

---

## 3. Worked example 1: Kyle in green and mustard

![Kyle before and after: tan shirt and olive trousers become vegetation green and mustard yellow](docs/images/tutorial-kyle-before-after.png)

Kyle wears a tan shirt with long sleeves, brown leather shoulder pads and gloves, olive-brown trousers and black boots. The shirt and sleeves are on one texture (`kyle_torso`), the trousers and boots on another (`kyle_legs`). The shirt's tan and the trousers' brown have almost the same hue, so colour alone can't tell them apart. The trick is to **limit each layer to the parts it should change**, and use the colour only to leave the leather, boots and gloves alone.

### Step 1: open Kyle

**File > Open from pk3...**, filter `kyle`, open the `kyle` row from `assets1.pk3` (see [section 1](#1-getting-started)). He appears in his default skin.

### Step 2: the shirt layer (vegetation green)

1. Open the layers panel: **Studio > Recolor layers...** (or **Layers** on the toolbar).
2. In the drop-down above the layer list choose **Colorize**, then press **Add**. *Colorize* paints the chosen colour on, keeping the cloth's own light and shadow.
3. **Name:** `Shirt: vegetation green`.
4. **Strength:** 100.
5. Click the **Tint color** swatch. In the Windows colour box choose a vegetation green; this tutorial used **Red 86, Green 122, Blue 48**. OK.
6. Tick **Only pixels near this color** and set that colour to the shirt's tan. Either click its swatch and enter **Red 110, Green 89, Blue 67**, or use pick mode: tick **Pick mode: click the model to select**, choose **Color**, and left-click on the shirt. Untick pick mode afterwards.
7. **Tolerance** 35, **Feather** 40, **Smooth** 3. Leave **From** at 0 and **To** at 100.
8. Under **Surfaces**, tick every part that wears the shirt: `torso`, `torso_l_shoulder`, `torso_r_shoulder`, `hips_torso`, `r_arm`, `l_arm`, `r_hand_wrist`, `l_hand_wrist`. Each line shows the texture the part wears in brackets, which tells you these are the `kyle_torso` parts. (Pick mode with **Surface** chosen adds the part you click instead.)

The shirt and sleeves turn green as you go. The leather shoulder pads and gloves stay brown: they are on other textures and other colours.

![The shirt layer's settings](docs/images/tutorial-layer-shirt.png)

> **About the collar:** at Tolerance 35 the grey collar of his undershirt turns green as well, because that grey counts as close to the tan. Lowering Tolerance keeps it grey, but around 15 the layer starts missing parts of the shirt. Keeping 35 and a green collar looks fine.

### Step 3: the trousers layer (mustard yellow)

The trousers are very dark (about 18% brightness). Colorize keeps that brightness, so it would give a dark olive, not mustard. **Replace color** is the right tool here: it moves one picked colour to another *including its brightness* (up to three times brighter), and keeps the shading.

1. Choose **Replace color** in the drop-down and press **Add**.
2. **Name:** `Trousers: mustard yellow`.
3. **Replace with color:** click it and enter **Red 214, Green 166, Blue 38**.
4. **Color to replace (picked or clicked):** the trousers' brown. Click its swatch and enter **Red 47, Green 33, Blue 18**, or use pick mode with **Color** and click the trousers.
5. **Tolerance** 35, **Feather** 40, **Smooth** 3.
6. **Surfaces:** tick `hips`, `r_leg` and `l_leg` (the `kyle_legs` parts).

The trousers turn mustard; the black boots on the same texture don't, because their dark grey isn't near the brown.

![The trousers layer's settings](docs/images/tutorial-layer-trousers.png)

### Step 4: check it on the flat texture (optional)

**Studio > Texture view...** shows the texture flat. Choose `kyle_torso` or `kyle_legs` in its drop-down, tick **With layers** to see the recolor, **UV outline** to see where the selected layer's parts sit on the picture, and **Dim outside** to darken everything the layer doesn't touch. A cross marks where you last clicked on the model.

### Step 5: save the layers

Press **Save layers** in the panel (or **Studio > Save layers...**) and keep the `.mvrecolor` file. **Load layers** brings it back later, also on another model with the same textures.

### Step 6: export it as a skin

1. Turn Kyle the way you want his menu picture to look; it is taken from the 3D view.
2. Press **Export...** (panel, toolbar or **Studio > Export recolor...**).
3. **New skin name:** `greenmustard` (letters, digits and `_`).
4. **What to make:** *An extra skin of this character*. For the game's own models only the first two choices can be used, because Mini-Studio never changes the game's archives.
5. Leave **Menu picture** and **Keep the recolor layers in the pk3** ticked.
6. **Save as** suggests `kyle_greenmustard.pk3` in your `base` folder. Press **Export**.

![The Export window for the green and mustard skin](docs/images/tutorial-export.png)

In game, pick `greenmustard` under Kyle in the character menu, or type `/model kyle/greenmustard` in the console. The pk3 only holds the new textures, shader copies, the skin and its picture, so it is small and needs nothing but the game.

---

## 4. Recolor layers in depth

Layers work like a photo editor's adjustment layers: they change the textures *as the model is shown*, from top to bottom of the list. The files on disk are never touched; only an export writes anything.

**The four kinds**

| Kind | What it does | Its controls |
|---|---|---|
| **Hue / Saturation** | shifts the colours | Hue, Saturation, Brightness |
| **Colorize** | paints one colour on, keeping light and shadow | Tint color, Strength |
| **Replace color** | moves one picked colour to another, brightness included | Replace with color, Color to replace |
| **Brightness / Contrast** | lighter, darker, punchier | Brightness, Contrast |

**Controls every layer has**

- **Name**, and the tick box in the list that switches the layer on and off.
- **Opacity:** how strongly the layer applies.
- **Add / Delete / Up / Down / Copy:** manage the list. Order matters: a later layer sees what the earlier ones made.

**Limiting a layer.** With nothing limited, a layer changes the whole model. Narrow it down with any mix of:

- **Only pixels near this color** (Replace color always works this way) with **Tolerance** (how far from the colour still counts) and **Feather** (how softly the edge fades).
- **Only pixels this bright:** **From** and **To**, 0 = black, 100 = white. Handy for "only the dark parts" or "only the highlights", whatever their colour.
- **Smooth** (0 to 8): judges the colour and brightness match on a smoothed copy of the texture, so noisy JPG textures change in clean areas instead of speckles. Edges stay sharp. 2 to 5 suits most skins.
- **Surfaces:** tick parts to limit the layer to them; none ticked means the whole model.

**Pick mode.** Tick **Pick mode: click the model to select** (or **Pick** on the toolbar, or **Studio > Pick mode**), choose **Surface**, **Color** or **Both**, and left-click the model. The status line under it says what you clicked. Right-drag still zooms while pick mode is on.

**Unsaved layers** are protected: closing Mini-Studio asks first, and an auto-save keeps them if it crashes (see [section 13](#13-settings-auto-save-and-updates)).

## 5. Exporting: every way to save a recolor

**Studio > Export recolor...** turns the layers into files the game uses. **What to make:**

1. **An extra skin of this character:** a small pk3 next to the original (`<original>_<skin>.pk3`) with the recolored textures, copies of the model's shaders, the skin file and its menu picture. The original pk3 must stay installed.
2. **A new separate character:** a renamed copy (`models/players/<new name>/`) with the model, every texture, shaders and sounds, plus red and blue team skins. It works on its own.
3. **A new version of the original pk3** (`_v2`, `_v3` ...): everything of the original plus the new skin. The old pk3 moves to `GameData\ministudio_backups` so the game doesn't load both.
4. **Into the original pk3 itself:** after a warning, with a backup copy in `ministudio_backups`. Players with the old copy may get a mismatch on servers that check files, so the new version is the safer way.
5. **Bake it into the pk3's own textures:** a new pk3 whose existing textures carry the recolor, so every skin and part skin of the model gets it. Only layers not limited to surfaces are used.

Choices 3 to 5 are only offered for models from a mod's pk3, never for the game's own archives.

**Options**

- **Menu picture:** taken from the 3D view as it is now. The game's character menu only lists a skin that has one.
- **Keep the recolor layers in the pk3:** to reopen and tweak them later.
- **Metallic, glossy look:** a chrome reflection and a strong shine on the recolored parts.
- **Effect:** *Burning* (flames rising over the body, a flickering outline, a pulsing glow) or *Electric aura* (bolts in two colours crawling over the body, two glowing outlines). The two colour buttons next to it set the colours. Effects show only in game, and their glow spreads past the outline only with `r_DynamicGlow 1` (the Vulkan renderer also needs `r_fbo 1`, then `vid_restart`).
- **Skin packs:** point **Save as** at a pk3 that already exists (with the extra-skin choice) and Mini-Studio offers to **add** the new skin to it, so several looks go into one pack.

Names the game uses by itself (`default`, `red`, `blue`) are refused, so your original skin is never replaced by accident.

---

## 6. The skin editor

**Studio > Skin editor / optimizer...** (toolbar **Skin editor**) shows a `.skin` file as a table: each line is a **Surface** and the **Texture or shader** it wears, with a **Check** column (ok, texture missing ...). Changes show on the model at once and are only written when you save.

![The skin editor with Kyle's default skin](docs/images/tutorial-skin-editor.png)

**Changing lines**

1. Pick the file in **Skin file** (**New skin...** starts an empty one, **Reload** throws away changes).
2. Select one or more lines.
3. Type a path in **Texture or shader for the selected line(s)**, or press **Textures...** or **Shaders...** to pick from what the model's pk3s have, then **Apply to line(s)**.
4. **Hide (\*off)** switches a part off (a hood, a cape); **Add missing surfaces** adds lines for parts the file doesn't mention; **Delete line(s)** removes lines.

**Optimize this skin.** Tick what you want and press **Optimize now**:
- **Fix stray lines, spaces, slashes**
- **Remove duplicate lines**
- **Remove lines for surfaces the model lacks**
- **Sort in model order**
- **Drop lines whose texture is missing** (off by default)

The status line says how many of each were done. A single word on a skin's first line is treated as a name tag, which some skins carry for model browsers. It is kept, and saved as `name,*off` so the game doesn't misread the rest of the file (see [section 14](#14-when-something-goes-wrong)).

**Multiplayer character menu**
- **Check why it may not show...** lists what would keep the model out of the menu: no `model_default.skin`, skins without a menu picture, a folder name with a space, a missing `sounds.cfg`, missing textures, a name tag in the bare form. It offers to fix what it can, with menu pictures taken in each skin's own look.
- **Make this the default skin...** saves the table as `model_default.skin`, with a menu picture if there isn't one.
- **New menu entry...** saves the table as a new `model_<name>.skin` with its own menu picture, taken from the model as it looks now.

**Save skin...** writes the file. When saving into a new pk3 you're offered a **complete pack** that works on its own: it adds the model, the textures and shader files the skin needs from the mod it belongs to.

---

## 7. Worked example 2: a metal shader for Kyle's belt

A shader is a recipe for drawing a texture: shine, chrome, glow, see-through, both sides. Here Kyle's belt, shoulder pads and collar (they share one texture, `kyle_extras`) get a chrome reflection and a specular shine.

1. With Kyle open, choose **Studio > Shader maker / editor...** (toolbar **Shader editor**).
2. **Shader name:** `models/players/kyle/kyle_belt_metal`. Shaders for a player model usually live under its folder; the name is what a skin line will point at.
3. **Base texture:** `models/players/kyle/kyle_extras`, or **Browse...** to pick it. **Load existing shader...** would instead open one the model already has, to edit it.
4. Tick **Specular highlights** and put the base texture in its box too (`models/players/kyle/kyle_extras`). With the box empty, this option adds nothing.
5. Tick **Chrome / shiny reflection**. Its box already says `gfx/effects/chr_inv`, the game's own chrome picture, which every player has.
6. Press **Build the text from the form**. If the text box already holds a shader, you're asked whether to add the new one after it (**Yes**) or replace the text (**No**).
7. In **Tick the surfaces that should use it**, tick `hips_belt`. Add `torso_shoulder_pad` and `torso_collar` too if you want the whole leather set to shine; they use the same texture.
8. Press **Try it on the model**. The skin editor opens by itself with those lines pointing at `kyle_belt_metal`, and the model shows the new look. The status line says how many surfaces use it.

![The shader editor with the metal shader built](docs/images/tutorial-shader-editor.png)

The text it builds:

```
models/players/kyle/kyle_belt_metal
{
	{
		map models/players/kyle/kyle_extras
		rgbGen lightingDiffuse
	}
	{
		map gfx/effects/chr_inv
		blendFunc GL_DST_COLOR GL_SRC_COLOR
		tcGen environment
	}
	{
		map models/players/kyle/kyle_extras
		blendFunc GL_SRC_ALPHA GL_ONE
		detail
		alphaGen lightingSpecular
	}
}
```

![Before and after the metal shader](docs/images/tutorial-shader-before-after.png)

The change is gentle in the 3D view; in game, with the level's light moving over it, the reflection is easier to see.

**Saving.** **Save shader...** writes it into a `.shader` file in a pk3. The skin lines that use it live in the skin editor's table until you press **Save skin...** there; a skin saved into a new pk3 takes the shaders it uses along with it.

**The other options**

| Option | Shader text it adds | Use it for |
|---|---|---|
| **Show both sides (cull none)** | `cull none` | capes, sleeves, hair cards that vanish from behind |
| **Cut out transparent pixels (alphaFunc GE128)** | `alphaFunc GE128` | lace, fur, holes, from a texture with transparency |
| **Smooth see-through (alpha blend)** | `blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA` | glass, visors, soft see-through cloth |
| **Glow** + a glow texture | an additive stage with `glow` | lights, eyes, runes: a picture that is black except for what should glow |
| **Pulse the glow** | `rgbGen wave sin ...` | a slow breathing glow |
| **Scroll the glow** x / y | `tcMod scroll x y` | energy running along a pattern |

You can also write or change the text by hand. **Check & tidy...** checks it (see the next section), and **Shader to apply** chooses which shader of the text **Try it on the model** uses, if the text holds several.

### Worked example 3: a glow in plain words

You don't have to know the shader language. Write what you want, and Mini-Studio writes the shader. Here Kyle's shirt gets a blue glow that pulses.

1. With Kyle open, choose **Studio > Shader maker / editor...**. The **Base texture** is already his torso, `models/players/kyle/kyle_torso`; that is the shirt.
2. **Shader name:** `models/players/kyle/kyle_torso_aura`.
3. In **Say it in words** write `blue glow around the body, slow pulse`.
4. Press **Turn into a shader**. The shader text appears below, with a comment above each part, and the line at the bottom says how your words were read: *Understood: glow around the body: blue, pulsing.* Words it doesn't know are listed there too, so you can say it differently.
5. The parts of Kyle that wear the shirt's texture are ticked already. Press **Try it on the model**.
6. Not what you wanted? Go back to the shader editor, change the words and press both buttons again. Your own changes to the shader text are never replaced without a question.
7. To keep it, press **Save skin...** in the skin editor, which opened by itself. A skin saved into a new pk3 takes the shader and the pictures for the glow along.

![The shader editor with a shader made from words](docs/images/tutorial-shader-words.png)

The same steps with other words:

![Kyle as he is, with a blue glow, with gold sparks and with green fire](docs/images/tutorial-shader-words-looks.png)

| Write | You get |
|---|---|
| `blue glow around the body, slow pulse` | light around the edges that comes and goes |
| `gold electric sparks, fast` | bolts running over the cloth |
| `green fire, soft` | flames rising over it; `soft` keeps them see-through |
| `shiny metal` | highlights and a reflection |
| `tint dark red, and a faint red outline` | another colour, with a thin edge of light |
| `see-through 40%, both sides` | glass or a ghost |
| `ripple, slow` | the cloth itself moves a little |

**How to say it**

- One effect per line, or separated by commas. Words after an effect describe it: `glow around the body, blue, slow pulse`.
- **Colours:** names (`sky`, `gold`, `dark purple`, `neon pink`) or a code like `#ff8800`.
- **Strength:** `faint`, `soft`, `medium`, `strong`, or a percentage. **Speed:** `slow`, `fast`, `very fast`.
- `no glow` takes an effect out again.
- **Words I know...** shows the whole list. It is a fixed list, not a chatbot: anything outside it has to be written as shader text.

Glows need the game's glow setting: `r_DynamicGlow 1` (Vulkan renderer: also `r_fbo 1`), then `vid_restart`.

---

## 8. Shader tools: check and tidy, copy, fixes

### Check and tidy the shaders of a pk3

**Studio > Check and tidy the shaders of a pk3...** (toolbar **Check shaders**) reads every `.shader` file in a pk3 you pick and repairs what would trip the game:
- missing or extra braces and stray text between shaders;
- shaders defined twice (the game only uses one);
- a tidy, consistent layout;
- images the shaders use that don't exist, and unknown keywords (with a "did you mean ...").

A **Shader check** window shows **Before** and **After (what will be saved)**. **Save the tidy files...** asks how to save: as a new version of the pk3, into the pk3 with a backup, or as a small add-on pk3. In the shader editor, **Check & tidy...** does the same for the text in its box, and **Use the tidy text** puts the result back.

### Copy shaders from another pk3

**Studio > Copy shaders from another pk3...** (toolbar **Copy shaders**):
1. Pick the pk3 to copy from. Its shaders are listed, with a **Filter**.
2. Tick the ones you want. Leave **Also copy the images these shaders use** ticked so they work without the other mod.
3. **Copy...** and choose how to save them into your model's pk3.

When a shader's name is already used in yours, you're asked each time: **Keep mine**, **Replace mine** or **Add theirs renamed**. Tick **Same answer for the other clashes** to stop the questions.

### Shader fixes

Many mods built on the same model share its mesh, and some of them forget the shader that makes their sleeves and capes draw from both sides. **Studio > Shader fixes...** (toolbar **Shader fix**) learns such a fix once and applies it everywhere:

1. **Add from shader...**: pick a `.shader` file you trust, from a mod whose sleeves and capes look right. It becomes a fix for that mesh. An example is the "swtorrevan shader fix", for models based on swtorrevan.
2. Select the fix and press **Find models that need it**. It lists every model on that mesh, found by the part names their skins use, whose textures have no shader. Tick **also ones whose shader differs** to list models with a different shader too.
3. Untick any you want to leave alone and press **Fix the ticked models**.

The fixes go into one add-on, `zzz_ministudio_shaderfixes.pk3` in the game folder; your pk3s aren't changed. Delete that file to undo. Exports also use a matching fix for parts that have no shader of their own.

---

## 9. Frankenlab: mixing skins

**Studio > Frankenlab (mix skins)...** builds a new skin out of the skins you have: of this model, or of other models on the same mesh.

1. **1. Whole parts:** choose a **Head:**, **Torso:** and **Legs:** from the lists (each entry says which model and skin it comes from) and press **Apply**.
2. **2. Single surfaces:** select one or more parts in the list, choose a source in the drop-down under it, and press **Take from it**. **Hide** and **Show** switch parts off and on; **All** selects every part.
3. The model shows the mix live.
4. **3. New skin name:** type it and press **Save as a new skin...**. Textures and shaders that come from other mods are copied in, so the skin doesn't need them installed. A menu picture is made too.

**Start over** goes back to the skin you started from.

## 10. Merge pk3s

**Studio > Merge pk3s (no overwrites)...** (toolbar **Merge pk3s**) puts several pk3s into one, for example a handful of recolor exports of the same character.

1. **Add...** the pk3s (several at once is fine) and put them in order with **Up** and **Down**. The first one keeps its names.
2. **Rename pattern:** how clashing files get new names. The default `{name}_{n}` gives `cape_2`, `cape_3` ...; `{pk3}` puts in the name of the pk3 the file came from.
3. **Save as:** the merged pk3.
4. Leave **Move the merged pk3s to ministudio_backups afterwards** ticked, so the game doesn't load everything twice.
5. Press **Merge...**. A summary shows what will be renamed before anything is written.

What happens to clashes:
- Same name and same contents: kept once.
- Same name, different contents: the later file is renamed, and its pk3's skins and shaders are changed to point at the new name, so every skin still looks as it did. A skin moves together with its menu picture and its layers file.
- A shader name two pk3s define differently is renamed in the later one.
- Files the game finds by their exact name (`model.glm`, `animation.cfg`, sounds) keep the first pk3's copy; the report lists the rest.

> Don't merge by moving files between folders in a zip tool: the skins and shaders inside still point at the old folder, and a folder without its `model.glm` shows up as a grey model in game.

---

## 11. Wing Clipper: flapping wings

The Wing Clipper puts a wing model on a character and makes it beat. The result is a new character of its own; the original isn't changed.

### Worked example 4: wings for Kyle

![Kyle running with wings, at three moments of the beat](docs/images/tutorial-wings-run.png)

**What you need:** a wing model with its texture. For this example, download [example_wing.zip](docs/examples/example_wing.zip) and unpack it, for example into `D:\wings`. It holds one feathered wing (`example_wing.obj`), its texture and a small file that connects the two.

1. Open Kyle, then **Studio > Wing Clipper** (or **Wing Clipper** on the toolbar).
2. **Open a file...** and choose `example_wing.obj`. The texture is found by itself, because it lies next to the model.
3. Kyle has two wings right away. Mini-Studio noticed two things and ticked them for you: **The file has one wing: make the other**, and **Lying down? Stand them up (Y is up)**, because most 3D programs save models that way.
4. Turn Kyle around (drag with the left mouse button) so you see his back, and set where they sit:
   - **Size:** 0.85
   - **Lower / higher:** +6, so they grow from between the shoulder blades
   - **Fold back:** +25, so they point away from his arms
5. Tick **Run (to watch it)**. Kyle runs and the wings beat. Try the four sliders of the beat:
   - **Beats per second:** how fast. Big wings look heavier when they beat slowly.
   - **Up and down** and **Forward and back:** how far they travel.
   - **Soft tips:** how much the tips trail behind the rest.
6. Leave the name `kyle_wings`, or type your own, and press **Save as a new character...**, then **Save**.
7. In the game, type `/model kyle_wings` in the console or pick it in the character menu.

![The Wing Clipper with the example wing on Kyle](docs/images/tutorial-wing-clipper.png)

### With your own wings

- **Which files:** `.obj`, `.glm` or `.md3`. From Blender: **File > Export > Wavefront (.obj)**. **From a pk3...** takes wings from a mod you have; only use models you are allowed to use.
- **No texture found?** Select the part in the list and press **Texture...**.
- **Look** decides how a part is drawn: **Feathers (cut out)** makes the transparent parts of the texture holes, **See-through** is for thin skin or energy, **Glowing** for light.
- **Facing the wrong way?** **Swap front and back**, or **Turn by 90 degrees** until they are right.
- **A part you don't want** (a stand, a second pair): untick it in the list.
- **Too far from the back, or a hole in the middle?** **Closer / farther** and **Gap between them**. **Sliders back** puts every slider back to the start.

### Good to know

- The beat plays while running, walking and fighting. Standing poses are too short for a whole beat, so there the wings only ripple; untick **Ripple a little when standing** to keep them still.
- A character can show at most 128 parts. The line above the name tells you when a wing model is too much.
- Other players only see the wings if they have your pk3 too.
- The wings are gone if you close without saving. Mini-Studio asks first, but the auto-save doesn't keep them.

---

## 12. The animation editor

It changes how one character moves: pick an animation, bend a body part, and the change is blended in. This is a first version: it changes animations the game already has, and can't make new ones or make them longer.

**The idea in one line:** a *key* says "at this frame, this body part is turned like this". One key changes the whole animation. With several, the movement glides from one to the next.

### Worked example 5: Kyle runs leaning forward and looks around

![The original run, the chest bent forward, and the head turned to both sides](docs/images/tutorial-animation-run.png)

**The lean (one key)**

1. Open Kyle, then **Studio > Animation editor** (or **Animations** on the toolbar).
2. **Pick another...**, type `BOTH_RUN1` and choose it. It has 26 frames.
3. **Body part:** *Chest*.
4. Move **Bend forward / back** to +25. A line appears under **Keys in this animation**, and Kyle leans forward in every frame, because it is the only key of his chest.
5. Tick **Play** to watch it, and **Show the original for comparison** to switch back and forth.

![The animation editor with the first key](docs/images/tutorial-animation-editor.png)

**Looking around (four keys)**

6. Untick **Play**. **Body part:** *Head*.
7. Set these four keys: move the **Frame** slider to the frame, then **Turn left / right** to the value.

   | Frame | Turn left / right |
   |---|---|
   | 7 | +40 |
   | 20 | -40 |
   | 1 | 0 |
   | 26 | 0 |

   Frames 1 and 26 are the same on purpose: the run starts over after the last frame, and the head would jump if they differed. At a frame where the slider shows another value already, move it to 0.
8. **Play** it again. He looks to one side, then to the other, without a jump.

**Into the game**

9. **Put it in the game...**, then **Save**. That writes a small pk3 for Kyle only; every other character runs as before.
10. **Save work...** keeps the keys in a `.msanim` file, so you can go on later with **Open work...**.

### Which animation do I need?

| In the game | Animation |
|---|---|
| running without a saber in hand | `BOTH_RUN1` |
| running with two sabers | `BOTH_RUN_DUAL` |
| walking | `BOTH_WALK1` |
| standing | `BOTH_STAND1` |

The game uses other animations for each weapon and saber style, so change those too if you want the same look everywhere. Type a part of a name in **Pick another...** to find them.

### Good to know

- **Delete key** removes the selected key, **Back to normal at this frame** sets a key without any change, and **Delete all** starts over.
- *Everything* and *Hips* move the whole body, *Chest* and *Neck* everything above them, an upper arm the whole arm.
- When hits land and how high a jump goes is decided by the game. Changing the pose doesn't change that.
- Other players only see the new movement if they have your pk3 too.
- Unsaved keys are in the auto-save, so they come back after a crash.

---

## 13. Settings, auto-save and updates

**File > Settings...** has four tabs:

- **Extra:** **Add right-click entry** puts *Open in ModView Mini-Studio* on the right-click menu of `.pk3` files in Windows Explorer (on Windows 11 under *Show more options*). It changes one registry key of your own user and saves a backup first. **Remove it (revert)**, **Back up registry key...** and **Restore from backup...** undo or keep copies. Under Wine on Linux this tab explains how to open pk3s from a file manager instead.
- **Skeleton:** player models need the game's `_humanoid.gla`. **Copy from my game** keeps a copy next to the program, so models still open when no game folder is found. Choose whether the copy is used **only when the game's skeleton can't be found** or **always** (to try an edited skeleton). **Delete the copy** and **Open the folder** manage it. The file is Raven's, so it is never shipped with the program.
- **Saving:** **Add missing menu pictures when saving a pk3** (on by default). Every pk3 Mini-Studio writes gets a picture for each skin in it that has none, taken from the model in that skin, so the skin shows in the character menu.
- **Toolbar:** **Icons instead of names on the Studio toolbar** (off by default) makes it much shorter. Point at an icon to see its name.

**Unsaved work and auto-save.** Closing Mini-Studio with unsaved layers, skin changes, shader text, animation keys or wings asks: **Yes** saves each piece in turn, **No** throws it away, **Cancel** keeps you working. Every 2 minutes the unsaved work is also copied to `ModView_session` next to the program; after a crash, the next start offers to bring it back.

**64-bit or 32-bit.** The 64-bit version tells you what it is when it starts; tick **Don't remind me again** to stop that. **Help > Download the 32-bit Version...** gets the other version: pick where to save the zip, unpack it into a folder of its own and start it there. Both share their settings.

**Updates.** **Help > Check for updates** looks for a newer release on GitHub. If one is found, it can download it and replace the program for you. The new version is put in place when Mini-Studio closes, and a message says so if that didn't work. Under Wine it opens the release page instead, for a manual download.

## 14. When something goes wrong

| What you see | Why, and what to do |
|---|---|
| A model opens but nothing is drawn | Older versions remembered a tool's temporary skin for the model and put it back next time. Fixed in 2.1.1; with an older version, double-click one of its skins in the model tree on the left. |
| The skin is grey and untextured in game | Usually a lone word on the first line of the `.skin` file (a name tag): the game reads it as a part name and shifts every line after it. Open the skin in the skin editor and save it; the tag is written as `name,*off`. Other causes: skin lines pointing at a folder the textures aren't in, or a model folder without `model.glm`. |
| A skin doesn't appear in the character menu | It needs `icon_<name>.jpg` next to `model_<name>.skin`. Run **Check why it may not show...** in the skin editor, or save the pk3 again with menu pictures on (Settings > Saving). |
| Sleeves or capes vanish from some angles | Their shader lacks `cull none`. Use **Show both sides** in the shader editor, or a [shader fix](#shader-fixes) for the whole mesh. |
| Burning or Electric aura looks flat in game | Turn on the game's glow: `r_DynamicGlow 1` (Vulkan renderer: also `r_fbo 1`), then `vid_restart`. |
| White textures everywhere | The game's `base` folder isn't being read: point **File > Open from pk3...** at it, or open the model from a folder next to it. |
| Pressing **Custom** in the game's character menu shows another species | The game's menu only carries your model over when it is a custom head/torso/legs combination. Pick the model in Custom's own list once and Apply; after that Custom opens on it. |
