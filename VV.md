# Verification list

Tests on real hardware: a XIAO ESP32S3 Sense, unless a result names another board, and a Bambu Lab A1 mini (firmware 01.09.00.00,
LAN Only mode). Host tests are separate: `test/host/run.sh`.

Results: **Pass**, **Fail**, **Open** (not tested yet), **Issue** (seen, cause unknown).
Add the version and date to every result. Repeat a test when its code changes.
"The owner" is the person whose printer it is. Versions before 1.6.11 were test builds.

## Setup and connection

| ID | Test | Pass when | Result |
|---|---|---|---|
| S1 | First setup through the hub's own Wi-Fi network | Hub joins home Wi-Fi and the dashboard opens | Pass, 0.2.1, 2026-12-22 |
| S2 | Add the printer from the found list | "Connected" and live data within 15 s | Pass, 0.2.1, 2026-12-22 |
| S3 | Settings survive a firmware update | Wi-Fi and printer still set up afterwards | Pass, 0.7.1, 2026-12-23 |
| S4 | Send a print from Bambu Studio while the hub is connected | Print starts at the first try, 5 times in a row | Was an issue in 0.5.0 and 0.7.1: first sends failed, worked after a restart. Studio shows "Cannot connect to printer" after a slow upload. 0.7.3 uses less Wi-Fi when idle: repeat. 0.7.4, 2026-12-23: 1 of 5 good sends, progress bar uneven. 0.9.3, 2026-12-23: 2 of 5 (Studio restarted in between). 0.9.5, same day: 3 of 5, no lag. 0.9.6, same day: 4 of 5, no lag. 0.10.0, same day: 5 of 5, no lag. Upload lag gone; exact cause not known (PC network set to Private and fewer camera pictures on the same day), closed. 2026-12-24: two more good sends (0.10.0, 0.11.1), so 7 in a row, some 2 to 3 h apart. Pass |
| S5 | Printer switched off and on | Hub reconnects by itself within 1 min | Pass, 0.11.1, 2026-12-24 (time not measured). Afterwards the lamp says "Check the plate", as it should |
| S15 | Update from 1.6.5, then log in with the old password | Works; the next login works too, and after a restart | Open |
| S16 | Settings > Hub password: change it | A short one is refused. After the change every browser is logged out, and only the new one works | Open |
| S6 | Router restarted | Hub rejoins Wi-Fi and the printer by itself | Pass, 1.3.3, 2026-12-24 (Wi-Fi disconnected and back) |
| S7 | Hold BOOT for 8 s | Settings erased, setup network returns; a short press does nothing | Open |
| S8 | Export settings, open the file | No Wi-Fi details, passwords, access code or token in it | Pass, 0.9.3, 2026-12-23 |
| S9 | Change a camera name and size, then import the file (printer idle) | Access code asked for, old settings back, printer reconnects, certificate unchanged | Pass, 0.9.3, 2026-12-23 |
| S10 | Import with a wrong access code | Dashboard says "Access code refused"; the right code in Settings fixes it | Skipped, low risk, 2026-12-23 |
| S11 | Rollups: open some, reload the page | Same ones open; closed tiles show live readings; strip turns red with the printer off | Rollups: Pass, 0.9.3, 2026-12-23. Strip with the printer off: Pass, 0.11.1, 2026-12-24 (orange while it tries to connect, red in between) |
| S12 | Dashboard, Cameras, Settings and print log on a phone | Nothing cut off or scrolling sideways; buttons easy to tap | Pass, 0.9.3, 2026-12-23 |
| S13 | Printer tile and Recent events after connecting | LAN Only mode and Developer Mode match the printer | Pass, 0.10.0, 2026-12-23 (both on) |
| S14 | Turn LAN Only mode off, printer idle, then on again | Splash screen within 1 min and nothing else, no camera; connects by itself afterwards | Open |

## Cameras

