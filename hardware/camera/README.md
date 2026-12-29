# Rhizome camera hardware

A printable case and mount for the Seeed XIAO ESP32S3 Sense, made for the Rhizome firmware. It's free and source-available. One camera model fits every unit, and a small OLED status display snaps on where you want one.

**Status: beta 7.** All parts have been printed in PLA on a Bambu Lab A1 mini, and they fit together. The camera case was fitted to one XIAO ESP32S3 Sense, and the Z-head bracket to the printer that it was measured on.

**Not tested yet:** anything under load with the camera on, heat, and long-term use. Printers differ, so print the dovetail fit test on plate 1 first. Have someone qualified check the design before you use it, above all over a running printer.

**New in beta 7:** a new camera case. The old one, in beta 6 and older, doesn't fit: its lens hole was too small, and its antenna slot was in the wrong place. Don't print `case_front` or `case_back` from an older version. All other parts are the same as in beta 6.

Beams and brackets from beta 4 or older don't work with those from beta 5 and later. Don't mix them.

![Camera with display](images/camera-with-lcd.png)

![The beam, with its latch and release ring](images/release-slide.png)

## What's in it

- **Camera:** a box with a ball joint and a lid with a round lens window, a short beam, and a bracket for 10 mm poles, such as a printer tent's. The back stays open for a heatsink and all 14 pins.
- **LCD frame:** holds a 0.96 inch I2C OLED, slides over 10 mm in 2 mm clicks. Only for the hub.
- **Desk stand:** round base and a 10 mm pole.
- **Screw bracket:** for anything with a 1/4"-20 screw.
- **Z-head bracket:** one piece, no screws. Its plug fills the slot in the oval head on top of an A1 mini's Z motor box, and a springy arm hooks over the head. For a camera without the display.
- **One joint for all of them:** a hook in the beam catches under a tooth in the bracket, and lets go when you push a small ring. See `dovetail-drawing.svg` to make your own bracket.

## Print

