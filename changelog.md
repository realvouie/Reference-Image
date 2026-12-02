# v1.6.0
* Works on every device: Windows, Mac, Android and iPhone builds are now included
* Imported images are copied into the mod's own folder, so the reference keeps working if the original file is moved or deleted (phones often hand out temporary files)

# v1.5.0
* New keyboard shortcut to show/hide the reference image in the editor (Ctrl+Alt+R by default, changeable in settings)
* Auto Trace can put everything it places into a new group, so the trace is easy to select again
* Auto Trace no longer freezes the game while reading a big image
* Fit now accounts for rotation, so rotated images fit on screen

# v1.4.1
* Your image's position and settings are now saved to disk right away, so a game crash no longer loses them
* Auto-update skips releases that don't include a build for your platform (so a Windows-only release can't break the mod on Android or Mac)
* Auto Trace uses much less memory on very large images

# v1.4.0
* Auto-update: checks GitHub for a new release on startup, downloads it in the background and shows a restart popup on the main menu (can be turned off in settings)

# v1.3.0
* Auto Trace can now build lines from stretched, rotated objects that follow the image (far fewer objects, smooth curves)
* New Strokes trace mode for sketches and line art (traces the middle of each line instead of both sides)
* New Smoothing setting and 1/16 block line width

# v1.2.0
* New Auto Trace: places squares along the image's outlines (Edges or Shapes mode), with a live preview, size and sensitivity controls, one-step undo

# v1.1.0
* New Move mode: drag the image anywhere, with nudge arrows, step size, scale buttons and arrow-key nudging
* Opacity, scale and rotation now use - / + buttons and typed values instead of sliders
* New Position row (X / Y in blocks) and Reset button
* Rebuilt the settings panel layout

# v1.0.0
* Initial release: import a reference image in the editor, with opacity, scale, rotation, flip, move, fit and per-level saving.