| ID | Test | Pass when | Result |
|---|---|---|---|
| C1 | Hub camera on the dashboard | Live for 10 min, no partial pictures | Pass, 0.3.0, 2026-12-22 |
| C2 | Printer's camera on the dashboard | New picture every few seconds for 10 min | Pass, 0.4.0, 2026-12-22 |
| C3 | Cameras page: snapshots | Hub about every 10 s, printer about every 20 s | Pass, 0.11.1, 2026-12-24 (pictures refresh; seconds not timed). The page was removed in 1.6.11, see C10 |
| C4 | Cameras page: live view | Each camera plays when selected; Back returns to all | Pass, 0.7.4, 2026-12-23. The page was removed in 1.6.11, see C10 |
| C5 | Network camera: a second Sense with Rhizome, set up as "Camera only" | Appears on the page and plays live | Pass, 1.7.0, 2026-12-29: a second Sense, switched from hub to "Camera only" in its settings and added on the hub with its address and token. Reported by the owner as working |
| C8 | Network camera with an access token: right, wrong, changed on the camera | Right: picture. Wrong: the page says that it wants its token | Right token: Pass, 1.7.0, 2026-12-29. Wrong or changed token: Open |
| C6 | Four network cameras for 1 h | Lowest free memory stays above 60 KB | Open |
| C7 | A small display that can't log in, reading `/capture` | Picture shown | Open |
| C8 | Idle printer: dashboard shows snapshots; Live video works and ends after 5 min; live again when a print starts | As described | Goes live when a print starts: Pass, 0.7.4, 2026-12-23. Live video button and its 5 min limit: Pass, 0.11.1, 2026-12-24 |
| C9 | "All cameras" below the dashboard's camera, on a computer and a phone | Opens the Cameras page with every camera; Dashboard goes back; the front page shows the printer's camera | Pass, 0.11.1, 2026-12-24. The page was removed in 1.6.11, see C10 |
| C10 | Click the video, with two or more cameras | Each camera, then the preview, then the first again; its name is on the Video line; never one camera's picture under another's name | Open. In a browser with made-up cameras: Pass, 1.6.11 |
| C11 | Right click on the video, hold it on an iPhone and an Android phone, the gear | The menu opens and stays when the finger lifts; every entry does what it says | Open. In a browser, touch simulated: Pass, 1.6.11 |

## Printer controls

| ID | Test | Developer Mode | Pass when | Result |
|---|---|---|---|---|
| D1 | Light | Off | Light changes | Pass, 0.3.0, 2026-12-22 |
| D2 | Speed | Off | Refused with a clear message, print carries on | Pass, 0.4.1, 2026-12-22 |
| D3 | Pause | Off | Refused, message names Developer Mode, print carries on | Refused and print carried on, 0.5.0, 2026-12-23. New message (0.7.1) Open |
| D4 | Resume, Stop | Off | Refused, print carries on. Throwaway print only | Open |
| D5 | Turn Developer Mode on, printer idle | On | Hub stays connected, or asks for the new access code | Hub works with it on, 0.9.5, 2026-12-23. The moment of switching was not watched: Open |
| D6 | Light, all four speeds | On | Accepted, and the printer shows the change | Pass, 0.9.5, 2026-12-23 |
| D7 | Pause, then Resume | On | Head parks, then the print continues | Pass, 0.9.5, 2026-12-23 |
| D8 | Stop | On | Asks first, print stops, log says "stopped or failed" | Pass, 0.9.5, 2026-12-23 |
| D9 | Unplug the hub's Wi-Fi during a command | On | Not sent later, after reconnecting | Pass, 0.9.5, 2026-12-23 |
| D10 | Turn Developer Mode off again | Off | Commands refused, data and cameras still work | Open |
| D11 | Buttons during a calibration | On | Pause, Stop and Speed are off; the light works | **Issue**, 0.9.3, 2026-12-23: a pause was accepted and the calibration did not complete (logged as "stopped or failed" after 26 min; not stopped by hand, and the printer never showed it as complete; the next one, without a pause, finished in 23 min). Fixed in 0.9.5: Open. Cleared by the owner, 1.3.3, 2026-12-24 |
| D12 | Icon buttons on the preview, on a computer and a phone | On | Pause, resume, speed and light work; Stop asks first; pointing at a grey button says why it is off | Grey buttons explain themselves, light, pause, resume, stop: Pass, 0.11.1, 2026-12-24. Speed, on a phone: Pass, 1.3.2, 2026-12-24 |
| D13 | The printer pauses itself with an error, such as filament that ran out | On | Resume is grey and says to answer on the printer's screen; Stop works; after the answer there the print goes on and the button is back | Open. Host tests pass |
| D14 | Move the axes, off in Settings (as delivered) | On | The button is grey and says where to turn it on | Open. Host tests pass, 1.7.0-dev.6, 2026-12-28 |
| D15 | Plate empty: Home | On | Asks first. Homes, goes up to 50 mm and to the middle; the map shows X 90, Y 90, Z 50 | Pass, 1.7.0-dev.10, 2026-12-28, on a XIAO Sense, during live video |
| D16 | Each direction once with 10 mm, then a tap on the map | On | It goes the way the button says and to the place on the map. No homing in between | Pass, 1.7.0-dev.10, 2026-12-28 |
| D17 | Down with 10 mm until the button turns grey | On | It stops at Z 10; the nozzle is about 10 mm above the plate | Pass, 1.7.0-dev.10, 2026-12-28 |
| D18 | Move X and lower Z by one tap on the printer's own screen, then a tap on the map | On | The nozzle goes up first, then to the right place | Pass, 1.7.0-dev.10, 2026-12-28 |
| D19 | During Home, pull the hub's Wi-Fi or turn the switch off in Settings on another device | On | The printer finishes homing and does nothing more; the page says that it halted | Pass in a simulation, 2026-12-28: the real code of `src/printer.cpp`, switched off at 969 moments (`test/host/test_move_off.cpp`). Not tried on a printer |
| D20 | Print something, then open the panel | On | Grey during the print. Afterwards it asks for the plate to be marked clean, then for Home | Open. Host tests pass, 1.7.0-dev.6, 2026-12-28 |
| D21 | Stop a print; while the printer asks for a confirmation on its screen, press Home | On | Refused, nothing moves | Pass, 1.7.0, 2026-12-28, on a XIAO Sense (owner) |

