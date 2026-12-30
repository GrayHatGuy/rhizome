# Roadmap

## 1.0, done 2026-12-24

What was tested, and what was accepted without a test, is in `VV.md`. Bug fixes as 1.0.x.

## 1.2, done 2026-12-24

The combined frame, the top view, Clean Plate Club and updates over Wi-Fi. What the plate pictures showed:

- An A1 mini's plate is gold, so it is judged by colour, against the printer's grey base in the same picture.
  A fixed limit failed with slightly warmer colours: it called a print an empty plate
- Right on all 8 parked pictures (grey and white filament, plain and logo plate, three parking heights), and no
  print was called empty in 24 versions with shifted colours and brightness
- Gold, tan and yellow filament are not tried, and it can miss pieces under about 8 mm and the thin line at the
  plate's left edge. So the camera only clears the plate after it has seen that print there
- The camera rides up with the print head, so the hub finds the plate in every picture
- The printer doesn't report the OK button after a print, so that can't be the cue

## 1.3, done 2026-12-24

Filament type and colour in the print log, which can be corrected, and counters per type and colour.

## 1.4, done 2026-12-25

Boards without a camera or a card, and a build for other ESP32-S3 boards with 8 MB PSRAM. A plain XIAO runs 1.7.0.
Still to do: try the current version on a T-Display-S3 and a dev kit.

## 1.6, done: a status screen, and boards that are only a camera

Built. To try: an SH1106 OLED.

- One page layout, from 120x64 up, enlarged by whole numbers so the text stays sharp. Larger screens get a larger %
- Status only: no controls and no camera picture, on purpose
- Later, if someone needs it: color screens on SPI (ST7789, ILI9341). The page already fits them, only the driver is missing

## 1.7, a hub that knows its reels, prints, and is hard to break into

1.7.0 is the first public version. In it: the current ESP-IDF, a count for every reel, signed updates, a better plate check and moving the
axes. The rest is too much for one version, and the parts don't need each other. So each comes out by itself
when it is ready, as 1.7.2, 1.7.3 and so on, about in this order. 1.7.1 has only fixes. Printing from the hub comes last: it moves the
printer and writes to its card.

### A current ESP-IDF: done in 1.7.0

- From ESP-IDF 4.4.7 with the Arduino core 2.0.17 to ESP-IDF 5.5 with a 3.x core. Espressif stopped fixing 4.4 in July 2024,
  security included. The HaLow driver of 3.0 needs 5.4.2 or later. What is built after this is tested once instead of twice
- Measured on a XIAO Sense: 118 KB free at the lowest, with live video and the axes moving. A night with three prints passed. Going from 1.6 to
  1.7 and back over Wi-Fi worked

### Reels

- A count for every reel, under its word, instead of one for every filament. So two open reels of the same filament each
  have their own
- Pick the reel that is on the printer by its word. Later a tag does the same
- Done in 1.6.4: filaments by name, and the hub remembers what the printer calls one. Left from that plan: the closest known
  ones first when the printer reports something new, and the log keeps what the printer reported as well
- An AMS HT gets its own name in the Filament tile. Its number starts at 128, so it would show as
  "AMS 129, slot 1" now.

### Privacy: hide the printer's name

A printer's default name contains part of its serial number, and it is in every screenshot of the page.

- An eye next to the printer's name in the top bar. A tap switches between shown and hidden: an open eye means
  shown, a crossed-out eye means hidden
- Hidden, the bar reads `rhizome:~/printer` instead of the name
- The choice is saved on the hub, so it survives a restart and holds for every browser. It is part of the settings
  export and import
- It holds wherever the name appears: the top bar, the browser tab's title, every page, and the LCD or OLED if the
  name is shown there
- New installs start with the name hidden
- It only changes what is displayed. The name stays readable in Settings, in the logs and in exports, and the
  option says so
- The eye has a text label for screen readers, and is large enough to tap on a phone

Also for privacy:

- A lock in the title bar of every roll-up that shows confidential or personal details, such as names, addresses, serial
  numbers or the Wi-Fi: at a glance, what to leave out of a screenshot. One lock for a whole group where that fits. To
  decide: only a mark, or also a way to hide the details. It goes further than the printer's name

### Signed updates

- Built: over Wi-Fi only firmware signed with one of two keys installs. The everyday key is on the owner's PC, the spare offline on a USB
  stick (owner, 2026-12-28). If the first is lost, the spare signs the update that replaces it. By cable everything goes on
- Done (owner, 2026-12-29): the keys are made, and a hub took a signed 1.7.0 and refused the same file unsigned
- Before each release: `sign_firmware.py check`, and that the hub's page says it only installs signed files

### Tags and feeders

Every reel has its own counter from 1.7 on. This adds NFC tags and a BMCU.

Done in 1.6.4: filaments by name, with "custom" for other makers. The hub remembers what the printer calls a filament.
"New reel" is one step, and every reel gets a word. What follows is the plan it came from, and what is left of it: two open
reels of the same filament, a change in the middle of a print, the old reel put away, closest matches first, tags and an AMS.

