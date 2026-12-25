# ModView fork: pk3 reading + recolor layers

Fork of Milamber0/ModView (GPL v2, free - do not sell). Added:

## Reading inside .pk3 (no unpacking)
* All pk3 files in the game's `base` folder are indexed when a model is opened from a path containing `base`.
  Loose files win over pk3 contents; among pk3s the later name (alphabetical) wins, like the game.
* **File > Open from pk3...** lists every .glm in the pk3s of a `base` folder (filter box, "Add pk3..." mounts an
  extra pk3 on top, e.g. a recolor you just exported). Double-click a pk3 or start `ModViewMiniStudio.exe some.pk3` to get the same dialog.
* File menu also has "Add/Remove 'Open in ModView' to the .pk3 right-click menu" (current user only, HKCU).
* Shader files are brace-balanced per file before being joined, so one broken .shader inside a pk3 cannot
  swallow the shaders of other files.

## Recolor menu
* **Layers panel**: list with checkboxes (tick/untick = live on the model), Add/Delete/Up/Down/Copy. Layer types:
  Hue/Saturation/Brightness, Colorize, Replace color, Brightness/Contrast. Each has opacity, optional color-range
  limit (color + tolerance + feather) and optional surface limit (tick surfaces; none ticked = whole model).
* **Pick mode**: tick it and LEFT-click the model. Surface / Color / Both decides whether the clicked surface and/or
  the clicked texel color go into the selected layer. Right/middle mouse still orbit/zoom.
* **Texture view**: flat texture of any model texture, with or without layers, UV outline of the layer's surfaces,
  "dim outside" to show what the layer covers, and a cross where you last clicked.
* **Save/Load layers** (`.mvrecolor` text files).
* **Export recolor to pk3**: writes a NEW pk3 (default `zzz_<model>_<name>.pk3`, dialog opens in base):
  TGA of every changed texture, copied+renamed shader blocks (specular/glow kept) pointing at them, a
  `model_<name>.skin`, and the layer file. The source pk3 is never modified.
  Nothing is baked into the original textures; layers are applied on a copy when uploading to OpenGL.

## Build
VS 2022 Build Tools (C++, MFC), CMake: `cmake -S . -B build64 -A x64` / `cmake --build build64 --config Release` -> `Build\ModViewMiniStudio.exe`.
New sources: code/pk3.*, recolor.*, recolor_ui.*, recolor_export.cpp, pk3browser.cpp.