To see whether Developer Mode is on, filter "All data from the printer" for `flag3`: it is on when bit 16 is not set
(1794719 was off, 1794703 on, A1 mini firmware 01.09.00.00). Seen on one printer; not from Bambu's documentation.

Do D5 to D10 on throwaway prints, and only switch the mode while the printer is idle.

## Print log and print file

| ID | Test | Pass when | Result |
|---|---|---|---|
| L1 | Complete print | One row with times, temperatures and fans; samples file downloads | Pass, 0.7.4 (rows logged by 0.5.0 and 0.7.1), 2026-12-23 |
| L2 | Hub restarted during a print | Same row continues, not marked "joined late" | Pass, 0.9.6 to 0.10.0 (updated an hour into the print), 2026-12-23 |
| L3 | Card removed and put back during a print | Row and samples complete afterwards | Card out for 2 min: row complete (31 min, no gap marked): Pass, 0.11.1, 2026-12-24. Samples file not looked at |
| L4 | Preview, filament weight, estimate | Shown within 1 min of the start | Pass, 0.7.1, 2026-12-23. Fail, 1.5.10, 2026-12-26: plate 7 of a project with 7 plates showed plate 1's picture, no weight and no estimate. Fixed in 1.5.11, on the PC reproduced and tested with a made-up file. Pass on the printer, 1.6.1, 2026-12-27: plate 6 of a project with 6 plates showed its own picture, 14.5 g and 47 min |
| L5 | Memory while reading the print file | `[file]` line shows above 30 KB | Pass, 0.7.1: 49 KB, 2026-12-23 |
| L6 | Large print file (over 10 MB) | Same as L4 | Open |
| L7 | Filament weight and estimate in the log | Match Bambu Studio | Pass, 0.7.1 (print), 2026-12-23 |
| L8 | CSV buttons, during a print | File arrives in the browser's downloads and the page says so | Download during a print: Pass, 0.7.1. Message: Pass, 0.7.4, printer idle. 2026-12-23 |
| L9 | Printer error, for example filament run-out | Dashboard and events.csv show the description and the number | Dashboard: Pass, 0.9.3, 2026-12-23 (Z axis crash). events.csv: Pass, 0.11.1 (0300-4002, 07FF-8007, 12FF-2000-0002-0002 with number and text), 2026-12-24. Again with 1.5.10, 2026-12-26, reported by the owner: a plate put on crooked made the leveling fail, and the page and the OLED both showed the error |
| L10 | Pause a print on the printer, then resume | Banner over the preview counts up; gone after resuming | Pass, 0.9.5, 2026-12-23 |
| L11 | Print ends | "Finished" banner stays, also after a reload and a hub restart, until "Plate is clean" is pressed on any device | Pass, 0.9.6, 2026-12-23 (stopped print, kept through a restart) |
| L12 | Start a print without pressing "Plate is clean" (with a clean plate) | Nothing on the page during the print; Recent events says that the plate was not marked clean | Open, on 1.3.11. Until 1.3.9 a warning was shown until layer 2 (Pass, 1.3.6, 2026-12-24); removed by the owner |
| L13 | Popup when a print ends, with and without a preview | Opens once on a computer and a phone; "Not yet" leaves the banner, "Plate is clean" clears both | Without a preview, computer: Pass, 0.9.6, 2026-12-23. "Not yet", also after a reload, and "Plate is clean": Pass, 0.10.0, same day. With a preview, computer and phone: Pass, 0.11.1, 2026-12-24. Opens again after a reload until the plate is marked clean |
| L14 | "Ready to print" lamp | Orange "Not ready" after a print; green after "Plate is clean"; gone while printing; "Check the plate" after a hub restart | Pass, 0.11.1, 2026-12-24 (after a stopped print) |
| L15 | "Last print" line on the preview | Right time and result about 15 s after a print ends; calibrations are not counted | Pass, 0.11.1, 2026-12-24 (a finished and a stopped print; a calibration is not tried) |
| L16 | Format card on the hub, then put the card in a Windows PC | It shows up with a drive letter by itself | Fail, 1.7.0, 2026-12-29: no letter, and it lost the one added by hand when it was taken out. The card opened after adding a letter. Pass, 1.7.1-dev.1, 2026-12-29, with the new layout |