The rule: a counter belongs to a named filament, such as "PLA Silk+ Silver", and never to a colour code.
What the printer reports is only a pointer to it, and one filament can have several. A pair of type and colour that the hub
hasn't seen asks once, "Which filament is this?", with the closest known ones first. It never merges by itself: two real
filaments can be nearly the same grey. The owner's log already has three greys, `808080`, `949494` and `A4AAAC`.

Two numbers, because two reels of the same silver are one filament but two reels:

- **Filament**: made from the maker, type, name and colour, so it comes out the same on every hub
- **Reel**: the tag's own number, which no other tag has. Without a tag, a number that the hub makes up. What is left
  belongs to the reel

The page already works this way, and keeps doing so (owner, 2026-12-27): "Since reset" is this reel, "All prints" is
everything ever used of that filament. Reset means a new reel, and gives it a new number without asking. With one
reel of a filament open at a time, nobody needs to think about reels. Only with two open at once does the page
ask which one is on, or a tag tells

"New reel" is one guided step instead of a separate reset, start weight and rename, so none of them gets forgotten:

1. Which filament? The one on the printer is suggested. Or from the list, or "Other"
2. How much is on it? Full (250 g, 500 g, 1 kg), or weighed, less the empty spool
3. Is the old reel empty, or put away for later? Empty ends it. Put away keeps its count
4. A summary, then "Start this reel": it resets the counter, saves the weight and marks the reel as loaded, all or nothing.
   With a reader, a sticker can be tapped here

- Offered when the printer's filament setting changes, and when what is left is less than nothing. Never during a print:
  a change in the middle of one asks how to split it, as below

One record for a spool, however it gets filled in: by name from the list, by hand, from a tag, or from what an AMS
reports. Steps 2 to 4 only add ways to fill it in, so its fields are settled in step 1:

| Field | From the list | OpenTag3D sticker | Printer |
|---|---|---|---|
| Maker, filament, colour name | Yes | To check | Tagged Bambu spools: the filament |
| Type, colour code (a second one for two-colour silk) | Yes | Yes | Yes |
| Filament weight, empty spool weight | Typed in | Yes | To check |
| Tag number | - | Yes | To check |
| What the printer calls it: preset code, type, colour | Learned when it is loaded | Learned | Yes |
| What is left | The hub's own count | The hub's own count | The hub's own count |

The last but one row ties a spool to a print. Without it, silk that the printer reports as plain "PLA" would start a
second counter. Already in the code: `core::addSpool` reads the preset code and the filament's name from the printer
(`preset`, `brand` in `/api/state`), but the print log doesn't use them yet.

In four steps, each useful by itself:

1. Spools, without any reader: planned for 1.7. A list of spools on the page, each with a name, type, colour, start weight, empty spool weight and
   what is left. "Load" marks the one on the printer, and prints count for it. The print log gets a column for the
   spool, at the end as always. Prints without a loaded spool count by type and colour, as now
   - Adding one by name: a list of Bambu Lab's filaments (such as PLA Silk+), then its colours by name (such as Silver).
     The page then shows "PLA Silk+ Silver"
   - "Other" keeps the free type and colour picker, for every other maker. Such a colour has no name, so the page shows
     its swatch and "custom", as in "PETG custom", never a guessed colour name. A name can be added to tell two apart.
     It is a filament like any other: one counter, and the printer's codes only point to it
   - The names and colour codes come from the tables on Bambu Lab's shop pages, not from Bambu Studio's files, whose
     license doesn't go with this one
   - The printer's own screen has only a few colours and no names, so its colour is often only close (owner, 2026-12-27).
     The spool's real colour is the one in the hub. The printer's is kept only to recognize the spool, never shown instead
   - If wanted, "Load" also sets the type and exact colour of the external spool in the printer: only with nothing
     printing and printer controls on. To try on an A1 mini
2. Reader: hold a spool to it to load it. An unknown tag asks once for type, colour and weight
   - PN532 on I2C, on the same two pins as the screen and the sensors: `HUB_NFC` and the pins, off by default. The
     same chip in the reader units, so there is one driver. RC522: shorter range, no I2C on the usual modules. PN5180: only if
     OpenPrintTag (ISO 15693) is wanted, which a PN532 can't read
   - An external spool isn't seen by the printer, so the hub can't notice a change by itself. If the printer's
     setting changes after a spool was loaded, the page asks whether it is still that spool. A colour that is only close is fine
   - A tap during a print doesn't change that print. The page asks whether the spool was changed
