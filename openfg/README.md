# OpenFG

The frame generation layer of [OpenFG](https://github.com/sky-is-green/openfg) by
sky-is-green (MIT), with AMD's FidelityFX Optical Flow (MIT). Only what the layer needs is
here: not its scaler, tools or control panel.

Stud's changes:

- `OPENFG_FILL_FPS`: generates what is missing up to a frame rate, instead of a fixed 2x, 3x or 4x.
- `OPENFG_OVERLAY`: real and generated frames per second, over the game.
- A frame with none generated before it is still kept for the next one.
- The shaders are all compiled with `glslc`.