## New in 1.2

| ID | Test | Pass when | Result |
|---|---|---|---|
| F1 | Camera, Preview and Picture in picture, on a computer and a phone | The right picture is big; the choice is still there after a reload | Pass, 1.3.3, 2026-12-24 |
| F2 | Drag the small picture to all corners, click it | Snaps to the nearest corner; a click swaps the pictures | Pass, 1.3.3, 2026-12-24 |
| F3 | Top view during a print | Shows this print from above, and back | Pass, 1.3.2, 2026-12-24 |
| F4 | Preview only, picture in picture off, during a print | Video stops (fps gone), back when the camera is shown | Pass, 1.3.2, 2026-12-24 |
| P1 | Clean Plate Club on, finished print | Lamp line says "Camera sees a print" within 1 min | Pass, 1.3.2, 2026-12-24 (white PLA) |
| P2 | Take the print off, press nothing | The reminder ends by itself within 2 min, and the lamp line says "Camera sees an empty plate". The lamp stays amber until "Plate is clean" is pressed; Recent events says "The camera sees an empty plate" | Pass, 1.5.6, 2026-12-25, reported by the owner: after the print was taken off, amber with "Camera sees an empty plate"; green after "Plate is clean". Before 1.5.5 the camera marked the plate clean by itself: pass on 1.3.6, 1.3.11 and 1.5.3 |
| P3 | Press "Plate is clean" with the print still there | "Something is still there"; "It's clean anyway" works | Pass, 1.3.2, 2026-12-24: "Something is still there" with the print on the plate; after taking it off, "Look again" marked it clean. "It's clean anyway" not tried |
| P4 | Printer's light off when a print ends | Light goes on for the look, then off again | Pass, 1.3.2, 2026-12-24 |
| P5 | Stop a print | The camera isn't used, the hub asks | Cleared by the owner, 1.3.3, 2026-12-24 |
| P6 | Yellow, tan or gold filament | Never "Camera sees an empty plate" with the print there, also with a grey part next to it that is taken off | Not tested: no such filament here, 2026-12-24. By a test on the PC from 1.5.5. Known limit, see README |
| U1 | Update with the next firmware file | New version runs, settings and log kept, "confirmed" in Recent events after 1 min | Pass, 1.3.1 installed over Wi-Fi from a local file, 2026-12-24; "confirmed" in events.csv |
| U2 | Wrong password, a wrong file; up to 1.6.4 also during a print | Refused with a clear message, hub carries on | Refused during a print: Pass, 1.3.2, 2026-12-24. Wrong password and wrong file: Pass, 1.3.3, 2026-12-24 |
| U5 | Update during a print | Asks first; the print goes on; the same log row continues. With a pause at a layer set: refused | Open |
| U6 | A hub with the update keys: the same file unsigned, then signed | The unsigned one is refused, the signed one installs | Pass, 1.7.0, 2026-12-29, on a XIAO Sense: "This file isn't signed", then 1.7.0 installed |
| U3 | Pull the power within a minute of an update | Back on the old version, Recent events says so | Skipped by the owner, 2026-12-24. Going back after a failed start was tested in an emulator only |

