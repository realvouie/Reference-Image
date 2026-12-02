# RefImage

Import any image into the level editor and **trace over it**. The image sits in the level itself, so it pans and zooms with the camera while you build on top of it.

## How to use
1. Open a level in the editor and tap the **picture button** in the top right (next to pause and settings).
2. Hit **Import** and pick a PNG, JPG or WebP.
3. Adjust it:
   * **Opacity**, **Scale**, **Rotation**: tap **-** / **+**, or type an exact value in the box
   * **Position**: type exact X / Y coordinates in blocks
   * **Move**: hides the menu so you can drag the image anywhere on screen. The bar at the top has nudge arrows, a step size (1 unit to 1 block), scale buttons and **Done**. Arrow keys nudge too; hold Shift to move a whole block.
   * **Center** / **Fit**: snap it to the middle of your view, or fit it to the screen
   * **Flip X** / **Flip Y**, and **Reset** to undo rotation, flips and opacity
   * **Visible**: hide it without removing it. Or press **Ctrl+Alt+R** in the editor to show/hide it (change the key in the mod settings)
   * **Above objects**: put it in front of your blocks instead of behind them

## Auto Trace
Tap **Auto Trace** to build the image's outlines out of real objects, outlines only, never filled in.
* **Style**: *Stretched lines* follows each line with a few long, rotated objects (smooth and low object count, like line-art tools). *Squares* places one small square per spot (pixel-art look).
* **Trace**: *Edges* for photos and art, *Shapes* for the border of solid logos, *Strokes* for the middle of drawn lines (sketches, line art)
* **Line width**: 1/16 block up to 1 block
* **Sensitivity**: higher picks up fainter lines
* **Smoothing**: higher uses fewer, longer pieces; lower follows every curve closely
* A green preview shows exactly what will be placed before you press **Place**
* Everything placed is one undo step (Ctrl+Z) and gets selected, so you can recolor or move it right away
* **Put in a new group** (on by default) puts the whole trace in its own group ID, so you can select it again later

## Updates
RefImage checks GitHub for a newer version when you start the game, downloads it in the background and asks you to restart. You can turn this off in the mod's settings (**Auto Update**).

## Good to know
* Each level remembers its own reference image and where you placed it. It's matched by level name, so if you rename a level, import the image again.
* A scale of **1.00** means one image pixel = one editor unit, so a 30px tile in the image lines up with one block.
* If you edit the image file and import it again at the same size, your alignment is kept.
* The image is only visible to you. It isn't saved into the level and won't be uploaded.
