# The headset app: what there is, and what comes next

An audit of the Quest build against a wish list of 13 phases, 2026-12-23, and the order the rest is done in. Nothing
below has been measured on a headset: what says "tested" was tested on a PC.

## How it works now

Native Android with OpenXR, no engine. The radio, decoder, menu and DVR are fpvDROID's. `Screen` draws both eyes' pictures
side by side into one Android-surface swapchain (3840 x 1080), and the headset's compositor shows each eye its half as a
layer of its own (`native/quest/xr_screen.cpp`). No frame is copied or queued on the way: the compositor takes the newest
buffer at each refresh and reprojects it by itself, which adds nothing to the video's own delay. A picture waits for the
next refresh, half a refresh on average (4 ms at 120 Hz).

| Phase | There already | This stage | Later |
|---|---|---|---|
| 2 Screen | size, distance, place, aspect, fit/stretch/crop | presets, fine steps, curve, width and height, edge mask, corner darkening | |
| 3 Eyes | each eye drawn by itself | each eye's place and size, two test patterns, brightness, contrast, black, gamma, color | a guided setup |
| 4 Head | fixed to the head (default), in the room | center by button, controller (B) or menu | adjustable follow |
| 5 Refresh | follows the video's rate, from what the headset offers; latency measured | | choosing it, a performance panel |
| 6 Controls | hands (can be turned off), menu, A records | B centers, controls listed | sliders by thumbstick |
| 7 Flight | menu off the picture, info None / Minimal / Full, screen kept on | | a flight lock |
| 8 Surroundings | black, passthrough | black is the default | passthrough dimming |
| 9 Headset | battery and heat over the picture, adapter let go when suspended and reopened after | | a status page, heat warning that sheds effects |
| 10 USB | connection words, USB 2 to 3 switch, reconnect and recovery, settings kept | | hub notes, once tried |
| 11 Profiles | | one Custom beside the presets | named profiles |
| 12 Menu | large rows, one tab | the View tab in sections | |
| 13 On a headset | | | all of it |

## Optimization pass, 2026-12-23

- **One picture for both eyes.** Without 3D or the Eyes pattern the two halves were the same picture, drawn twice at
  every pass (up to once a refresh with Vsync off). The left half alone is drawn now and shown to both eyes, one layer
  in place of two (`render/eye_share.h`). On a PC's software renderer a pass takes 68 ms in place of 140. Simple 3D still
  draws both.
- With passthrough off the picture's layer is opaque: the compositor has nothing to blend under it.
- With hand gestures off the right hand is not read; the head's place is read only while a hand is in view.
- Looked at and left: the APK is a release build with the DSP at `-O3`; the info over the picture is redrawn only as its
  figures change; no copy of a frame can be saved without holding the decoder up.
- Needs a headset to measure: when in a refresh the compositor takes the newest buffer. Presents timed to that could
  take up to a refresh off the delay of a strip; guessed wrong they would add one.

## Order

1. **Screen, eyes, comfort, center** (this stage).
2. **A first session on a headset**: does it run, is the picture right in both eyes, does the menu work. The rest waits for it.
3. Flight lock, headset status and heat, refresh rate choice with a performance panel.
4. Named profiles, over everything above.
5. Adjustable follow, guided setup, passthrough dimming, thumbstick.

## What a headset app cannot do

- Change the lens spacing: the wheel on the headset does. The Eyes sliders move pictures only.
- Set the panel's brightness: Brightness here darkens the picture.
- Remap the Meta, volume or power buttons.
- Have hands or controllers while Horizon's pointer is on the menu window: the window has them.
- Promise charging and USB 3 data at once: it depends on the hub, and none has been tried.

## Limits on purpose

- The two eyes' pictures are never set, by the Eyes sliders and the 3D together, more than 45 mm apart: past the space
  between the eyes they would have to turn outward (`Headset.kt`).
- With every Comfort value neutral the picture is drawn to the bit as before (`depth_tests.cpp`).