## New in 1.3

| ID | Test | Pass when | Result |
|---|---|---|---|
| U4 | Update 1.2.0 to 1.3.0 over Wi-Fi (this is U1) | As U1; the old prints are still in the log | Same run as U1 |
| F5 | One-column page on a computer | Picture, buttons and tiles line up; nothing on the picture but the small one; no sideways scrolling | Pass, 1.3.6, 2026-12-24 |
| F6 | Controls bar, closed and open, on a computer and a phone | Buttons work as before; Stop still asks first; the small picture isn't covered on a computer | Pass, 1.3.6, 2026-12-24, with the layer box still in a second row. One row with the popup: used on 1.3.11 for N1 and N3. Moved below the video in 1.5.14, with a roll-up for the video: tried in a browser against a stand-in hub (closed, no pictures are asked for); on the hub: Pass, 1.5.14, 2026-12-27, on a computer and a phone, reported by the owner |
| F9 | Settings > Look: green, amber, plain, on a computer and a phone | Changes at once and stays after a reload; the video keeps its colors; an error is red | Open. In a browser with made-up data: pass, 1.6.8, 2026-12-28 |
| F10 | "Green picture" in the menu of the video, on a computer and a phone | Full color at first; then camera and preview turn green (amber with that look) and back; kept after a reload; Open camera picture stays in color | Green on a computer: Pass, 1.6.11, 2026-12-28. Phone, reload and Open camera picture: Open |
| F7 | Status bar | Filament and nozzle match the printer | Pass, 1.3.6, 2026-12-24 (PLA white, 0.4 mm, 220 °C) |
| N1 | Pause at a layer a few ahead | Pauses within a few seconds of that layer starting; resume works; Recent events says so | Pass, 1.3.11, 2026-12-24 (layer 3, set while the printer was heating; resumed from the page, no blob) |
| N2 | Set a pause, cancel it; set one and stop the print | No pause; dropped with a message, not carried over to the next print | Pass, 1.3.11, 2026-12-24 (reported by the owner, also stopped while paused) |
| N3 | Set a pause, restart the hub before that layer | Still set, pauses there | Pass, 1.3.11, 2026-12-24: set for layer 5, hub unplugged, paused at layer 5 a minute after it was back |
| F8 | Print, restart the hub, print something else within an hour | The preview is the new print's | Fail, 1.3.6, 2026-12-24 (the last print's picture for part of an hour). Fixed in 1.3.11: right picture after two hub restarts, cleared by the owner, 1.3.11, 2026-12-24 |
| M8 | A print that failed before the first layer | 0 g in the log, not in the counter | Pass, 1.3.3, 2026-12-24: counter went from 27.2 g, 4 prints to 25.9 g, 3 prints (1.3.2 had counted 1.3 g for a print that failed while leveling the bed). Again with 1.5.10, 2026-12-26, reported by the owner: a print that failed while leveling is in the log as failed, with about 0 g |
| M9 | Hub unplugged and plugged in again | The first events have a time | Pass, 1.3.11, 2026-12-24 (events.csv, reset "power on"; the same row was blank on 1.3.2) |
| M7 | CSV with a print name that isn't plain English, opened in Excel | Name reads the same as in the print log | Pass, 1.3.2 (events.csv, a Chinese name; garbled in 1.3.1), 2026-12-24 |
| M1 | Filament tile after the update | "Not recorded" equals the sum of the log's weights; Change fills it in for all of them, in the log too | Pass, 2026-12-24 (sums matched) |
| M2 | One finished print | Log shows weight, type and colour; that counter goes up by the same weight, once | Pass, 1.3.2, 2026-12-24: 4.3 g PLA white logged by itself, white counter 8.6 g for 2 prints of 4.3 g |
| M3 | Hub restarted after M2 | Counters unchanged | Pass, 1.3.3, 2026-12-24: gray 61.8 g and white 8.6 g unchanged after the restart for the update |
| M4 | Stopped print | Counted by its progress | Pass, 1.3.11, 2026-12-24 (3.3 g of 40.7 g, about 8 %) |
| M6 | Set the filament of one old print, correct a new one | The log shows it, also in the CSV; both counters follow; nothing else in the row changes | Pass, 1.3.1, 2026-12-24 (edits and totals). CSV not looked at |
| M5 | Reset one counter, then all | Only that one goes; then all; the log and "All prints" stay | Pass, 1.3.6, 2026-12-24 |