[![Download the 3MF for Bambu Studio](../../docs/download-3mf.svg)](https://github.com/GrayHatGuy/rhizome/raw/main/hardware/camera/Rhizome_camera_stand_A1mini.3mf)

[![Download the STL files, for any slicer](../../docs/download-stl.svg)](https://github.com/GrayHatGuy/rhizome/releases/latest/download/rhizome-camera-stl.zip)
[![Download the STEP files, for CAD](../../docs/download-step.svg)](https://github.com/GrayHatGuy/rhizome/releases/latest/download/rhizome-camera-step.zip)
[![Download all files](../../docs/download-all.svg)](https://github.com/GrayHatGuy/rhizome/releases/latest/download/rhizome-camera-all.zip)

Open `Rhizome_camera_stand_A1mini.3mf` in Bambu Studio. PLA, 0.4 mm nozzle, 0.16 mm layers, 5 walls, 55% grid infill. The preset is still named 0.20 mm Standard; the changed values are in the file. These times are from Bambu Studio, except plate 2's, which is an estimate:

| Plate | What | Time | Filament |
|---|---|---|---|
| 1 | Fit test: print first | 45 min | 13 g |
| 2 | One camera with pole bracket: once per camera | about 4 h | about 100 g |
| 3 | LCD frame | 41 min | 11 g |
| 4 | Desk base | 2 h 58 min | 105 g |
| 5 | Desk pole, bracket for upright poles, second jaw, screw bracket | 3 h 1 min | 86 g |
| 6 | A1 mini Z-head bracket | 47 min | 15 g |

Two parts need support: the camera box, under its ball and neck, and the LCD frame, under its two spring arms. Both need it from the bed only. The Z-head bracket needs none. It prints standing on its back edge, with 100% infill and no brim. The thin sheet beside it is part of the model: it holds the part to the bed, and you peel it off. The 3MF is set up for all of this. For other printers use `stl/`, and set the supports and the Z-head bracket's infill yourself. Every STL already lies the way it should print.

**The camera box needs its 5 mm brim.** It stands on thin walls, and without a brim it came off the bed. Wash the plate with dish soap first. Afterwards, peel off the brim and scrape the box's front edge flat, inside and out, or the lid sits high. Clear any strings from the four corner ledges and the two screw holes too.

To print only the camera case, delete the other parts from plate 2. Alone it takes about 50 minutes and 11 g.

**Fit test:** first free the latch: push its ring back and forth a few times, gently, to break any strings. Slide the tongue down into the groove, then press down beside the ring until it clicks. You can also hold the ring back while it goes down. Pull up on it: it should hold. It can lift a little before the hook bites. To take the tongue out, put a fingertip in the ring, push away from the groove, and lift. If the slide itself is too tight or loose, change the 0.10 mm clearance before you print the rest. Plate 1 tests only the dovetail. To test the display's snap, print plate 3 and try the frame on the tongue's handle.

**Making your own bracket:** print it with the groove's open top on the bed, as in the 3MF, so the tooth needs no support.

## Put it together

1. Solder the pin headers, with the long pins out the back. All 14 fit. The display needs only 5V, GND and 3V3 on one side, and D4 and D5 on the other. Skip this on a camera that runs from USB-C with no display.
2. Build the camera into its case, as in the next section.
3. Stick the antenna on the outside of the side panel.
4. Put in the lid's two M3 x 8 screws, just snug.
5. Press the ball into the beam. Add an M3 x 25, washer and lock nut, loosely. Plug on the display's wires now, if it has one.
6. Slide a lock nut into the bracket. Wrap the pole once in 0.5 mm rubber tape and hook the bracket over it. Slide the jaw in from one end, along the pole. Add the washer and M3 x 25 from below, just snug.
7. Free the beam's ring with a few gentle pushes. Slide the beam down into the bracket, then press on top, beside the ring, until it clicks. Pull up on it to check that it holds. To take it off, put a fingertip in the ring on top, push toward the camera, and lift the beam out. Tie a safety cord through the beam's round hole and over the pole.
8. **Display only:** slide the OLED behind its two hooks, and catch its top edge with an M3 x 6 and two washers. Pass the wires through the frame's foot and plug them in. Snap the frame on from below, in the notch nearest the bracket.
9. Bring in 5 V. Aim, tighten the ball's screw, and tie the wires.

**Order matters:** put the display frame on after the beam is in its bracket, and take it off first. Take it off to tighten the bracket's screw too.

**Aim:** level to 55 degrees down, in any direction.

## Camera case

![Camera case drawing](images/camera-case.png)

It's a box and a lid. The board drops in from the front and rests on four corner ledges. The lid's two fins hold it there, and the round window holds the lens. Nothing snaps or bends.

1. **Trim the D6 pin** and its solder flat on the camera side, and put a piece of Kapton tape over it. The antenna plug's metal crimp sits right beside it and could short to it.
2. Clip the antenna plug onto the main board. It ends up under the camera board, so do this first. Then plug the camera board on.
3. Stick on the heatsink, between the two pin rows. It can be 12 mm wide and 18 mm long at most.
4. Drop the XIAO into the box from the front, with the USB port at the notch and the pins out the back. Lay the antenna lead in the slot at the side.
5. Push the jumper wires on from behind, with a thumb on the board's edges.
6. Put the lid on. **It must sit flat by hand before the screws go in.** If it doesn't, stop and look for a burr, a string or a pinched wire. Don't pull it down with the screws: that would press on the board's BOOT and RESET corners or the camera's ribbon.
7. Put in the two M3 x 8 screws, just snug. They cut their own thread, so go slowly the first time.

**To reach the SD card or the board:** take out the two screws and lift off the lid. Pull jumpers off one at a time.

**Check your board first.** The case is made for the stock camera module. On the board that it was fitted to, the main board is 17.7 mm wide, and it's 14.0 mm from the back of the main board to the tip of the lens, with the camera pressed down on the SD slot. In the design, a lens 7.1 to 8.5 mm across at its widest fits the window. Other modules, such as the OV3660, haven't been tried.

## A1 mini Z-head bracket

![Z-head bracket](images/z-head-bracket.png)

The bracket is one printed piece, with no screws or tape. It goes on from the cable side.

- **The plug stops it moving.** It fills the slot in the side of the oval head on top of the Z motor box. The slot is long and flat, so the bracket can't tip or turn.
- **The hook stops it sliding out.** A springy arm reaches over the head and hooks behind it, past the head's rounded edge.
- **The round rod stays free.** The toolhead pushes on the rod's last 8 mm to cut the filament. The bracket doesn't touch the rod. Keep the camera, the cable and the cord off it too.

**Check your printer first.** The plug is made for a slot 18.45 mm long, 6.25 mm high and 12.7 mm deep, measured on one A1 mini. Measure yours with a caliper. Look inside with a light too: the slot must be empty.

**Put it on:**

1. Peel off the thin sheet. Scrape any burr off the plug's edges on the side that lay on the bed.
2. Switch the printer off and move the toolhead to the far side.
3. Lift the arm's tip with a finger, only as far as it needs to clear the head, about 4 mm.
4. Push the plug into the slot **by hand**, straight in, until the plate lies flat on the head. Squeeze the plate and the head together instead of pushing on the Z motor box. **Don't tap or clamp it.** The head's wall is only about 2 mm thick.
5. **Too tight?** The plug is drawn a hair bigger than the slot on purpose. File it a few strokes at a time, top and bottom first, and the round ends last. **Doesn't sit flat?** File a little off the plug's tip. **Too loose?** Make the plug a little larger in the STEP file. For a quick test, one wrap of tape around the plug works too.
6. Let the arm down. Its hook should drop behind the head, on the rod's side. Pull and turn the bracket by hand: it should sit firmly, with no wobble.
7. Slide the beam down into the groove until it clicks. Tie the safety cord to the printer, away from the rod.
8. With the printer still off, move the toolhead and the Z axis through their whole travel by hand. Nothing may touch the bracket, the camera, the cable or the round rod. Check that the plate clears the cable parts beside it, and check the space under the camera at the lowest Z too: it hangs about 40 to 51 mm below the top of the motor box, depending on its aim.
9. Run one filament cut and watch it. Nothing but the toolhead may touch the rod. Watch the first print too.

**To take it off:** lift the beam out first. Then lift the arm's tip until the hook clears, and pull the bracket straight out toward the cable side. Don't lever it.

**What has been tried:** the owner printed it on an A1 mini and fitted it to the same printer. It sits firmly, stayed on after being taken off and put back five times, and cleared the toolhead without the beam and camera on.

**Not tested yet:** the beam and camera haven't been on it. Before you rely on it, hang the camera on it for a day with the printer off and the safety cord tied. Check that the plate still lies flat on the head and nothing has crept or cracked.

Aimed forward, or up to 90 degrees toward the plate, the camera stays level with the head's plate side or behind it. Turned back toward the cable side, its case can stick out up to 27 mm past that side, into the toolhead's way. Don't aim it like that.

The display frame isn't meant for this bracket. It only fits 6 to 8 mm farther from the bracket than usual, and its screen then faces the motor box.

Check that the plate still lies flat on the head, and look for cracks or white marks where the arm bends, after a day and then each month.

## Wiring

| Board | Display | | Supply |
|---|---|---|---|
| 3V3 | VCC | | |
| GND | GND | | 0 V |
| D4 (SDA) | SDA | | |
| D5 (SCL) | SCL | | |
| 5V | | | +5 V, through an SS14 diode, band toward the board |

- The board has **one GND pin**. A camera with a display that is also fed through its pins needs that wire split in two. Powering it by USB-C avoids this.
- Use the pins or USB-C, never both at once.
- Allow 0.5 A for each camera and a 1 A fuse for each run.
- Some OLED modules swap VCC and GND. Read yours.

## Firmware

Made for Rhizome 1.5.10 and later.

- The ready-made file for the XIAO finds an SSD1306 OLED on D4 and D5 by itself. Nothing to set.
- An SH1106 needs your own build with `-D HUB_LCD=2`. That driver hasn't run on a real screen yet.
- A display that reads upside down: build with `-D HUB_LCD_FLIP=1`.
- A camera picture that is upside down: tick Flip in the camera's settings on the hub's page.

The flags are explained in the firmware's `platformio.ini`.

A camera without a hub uses the same printed parts, without the LCD frame. It runs the same
firmware, and the hub shows its picture: see [More cameras](../../README.md#more-cameras).

## Limits

These are estimates for PLA at 30 °C, not test results.

- The hook, jaw and ball socket pass a one-year squeeze at only about 2 times. That assumes a gentle screw, about 27 N, and rubber tape. Overtightening will crush or creep the plastic.
- The latch's springs have an estimated margin of about 2.3 times when the ring is pushed fully, which takes roughly 10 to 12 N. A poor print could still crack.
- The Z-head bracket, printed solid, has an estimated margin of about 2.2 times for 200 g at the ball for a year in the worst case, and 6.8 times for a short jolt. A 20 N pull on the hook leaves about 3 times. Its arm has only about 2 times when lifted clear of the head, by a rough hand calculation, so don't lift it further than it needs. Always use the safety cord.
- The beam has an estimated margin of 4.8 times against a 7 N tug each way on the camera.
- The display frame's snaps bend fairly close to PLA's limit. Don't click them more than you need to.
- PLA softens in heat. Keep the tent under 30 °C or so.
- The desk stand is light. A sideways pull of roughly 0.7 to 1.2 N (70 to 120 g) at the camera tips it. Five US quarters in each of its six pockets about double that.

## Possible later

- **Adapter for other cameras:** the same dovetail tongue with a 1/4"-20 screw, for a webcam or an action camera such as a GoPro. It isn't designed yet. These cameras are much heavier than the XIAO, so the brackets would need a load test first.

## License

Copyright 2026 GrayHatGuy. Free and source-available. The hardware files in this folder are licensed under [Creative Commons Attribution-NonCommercial-ShareAlike 4.0 International](https://creativecommons.org/licenses/by-nc-sa/4.0/) (CC BY-NC-SA 4.0). The full text is in `LICENSE.txt`.

- **Credit** GrayHatGuy and link to the project and the license, and say what you changed.
- **No commercial use**, which includes selling the files or prints.
- **Share changes** under the same license.

**The Rhizome logo is free to use.** Keep it, change it, remove it or use it elsewhere, for any purpose. You don't need to ask or give credit for it. That covers `rhizome-wordmark.svg` and the logo on the parts.

The firmware has its own, different license, see [LICENSE.md](../../LICENSE.md).