3. Write stickers: [OpenTag3D](https://opentag3d.info/spec) (2.004) on NTAG215 or NTAG216. It has type, colour, filament weight and empty
   spool weight, and phones can write it too
   - It has no field for what is left. The hub keeps the count, under the reel's number, and writes a copy to the
     sticker in a second record: filament number, grams used, how many times it was written, and the date. So a reel can move
     to another hub, and other readers still find their OpenTag3D data
   - Written once after a print, never during one, read back to check, and only if it is the same reel. With one reader to
     tap, that happens at the next tap; with a reader at the reel, by itself
   - If the sticker and the hub don't agree, the page shows both and asks. It never adds them up
   - The reel's word goes on the sticker too (owner, 2026-12-27), so the reel, the page and the tag say the same. The word is
     the name for people. The tag's own number is what the hub matches, as words are only unique on one hub: they come
     round again after 2048 reels, and another hub can give the same word
   - A tag from another hub whose word is already in use here keeps it, and the page shows a second word with it, such as
     "velvet maple"
   - A lost or broken sticker: write a new one for that word. The hub then ties the new number to the same reel
   - Its repository is GPL-3.0, so none of its code or its spec.json goes into Rhizome: written from the description
4. Spools in an AMS, AMS Lite or BMCU
   - The hub already shows the slots of an AMS and an AMS Lite and counts per slot in use, tried with made-up data only
   - A spool is loaded into a slot: tap it, then choose the slot. The hub remembers which spool is in which slot
   - AMS and AMS Lite read Bambu Lab's tags themselves. The hub takes the type and colour from the printer and can write
     a sticker. To check first: whether the weight and a number for the spool come along. With that, no tap is needed
   - A BMCU, such as the Panda BMCU-370, has no tag reader, so the hub's reader does it for every spool. If wanted, the
     hub then sets the type and colour of that slot in the printer: only after a tap, only with nothing printing, and
     only with printer controls on. Others do this over the local network with Developer Mode on; to try on an A1 mini
   - Then a reader at every slot, so no tap is needed. Planned as two units, each with two rewinding spool holders and two
     readers, for the BMCU's four slots. A small ESP32 board in each unit reads its two tags (two PN532 on SPI, one
     select pin each) and tells the hub over Wi-Fi which tag is where. Only one reader is on at a time, so the two don't
     disturb each other. The BMCU itself stays as it is. To find out: tag position and distance, that a reader doesn't pick
     up the spool next to it, and how much metal or foil nearby shortens the range
   - Printer firmware updates can break a BMCU. Tags and counters must keep working without one
   - Others to learn from, checked 2026-12-25. Even where the license would allow it, the code is written anew:
     - [OpenSpool](https://github.com/spuder/OpenSpool), one reader: software Apache-2.0 (could be used, with credit), hardware
       CERN-OHL-S-2.0
     - [SpoolSense Scanner](https://github.com/shyd/spoolsense_scanner): Apache-2.0, with LGPL libraries
     - [BambuTagger-AMS-C](https://github.com/Didgitalpunk/BambuTagger-AMS-C), four readers, also for a BMCU: AGPL-3.0, so no code from it
     - [SpoolEase](https://github.com/yanshay/SpoolEase): Apache-2.0 with the Commons Clause, so no code from it
     - [FreeMS](https://github.com/Aptimex/FreeMS), four readers for an AMS: circuit board CC-BY-SA, no license found for the
       software, so no code from it
     - [BMCU 370C firmware](https://github.com/jarczakpawel/BMCU-C-PJARCZAK): no license found, so all rights reserved
     - What Rhizome adds is the count per spool, from its own print log
   - Prints with several filaments: take the grams of each from the slicer's file instead of dividing by printing time
   - Without any of these, the hub reads only the number of a Bambu Lab tag and asks for the rest once. The data on the tag
     is locked, and Rhizome doesn't unlock it. Bambu's tag is never written to
   - To test: an AMS Lite or a BMCU in AMS Lite mode, and one that the printer sees as a full AMS

Three ways to feed the printer, and the page says which one it sees:

- The full AMS way (an AMS HT), the AMS Lite way (an AMS Lite, or a BMCU that acts as one), and spools changed by hand.
  On the owner's A1 mini, going from one to another takes a setting in the printer (AMS Type) and a restart
- The hub does no switching. It reads what the printer reports after it connects again, so there is nothing to set on the hub
- By hand, with up to four spools: name them on the page and mark the loaded one. The printer reports one external spool
  and doesn't notice a change. When the print goes on after a pause, the page asks which spool is on, and the grams
  are split there. No answer means the same spool as before
- One setup that detects and mixes all of them would need other firmware in the printer. That is not part of Rhizome

Any tag or card with a number can mark a spool, a MIFARE Classic card too. Needs the microSD card, for the log and the
spool list. To decide: how many spools (memory), and what happens to the counters by type and colour (they stay, as sums).

### Cameras

- Pair a camera with a QR code (owner, 2026-12-27). "Add a camera" on the hub's page shows a code, and the new board reads it
  with its own camera: it joins the Wi-Fi, gets its name and token, and shows up on the hub. Nothing to type
  - The code has the Wi-Fi details and a pairing secret that works once and ends after 5 minutes. Being logged in to the hub
    and holding the code in front of the board are the two steps. The page says not to photograph or share it
  - To find out: whether the OV2640 and OV3660, with their fixed focus, read a code from a phone's screen, and the memory for a
    decoder such as quirc (ISC license)
  - Without that, the other way round: a camera board that is already on the Wi-Fi shows a code with its address and token
    on its page, the phone's own camera app opens it as a link to the hub, and the hub asks before it adds it
- Without a code: the hub finds "Camera only" boards on the network by itself, and adding one asks only for its token

### A smart switch

- A smart switch for the printer's power: a Shelly first, other makes to be decided. For restarting a printer that hangs, and
  for turning it off after a print. Only switches that work on the local network without a cloud
  - Never during a print or a pause, and only once the nozzle has cooled, because its fan stops with the power
  - Off by default, and it asks before it switches
  - The hub needs its own power supply, or it turns itself off too. The switch must be rated for the printer
  - It doesn't change the AMS type: that is a setting in the printer, and the units have to be swapped by hand

### Controls: move the axes

- Built, and part of 1.7.0 (owner, 2026-12-28): Home, steps and the map. Not in it: heating, filament, one person in control. To test on a hub
- Move X, Y and Z from the hub. Only with nothing printing, the plate marked
  clean and the axes homed; small steps with limits. To find out first: what an A1 mini accepts over the network
- What it looks like (concept of 2026-12-28): a map of the plate with the nozzle's place on it, and a tap goes there; steps of 0.1,
  1, 10 and 50 mm; a Z ruler that ends 10 mm above the plate
  - Why something can't be pressed is always on the page: printing, plate not clean, not homed, nozzle too cold
  - With it: heat the nozzle and the bed, with presets, and load or unload filament with a hot nozzle
  - A Home button comes first. It moves the printer too, so it needs the same checks
- An idea (owner, 2026-12-28), nothing decided: arrows on the printer camera's picture, each on the part that moves. The head goes left, right, up
  and down, the plate toward you and away, so nobody has to know X, Y and Z. See-through, and only while the panel is open. To think
  about: a new picture comes only about every 2 seconds, the arrows can cover the nozzle, and the head and plate move in the picture
- The printer comes first (owner, 2026-12-28). What it reports is the truth, over anything the hub remembers or expects.
  This holds for everything the hub sends: moves, heat, filament, and later a print. In this order:
  1. The printer itself: its errors, its state, its own screen
  2. The person at the page
  3. The hub, which only acts on 2 and only while 1 allows it
  - All of it stays within the [license](LICENSE.md): the owner's own printer, on their own network, in LAN Only mode, no cloud. No
    setting or request switches that off. The hub does nothing the person didn't ask for or turn on
  - No circumvention (owner, 2026-12-28). The hub uses only what the printer offers its owner: the access code it shows, LAN Only
    mode and Developer Mode. It breaks no encryption, gets around no login or authorization, and unlocks no tag. If the
    printer refuses a command, that is the answer, and the hub looks for no way around it
  - If the two don't agree, the hub waits. If that happens in the middle of something, it halts: it drops what it hasn't sent yet
    and says why. It doesn't try again by itself, and goes on only when a person asks
  - Halting means that the hub sends nothing more. It doesn't stop the printer's own work, such as a calibration
- The hub listens before it moves anything (owner, 2026-12-28), and holds back while the printer moves for another reason:
  - A calibration, from the printer's screen or from Bambu Studio. It runs as a job named `auto_cali...`, or shows as a stage such as
    leveling, homing or vibration compensation. The hub reads both already
  - Waiting for a person, a pause, a stop or an error (owner, 2026-12-28). Each one blocks from the moment the printer reports it
    until the printer itself has cleared it, and all the way through, not only at the start:
    - A question on its screen. That can be while nothing is printing: on 2026-12-27 at 19:35, while loading filament, it was error
      07FF-8007, "select Done or Retry", with no print running. So the state alone isn't enough
    - A pause: a print is still on the plate
    - A stop: the printer still parks and cools down by itself, and the plate isn't clean
    - An error or a health message: fixed at the printer
    - The page says which one it is and what to do, and that the answer is given on the printer. The hub never answers, confirms
      or clears anything for the person. Afterwards the plate has to be marked clean and the axes homed again
  - Moves or G-code from another program or the printer's own screen: the printer often repeats a command it got in its
    messages. The hub then drops the known position and asks for homing
  - It checks again right before every single move, not only when the page opens. If in doubt, or without fresh data for a few
    seconds, it doesn't move
  - To find out on the owner's printer: which of these an A1 mini reports, and how fast, above all jogging on its own screen
- Staying inside the printer's own limits (agreed by the owner, 2026-12-28):
  1. A fixed list of commands the hub can send, and no free G-code box. Nothing on it changes the printer's own limits: end
     stops, motor current, speed and acceleration limits, cold-extrusion protection, or saved calibration
  2. Heat never above the maker's rating for the model, nor outside the filament's own range. To confirm first, from Bambu
     Lab's specifications: 300 °C for the nozzle and 80 °C for the bed of an A1 mini
  3. Targets stay inside the 180 mm cube with a margin (owner, 2026-12-28): X and Y from 5 to 175 mm, Z from 10 to 175 mm, so the
     nozzle never comes closer than 10 mm to the plate. After homing it goes up first, then sideways. A target outside is
     refused, not moved to the edge. Homing always uses the printer's own routine, and is the only thing that touches the plate
     - 10 mm doesn't clear a print that is taller. So the plate still has to be marked clean
  4. Fixed, gentle speeds for moves and filament, never faster than the printer's own screen uses
  5. Only on printer models and firmware versions that were tested. After a firmware update of the printer the controls stay
     off until that version was checked
  6. Heat that the hub turned on goes off after about 15 minutes if no print starts. To find out: whether the printer has a
     timeout of its own, because a hub that crashed can't turn anything off
  7. One command at a time: the next one waits for the printer's answer, so a double tap or a slow network can't pile up moves
  8. After a restart or a lost connection nothing is sent again, the position is unknown, and the axes are homed again
  9. One person in control, other browsers only watch. Moves need a login; an API token can't move anything unless allowed
  10. The person confirms what the hub can't see: the plate is on, nothing is in the way, hands are clear
- Done: the lock itself (`include/move_core.h`), tested with made-up reports. Every rule above that the printer or the plate decides. It
  sends nothing; the page lists what would hold a move back. `tools/bambu_move_probe.py` finds out the rest on a real printer
- Seen on the owner's A1 mini, 2026-12-28, homing from its own screen: 26 seconds, and neither the state nor the stage changes. Only
  `mc_print_sub_stage` goes to 1 and back to 0, and the last three bits of `home_flag` show the axes as they get homed. The lock uses both now
  - Doing nothing, the printer is silent for many seconds. So the hub asks for the status right before a move, instead of only
    checking how old the last report is
- It accepts moves over the network (owner's A1 mini, 2026-12-28, Developer Mode on): home, up to 50 mm, and three moves in X and Y, all seen
  - The answer "success" comes after 0.2 seconds and means that the command was taken, not that the move is done
  - Homing took 20 seconds and shows as "moving" 2 seconds after the command. A plain move doesn't show at all. So the hub works
    out how long a move takes from distance and speed, and waits that long before the next one
- Found out (owner's A1 mini, 2026-12-28): it doesn't report where the nozzle is, and moves from its own screen don't show in any
  way: X, Y and Z, twice each way, no report. It also still counts as homed after them. So the hub can only know its own moves
  since it homed, and can't notice that someone used the screen in between
  - Home once, then any number of moves (owner, 2026-12-28: never between two points). No time limit. Home again only when the printer
    doesn't report all axes as homed, and after a print, a calibration, an error, a restart or a lost connection
  - Every move goes to a fixed place, never "10 mm further". The printer keeps track of its own axes, so that place is right even if
    someone used its screen. Before every sideways move the hub sends the height again: nothing happens if it is right,
    and if someone lowered the nozzle it goes up first
  - Tried, 2026-12-28: after X, Y and Z were moved on the printer's own screen, "go to the middle" and "go to 50 mm" went to the right places
  - To try: whether the printer stops reporting the axes as homed when its motors switch off
  - The map says "as far as the hub knows", until the next move
  - Doing nothing, the printer can be silent for 18 seconds

### Printing from the hub

- Print again, or choose a print: start the last file, or one from the list on the printer's own SD card, from the dashboard
  - Only with a click and a second question, printer controls on, nothing printing, no error, and the plate marked clean.
    A start homes the axes, so a print left on the plate can crash the Z axis
  - Show the preview, time and filament before the start, and what is left on the spool if it is known
  - First step: print again. The last print, or any row of the print log, with the same safeguards. No list of the card needed
    - The log gets two columns at the end, the file's place on the card and its plate, so later rows start exactly that file.
      Older rows only have the name: the hub looks for a file of that name and offers it only if it finds one
    - The printer may have deleted the file since, and a file sliced again under the same name is another print. So the hub
      reads the file first and shows its picture, weight and time next to the log's, before the second question
    - The hub keeps its own copy of each print's file on its microSD card, and for "print again" it copies that file back to
      the printer's card and starts it: the exact file, also if the printer deleted it or it was sliced again. Oldest copies go
      first when the card fills up. Agreed by the owner: this is the first time the hub writes to the printer's card,
      and the README has to say so. Without a card in the hub: only the last file, from the printer's own card
    - `tools/bambu_start_probe.py` tries the start command, a copied file, and a file with changed G-code on a real printer.
      Experimental; `--help` shows how to use it. Written, not run yet
    - Before the log gets new columns: make the change of its titles safe against a power cut (review of 1.5.4, B9)
  - The list: name, size and date of the sliced files (`.gcode.3mf`) on the card, read over the printer's file server like
    the running print's file. Other files aren't offered
  - The print uses the filament and plate the file was sliced for. The hub doesn't check what is loaded, and says so
  - To find out first: which start command an A1 mini accepts over the network (it differs between firmware versions), with
    a small file on the owner's printer, and how to list its card
- Prepare files with a slicer on the PC, for the list above. The hub can't slice and doesn't change G-code
  - Described in the README, not built in: OrcaSlicer or Bambu Studio slices with the printer's profile and sends the file to
    the printer's card without printing it. Start, end, layer-change and filament-change G-code come from the slicer's
    printer profile, so a template is applied there. OrcaSlicer also has a command line, for a script with a fixed profile
  - OrcaSlicer is AGPL-3.0: used as a tool, never bundled, and none of its code goes into Rhizome
  - To find out first: that a file sent this way starts from the hub, and whether the printer refuses a file whose
    G-code was changed after slicing (it carries a checksum)
- Drag the preview to spin it in 3D, drawn from the print file's G-code. Needs the whole file from the
  printer (usually 0.4 to 5 MB, up to 14 MB seen), so only on request and preferably not during a print
  - It opens turned the way the plate stands in the printer's camera, about 45 degrees clockwise from the slicer's picture
    (owner, 2026-12-28). That picture is flat and always drawn from the same corner, so it can't be turned itself

## 1.8, hardware

### A picker for do-it-yourself boards

Today the three ready-made files cover a XIAO, a plain ESP32-S3 board and a T-Display-S3. Anything else, a card module or a
screen on a dev kit for one, means building with flags. The picker replaces that:

- One do-it-yourself firmware in which camera, card and screen are settings, not build flags. On the setup page and under
  Settings: which screen (none, SSD1306, SH1106, T-Display-S3, later ST7789 on SPI) and its pins, the card's four pins, the
  camera or none. Stored on the hub, used from the next start
- A wrong choice must not lock anyone out: the web page never depends on these parts, and holding BOOT for 8 seconds still
  erases everything
- Pins that the board needs for itself (flash, PSRAM, USB) can't be chosen
- The ready-made files stay, as the same firmware with the choices filled in for their board
- SPI screens with an ST7789 (240x240 and similar): the page layout fits already, the driver is missing

### Also

- A larger screen on the hub, which could show the code that pairs a camera without a phone. The setup code is done (1.6.7).
  For pairing, a 0.96 inch OLED is too small for a camera with a fixed focus and a 1.9 inch LCD is on the edge; a 2.4 or 2.8
  inch one would do
- A small LiPo pouch cell on the XIAO's battery pads, so the hub stays on while it is moved or the power
  blinks. A protected cell, polarity checked, kept out of the printer's heated enclosure

## 2.0, smart home and data

Everything with MQTT, InfluxDB and other systems. The hub talks to a broker or a database at home only, never to a cloud, and all of
it is off by default.

- First, as the rest needs it: a documented, stable API. Maybe also publishing to an MQTT broker,
  which Home Assistant and Node-RED both read. Off by default
- Home Assistant, next to [ha-bambulab](https://github.com/greghesp/ha-bambulab) (MIT). It connects to
  the printer by itself, also in LAN Only mode, and documents no way for another device to feed it.
  - First: test that the hub, ha-bambulab and Bambu Studio can all be connected to the printer at once
  - Then: give Home Assistant what only the hub knows, such as the "Ready to print" lamp, plate clean
    and the print log. A start is possible today with `/api/state` and a read-only token
  - The hub doesn't pretend to be a printer
- Air quality, all of it here and none in 1.8 (owner, 2026-12-28): sensors that already speak MQTT or are in Home Assistant may be easier than
  wiring one to the hub. To find out first: how a reading gets from there to the hub's dashboard and print log
- SenseCAP Indicator D1Pro as the enclosure's air sensor: CO2, VOC index, temperature and humidity, on the dashboard
  and in the print log. Its sensors are a Sensirion SCD41 and SGP40, plus an AHT20 on a Grove cable
  - Seeed's Home Assistant firmware already sends readings over MQTT (topic `indicator/sensor`), but it needs a broker
  - Proposed: the hub takes those messages itself, with a small receiver: one user name and password, only sensor
    topics, readings only, off by default. No broker, no PC. Any other MQTT sensor on the network could use it
  - A Grove BME688 is attached to this one. Seeed's firmware sends only temp, humidity, co2 and tvoc, so the BME688 needs
    code on both chips: read it on the RP2040 (no I2C address clash with the others), pass it on with one of the free
    packet types (0xB6 to 0xBF), and add its keys to the MQTT message on the ESP32-S3
  - The broker address, user and password are entered on its touch screen, so it can be pointed at the hub
  - In two steps: first the hub's receiver with Seeed's firmware as it is, then the BME688
  - Measure first: memory with one more connection, and how far the case's own heat shifts the temperature
- Only if that way isn't enough: a sensor on the hub itself, over I2C (Grove or Qwiic), starting with a
  [Grove BME688](https://www.seeedstudio.com/Grove-Gas-Sensor-BME688-p-5478.html): enclosure temperature,
  humidity, pressure and gas, on the dashboard and in the print log
  - Pins: D4 (SDA) and D5 (SCL) are free. The camera has its own bus; the microSD card uses D8 to D10 and
    GPIO 21. D0 to D3, D6 and D7 are free too
  - Find sensors at start by their address; nothing shown when none is fitted
  - For VOCs, with one sensor: log the raw gas resistance, and show the ratio to the air in the enclosure before the print.
    It drops when VOCs rise. Humidity and drift during a long print don't cancel this way, so it shows a trend. No score, no ppm
  - The same heater setting always, and a day or two of burn-in first
  - Bosch's open BME68x driver (BSD-3), not the BSEC library: its license doesn't allow handing out firmware
    that contains it
  - Not a safety device: no smoke, fire or CO alarm
- Long-term history on a PC or server, for trends and reports:
  - Node-RED could be the collector: it reads the hub's status and logs (`jobs.csv`, `prints/*.csv`,
    `events.csv`) with the read-only token, and can send alerts
  - A Telegraf template (`telegraf.conf`) as the simple way in: it polls `/api/state` with the read-only
    token and writes to InfluxDB or PostgreSQL, with no code. Same file with a copy-and-fill-in block for
    other DIY sensors, over HTTP or MQTT, such as air quality in the enclosure. Node-RED then only for alerts
  - PostgreSQL suits the print and event records, InfluxDB the 10-second samples. Start with one; decide
    when there is a question that needs the other
  - The hub gets no database code and holds no database password. The microSD card stays the original
- Phone alerts
- Temperature charts
- A guide in the README: reach the hub from outside with a VPN of your own (WireGuard or Tailscale) on something that is always on, such as
  the router, a Raspberry Pi or the Home Assistant machine. Then everything at home is reachable, the hub, Home Assistant and
  the sensors, with no change to Rhizome (owner, 2026-12-29)
- An app for Android, an idea (owner, 2026-12-29). For what the page can't do without HTTPS. The page stays complete without it, and the VPN app does
  the way in from outside
  - Tap a reel's sticker (NFC): the hub opens that reel, puts it on the printer, or asks once what a new one is. No reader to buy or wire
  - Write the sticker: type, color, start weight and the reel's word, and later what is left. The same sticker and the same rules as for a reader
    on the hub, see "Write stickers" under 1.7: read back to check, only the same reel, and the hub's count is the one that holds
  - A QR code as the sticker for those without NFC: it holds the reel's number and word, and the hub makes it for printing. It can't be written
    back to, so what is left is only on the hub
  - The barcode on the box: fills in the maker, type and color of a new reel. From a list on the hub that grows with what the owner enters, not from
    a service on the internet. A barcode is the same on every box of that kind, so it never tells two reels apart
  - Scan the code that pairs a camera, and alerts when a print ends or fails
  - Bambu Lab's own tags: only their number is read, as everywhere in Rhizome. Their data is locked and stays that way, and they are never written to
  - To find out: how it logs in to the hub, whether iPhones can follow, and who signs and hands out the app
- Idea, no commitment (owner, 2026-12-28): a survey tool, so that owners of other printers can help to get theirs supported. It grows out of
  `tools/bambu_lan_probe.py` and runs on their PC, against their own printer in LAN Only mode, with their own access code
  - Read-only: it asks for the status and lists what the printer reports. It sends no print or motion commands
  - It saves one file to share, without the serial number, access code, addresses, names and file names, and shows it before it
    is saved. No network capture and no encryption keys in it: together they can reveal the access code
  - Support for a model is then written and tested by hand. The hub doesn't listen in on other devices, and it never works out
    commands for an unknown machine by itself
  - Printers whose own interface is documented, such as those with Klipper, need no survey

### A notion, not planned

- A YubiKey or an authenticator app as a second step at login. Taken out of 1.7 (owner, 2026-12-28): nothing else may
  wait for this. If it comes, then with HTTPS, as FIDO2 needs it and is the stronger way. The way
  without HTTPS (a key of the owner's own in slot 2, checked by the hub) stays possible
- HTTPS on the hub. The open questions are the memory with the video running, and a certificate that browsers trust. A proxy at home, such as
  Caddy, or a VPN does it today without a change to Rhizome

## 3.0, long range over Wi-Fi HaLow

An idea (owner, 2026-12-28), nothing decided. A printer in a shop or barn that the house Wi-Fi doesn't reach.

- The hub is a XIAO ESP32S3 with a Seeed Wio-WM6180 HaLow board (802.11ah, 902 to 928 MHz, North America only)
- The printer only has 2.4 GHz Wi-Fi. So the hub makes a small 2.4 GHz network of its own for the printer and the cameras in
  the shop, and reaches the house over HaLow. A gateway there joins the home network. The printer is then on a network
  with nothing else on it, and still LAN Only
- The maker's driver needs ESP-IDF 5.4.2 or later, below 6.0. 1.7.0 brings that
- To find out first, in this order:
  1. Two boards and a gateway: how fast, how far, and does the link stay up. Without Rhizome
  2. The gateway. Seeed's boards on both ends, all with the Morse Micro MM6108 (owner, 2026-12-28), because HaLow chips of
     different makers don't always connect to each other. To try: a Raspberry Pi with Seeed's mini PCIe version and
     Morse Micro's OpenWrt, or a second XIAO as the access point
  3. Whether the driver, a compiled library, may be shipped with Rhizome's license
  4. Pins: the board uses SPI, and so does the microSD card
  5. Power: the radio needs 5 V to transmit at full power, so a battery alone isn't enough
  6. Memory for two Wi-Fi drivers, TLS to the printer and video together
- The HaLow link counts as outside (owner, 2026-12-28): it reaches far past the walls, and the box in the shop is unattended
  - The gateway routes and filters, it doesn't bridge. The house can open the hub's page; nothing in the shop can open a
    connection into the house
  - The printer and the cameras can't be reached from the house directly, only through the hub and its login
  - WPA3 with a long password that is used for nothing else, so a stolen box costs one password. See also eFuses under Back burner
  - Nothing in the shop gets a way to the internet
  - Joining by QR code (owner, 2026-12-28), with the pairing from 1.7: the house end shows a code, the shop box's camera reads it.
    The code works once and for a few minutes, and only after a button press at the house end
  - The printer's own camera can read the code too (owner, 2026-12-28): hold the phone with the code over the plate. The hub then
    needs no camera, only its connection to the printer, which is set up first. Not during a print. To find out: whether
    that camera is sharp enough up close, and how large the code has to be
  - Each box gets a key of its own, and the house end can cancel one without touching the others. To find out: whether the
    gateway's software can do that, and whether Wi-Fi Easy Connect, the standard for joining by QR code, works over HaLow
- The hub's code sees only "a network". The HaLow part stays behind a thin layer, so the same code runs on plain Wi-Fi
- Video at a low rate, pictures when the link is slow. Status and controls come first
- The rules for the controls hold here too. A link that drops means that the hub sends nothing more

## Back burner

### eFuses: a board that keeps its secrets

Not in any version (owner, 2026-12-28). It comes back only if another new feature needs it. The likely one is 3.0, where a box stands
unattended. Against attacks over the network it does nothing, and it can't be undone.

- What it stops: someone who has the board in their hands reads the Wi-Fi password, the access code and the token off it, or starts other
  firmware on it
- Encrypted settings and flash encryption belong together: flash encryption alone leaves the settings, and so the passwords, readable.
  Secure boot last, if at all: without its key, not even a cable helps
- Only as a guide for the command line, never in the installer or the ready-made files. A script checks each step, shows what it
  burns, and asks first
- Before that: a bootloader of our own, updates over Wi-Fi and going back proven on an encrypted board, and what USB can still do then.
  The owner has a XIAO ESP32S3 to lose for the test (2026-12-27)
- It doesn't cover the microSD card, or pages without HTTPS

### A tunnel on a board of its own

An idea (owner, 2026-12-29): a second small ESP32-S3 that keeps a WireGuard or Tailscale tunnel open and passes on only the hub's page.

- Not on the hub: with live video it has about 118 KB free, and the one Tailscale client for the ESP32 (MicroLink, not from Tailscale, beta) needs about 100
- WireGuard alone needs a port opened in the router. Tailscale doesn't, but it uses Tailscale's servers to find the way
- It never opens the whole home network, only the hub

## Decided against

- Boards with 4 MB flash and 2 MB PSRAM, such as the "S3 Mini" (ESP32-S3FH4R2). Taken out of 1.8 (owner, 2026-12-28): the firmware on
  ESP-IDF 5.5 is 1.84 MB, and the space for it 1.97 MB. It once built and started in an emulator, never on a real board
- A dongle client (T-Dongle-S3) with the status and an air sensor outside the enclosure. Taken out of 1.8 (owner, 2026-12-28)
- A press of the hub's button before a new device can log in. Skipped (owner, 2026-12-28): it adds little to a long password on a
  local network, doesn't stop someone who listens on it, and means a walk to the hub for every new browser
- Automatic pause or stop because of the plate. Decided against in 1.3: the hub would interfere with the printer's own functions,
  and a false alarm would spoil a print. If it ever comes: off by default, only before the first layer, and only when the
  camera clearly sees a print that was there before. Until then a person starts whatever acts on a print
- Signing in with a wallet or a passkey instead of a password. These need HTTPS or a public address
- A warning during a print that the plate was not marked clean. By then it is too late for the operator
- Asking about the plate only once per print. The popup comes back with every reload until someone marks the
  plate clean, on purpose: it asks for an action, and a missed one can crash the Z axis