## New in 1.4

| ID | Test | Pass when | Result |
|---|---|---|---|
| G1 | Update the XIAO Sense from 1.3.11 over Wi-Fi | "confirmed" in Recent events after 1 min; Hub tile shows 1.5.5 and xiao_s3; settings, log and counters kept | Open. Update from 1.5.4 to 1.5.5 over Wi-Fi, built by the owner: "confirmed", board xiao_s3, hub camera works, 2026-12-25. From 1.5.5 to 1.5.6: "Update to 1.5.6 confirmed", 2026-12-25 13:18. From 1.5.6 to 1.5.7: confirmed, 2026-12-25 16:14 1.5.10 installed over Wi-Fi on 2026-12-25, and the login page shows the official logo, reported by the owner. 1.5.14 installed over Wi-Fi and confirmed, 2026-12-27 |
| G2 | Hub camera on the XIAO Sense, after a restart by cable or power | Still on the Cameras page, picture and live video work | Open |
| G3 | One print on the XIAO Sense | As on 1.3.11: log row, counter, plate check | Open |
| G4 | Try to install `hub_s3_8mb` on the XIAO | Refused: "That firmware is for another board"; hub carries on | Pass, 1.5.5, 2026-12-25: `rhizome-1.5.4-tdisplay_s3.bin` refused with "That firmware is for another board", the hub carried on. The check itself passed on the real files on a PC |
| G5 | XIAO without its camera board | No "Hub camera", no error; the rest works | Pass, 1.7.0, 2026-12-29, on a plain XIAO without camera, card or screen: started, noted each as missing and went on; live data on the dashboard, no "Hub camera", reported by the owner. The text about the missing card tells you to press the camera board on, which doesn't fit a plain XIAO. An entry of 2026-12-25 said that a plain XIAO had run; that board was the Sense, as the owner made clear later |
| G6 | T-Display-S3 (N16R8) and a dev kit (N16R16), `hub_s3_8mb` | Setup, dashboard, printer's camera; no print log on the page | Partly, 1.5.6, 2026-12-25: starts on the dev kit (8189 KB PSRAM reported), setup works, and an update over Wi-Fi from its own Settings page kept the settings. No printer was set up on it. Before: Open. In an emulator: starts, finds 8 MB and 16 MB |
| G7 | A board without the right PSRAM | The serial monitor says so every 5 s, no restart loop | Emulator only: Pass, 1.4.0, 2026-12-24 |
| M10 | Reset a counter with 1 kg on the spool, then one finished print | "100% left, 1.00 kg of 1.00 kg", afterwards less by the print's weight; still there after a hub restart | Partly, 1.5.6, 2026-12-25, reported by the owner: start weight entered, and after one finished print the grams went up and the percentage down. After a hub restart: open |
| M11 | Change: only the start weight; only the type; both | Only what was changed is changed; the weight moves along with a corrected type | Open. In a browser with made-up data: the right requests are sent |
| M13 | Reset a counter with 640 g on a 1 kg spool; then with a new 1 kg spool | "64% left, 640 g of 1.00 kg" with the mark at 64%; then 100% with the mark at the end | Open. In a browser with made-up data: Pass, 1.5.3, 2026-12-25 |
| M12 | "Add a spool": a filament without a print yet, then one with a counter | The first appears with 0 g and its weight; the second keeps its counter and gets the weight | Open. In a browser with made-up data: the right requests are sent |
| M14 | "New reel" for a filament that the printer calls something else, then one print | Tile, log and counter show the real name; "left" goes down by the print's weight; the reel has a word, also after a hub restart | Open. On a PC and in a browser with made-up data: pass, 1.6.4, 2026-12-27 |
| M15 | Change on a counter, with "for the next prints too"; then another print with the same setting on the printer | The next print counts for the new name, and no second counter appears | Open. On a PC with made-up data: pass, 1.6.4, 2026-12-27 |
| M16 | "A reel I already use", back to an older reel | Its counter and word are still there and go on | Open. On a PC with made-up data: pass, 1.6.4, 2026-12-27 |
| P7 | "Check plate now" with an empty plate, light on, then light off | Asks first; "The plate looks clean. Is it?"; the light goes on for the look and off again; marked clean only after "Plate is clean" | Partly: "The plate looks clean" with an empty plate, seen by the owner on 1.5.4. Light off, and the corner and light texts of 1.5.5: open. On 1.5.5, 2026-12-25, with the light off and a tall white print on the plate: "The camera can't tell", nothing marked. A second try with the light off: the hub switched the light on ("Printer accepted: light") and saw the print. So the first look was probably too early after the light went on: once in two tries. Open: the light going off again, seen by the owner. The light went off again by itself, seen by the owner |
| P8 | The same with a print on the plate, and with the plate already marked clean | "Are you sure the plate is clean? I can see some leftovers"; "Not clean" turns the lamp to "Check the plate" | Partly, 1.5.5, 2026-12-25: with a tall white print and the light on, it sees the print. With the plate already marked clean, and "Not clean": open |
| P9 | The same with a hand over the plate, or the bed moved | "The camera can't tell", nothing marked | Open |
| P10 | A scrap in the plate's front right corner, "Check plate now" | Tells whether this camera misses the corner; the dialog names it either way | Partly, 1.5.5, 2026-12-25: a print of about 3 x 3 cm alone at the front right of the plate was seen, with the camera high after a tall print. How close to the corner it sat, and a smaller piece right in the corner: open |
| P11 | Slice a file again under the same name, print both | Two rows in the print log, each with its own weight | Open |
| P12 | Set a pause two layers ahead, unplug the hub until that layer has gone by, plug it in again | No pause; Recent events says the layer went by unseen | Open |
| P13 | With a print running, open the page on a second device, let it finish and start another; press Stop on the first device's old question | "Another print is running now", nothing stops | Open |
| E1 | T-Display-S3, new: setup | The screen shows the setup network and password; colors and direction right, nothing cut off | Pass, 1.5.7, 2026-12-25, on the owner's board: the right way up, nothing cut off, readable. A photo after setup shows "No printer yet", "SETUP", the hub's address and the Wi-Fi signal; the owner: "looks great". Grey text looks bluish in the photo, the red is right. Before: the pages were drawn and checked on a PC |
| E2 | T-Display-S3 during a print, paused, finished, printer off | Matches the web page within a few seconds | Open |
| E3 | Its second button | Flips status, temperatures, hub; back to status after 30 s | Pass, 1.5.7, 2026-12-25, reported by the owner: the second button flips status, temperatures and hub. Back to status after 30 s: not reported |
| E4 | T-Display-S3 for an evening | No restart, printer connects 1, lowest free memory above 60 KB; dims 10 min after the print | Open |
| E6 | QR code at first setup, on a 0.96 inch OLED and a T-Display-S3 | A phone joins the setup network and the setup page opens | Open. Pictures of the screen read by a QR reader on a PC, also blurred, tilted and in two colors: pass, 1.6.7, 2026-12-27 |
| E5 | 128x64 OLED on I2C (`HUB_LCD=1` or `2`) | As E1 and E2; unplugged and back: the picture returns within a minute | Partly, 1.5.7, 2026-12-25: the XIAO build, which now looks for the screen by itself, with a 0.96 inch yellow and blue SSD1306 on D4 and D5. A photo shows the status page with the printer connected: "READY to print", the job, "Finished", the address and the Wi-Fi signal, all readable. The module's yellow band (top 16 rows) ran through the top of the large word, and with 1.5.8 it still did, as the owner reported. 1.5.9 keeps everything but the top line and the progress bar below the band; a test on the PC checks every page for it, and on the screen with 1.5.9 the owner reported: "looks great". The OLED is on the XIAO Sense, the board with the camera, the card and the printer. During a print on 1.5.9 the owner saw the progress bar in the yellow rows and the percentage below it in blue. The hub's USB plug pulled and put back during that print (reset reason "power on"): the picture returned, and the hub was back with the printer within 10 seconds and showed the running print. The screen's plug pulled from the running hub on 1.5.9: the hub kept running ("Running for" went on counting, printer connects stayed 1) and the Hub tile says "Screen: not found". Wired again with the hub powered down: the screen was found at the next start, reported by the owner. Plugged back in live: not tried. An SH1106: open. An error on the OLED: seen with 1.5.10, 2026-12-26 |
| W1 | Browser installer from `make_site.py --serve`, on an empty or unimportant board, with erase | Installs; "Logs & Console" shows the setup network; the setup works | Pass, 1.5.6 on the dev kit (N16R16), 2026-12-25: installed from the page with erase, "Logs & Console" showed the setup network, setup done, login page at the new address |
| W2 | The same again without erase | Settings are still there | Pass, 1.5.6 on the dev kit, 2026-12-25: installed again from the page without erase, the settings were still there. Also kept after an update over Wi-Fi |
| W3 | The page on GitHub Pages | As W1, over https; source and license links open | Pass, 1.7.0, 2026-12-29, on an empty plain XIAO: installed over USB, setup network, joined the Wi-Fi, printer connected. For up to 90 s after joining, the serial log said "Not on your Wi-Fi", which was wrong |
| W4 | New board: enter the right Wi-Fi details in the setup page | "Connected", with the hub's address; that address opens the login page after the restart | Pass, 1.5.6 on the dev kit, 2026-12-25, from a PC: the page pointed to the new address, and the login page opened there. The serial log shows the join, the planned restart and the same address again |
| W5 | The same with a wrong Wi-Fi password | "Could not join" within half a minute; the setup network stays, a second try with the right one works | Pass, 1.5.6 on the dev kit, 2026-12-25, reported by the owner |
| W6 | The same from an Android phone and an iPhone | As W4, or the page says that it lost the hub and how to go on | Pass from a phone, 1.5.6 on the dev kit, 2026-12-25, reported by the owner. The phone left the setup network during the join, so the page said that it lost the hub and how to go on, and did not show the address. On the T-Display-S3 with 1.5.6, the join from a phone failed three times with details that work on the other boards; with 1.5.7 (three tries, a space around the name left out) it worked at once. Which of the two changes did it isn't known |

## Long runs

| ID | Test | Pass when | Result |
|---|---|---|---|
| R1 | Overnight with a print | No restart, printer connects 1, no steady memory loss | Pass, 0.4.1, 13.6 h, lowest free 116 KB, 2026-12-23 |
| R2 | Overnight on the release version | Same as R1 | Pass, 1.5.10 on the XIAO Sense with camera, card and OLED, 2026-12-26: 12 h 35 min with a 35 min print at its start, no restart, printer connects 1, 12855 messages, free 155 KB (155 KB at 42 min), lowest 56 KB (the same at 42 min, so from the print's start), largest block 104 KB, PSRAM 7751 KB, damaged pictures 0, viewers dropped 13 (12 at 42 min, while the owner used the page). Before, on 1.5.4, 2026-12-25: 7 h 41 min on a battery pack, no restart, printer connects 1, free 166 KB, lowest 102 KB, largest block 152 KB, PSRAM 7838 KB, damaged pictures 0, viewers dropped 0; no print in it as far as known. Earlier, on 0.10.0, 2026-12-24: two runs of 5.3 h and 8.0 h with a print across both, no restart by itself; free 171 KB, lowest 75 KB, printer connects 1, no damaged pictures |
