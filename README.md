# Rhizome

<img src="docs/logo-black.svg" alt="Rhizome: the Chinese characters for bamboo root, drawn as bamboo, on a root with the name growing from it" width="320">

A local hub for Bambu Lab printers that runs on a Seeed XIAO ESP32S3 (plain or Sense) or another ESP32-S3 board with 8 MB PSRAM.
It keeps one connection to the printer and shows everything the printer reports on a web
page that works on a computer or phone. Nothing goes through a cloud service. The one internet request is
for the time (pool.ntp.org), and it can be turned off.

> **Use it only on your own network, and only with your own printer in LAN Only mode.** A camera-only board needs no
> printer. Using it with Bambu
> Lab's cloud, or on any other party's network or service, may break their terms of use. Not
> affiliated with Bambu Lab, and without any warranty. Read the [disclaimer](DISCLAIMER.md) first.

**Status:** tested on one XIAO ESP32S3 Sense with one A1 mini (firmware 01.09), white and grey PLA. Other printers
are untested. A plain XIAO ESP32S3 was set up once with 1.7.0, from the browser installer, and connected to the same printer. A LilyGO
T-Display-S3 and an ESP32-S3 dev kit (16 MB flash) ran an earlier version, 1.5, without a printer. 1.7 hasn't been tried on them.
What was tested, and what wasn't, is in [VV.md](VV.md).

**License:** free for personal and educational use. No commercial use, no military or law enforcement use, and only on
a local network, and any printer must be in LAN Only mode. The source is available, but this is not an "open source" license
in the usual sense. See [LICENSE.md](LICENSE.md).

**Commercial use?** Licenses are for sale. Open an [issue](https://github.com/GrayHatGuy/rhizome/issues/new) with the title "Commercial license",
without private details, because issues are public.

![Printing Rhizome's own camera parts, in the green terminal look: the progress, the printer's camera with a small 3D view of the plate, and the controls. The printer's name is painted over](docs/dashboard-print.png)

A new hub looks like this, with the video in full color until you pick the green picture. Settings > Look also has amber and
plain, which the other pictures show.

![The whole dashboard during a print, with every section rolled up: each title line shows the reading that matters. The printer's name is painted over](docs/dashboard.png)

## Why Rhizome

> "…as we enjoy great advantages from the inventions of others, we should be glad of an opportunity to serve others by
> any invention of ours; and this we should do freely and generously."
>
> Benjamin Franklin, *Autobiography*, on why he refused a patent for his stove

Rhizome is free for personal and educational use, with its full source, so others can learn from it and build on it.

**How it started.** I bought an A1 mini, and it refused to connect to the cloud. I contacted support, and the problem was
never solved. So I switched the printer to LAN Only mode, and I was free. Rhizome is what I built next.

I also wanted a better page to work with. The official apps show a lot, but often not the one thing I needed, or why a
button was greyed out. Rhizome tries to put what matters first, say why, and look like something I'd want to keep open
all day.

**Your printer should work without someone else's server.** A printer that depends on a cloud service depends on that
company's servers, accounts and decisions. When the cloud is down, you shouldn't lose sight or control of a machine on
your own desk. Rhizome runs on a small board in your home, needs no account, and keeps its data on your own memory card.
It works with no internet connection at all.

**LAN Only mode shouldn't mean fewer features.** Taking a printer off the cloud leaves few tools for watching it,
controlling it and keeping records. Rhizome fills that gap:

- **Equipment historian:** every print is logged with its result, time, temperatures, fan and filament, with samples as
  CSV files
- **Event log and live data:** errors in plain words, a saved event history, and every field the printer sends,
  searchable
- **Filament store:** filaments by name, what each has used and what is left, and a word for every reel to write on it
- **Cameras:** the printer's camera, one on the hub, and up to four on the network: click the video to go through them
- **Video overlay:** progress over the live picture, with a picture-in-picture preview of the part
- **Clean Plate Club:** a reminder, with a camera check, so a new print doesn't start on an old one
- **Controls:** pause, resume, stop, speed, light, and pause at a layer
- **Status screen:** an optional small display on the hub
- **Yours to keep and extend:** settings backup, updates over Wi-Fi, a JSON API, and the full source to read and change

How it was made is under [How it was worked out](#how-it-was-worked-out) and
[Made with AI assistance](#made-with-ai-assistance).

## What it does

- Dashboard: job stage, progress, temperatures, fans, speed, filament and AMS, errors,
  events, nozzle, light, camera settings and firmware versions
- "All data from the printer": every field the printer sent, searchable, with recent changes in bold
- Finds printers from their network broadcast, so you only type the access code
- Live webcam view, from the camera on a XIAO ESP32S3 Sense or on other such
  boards on the network
- Preview picture, filament weight and slicer estimate, read from the print file on the printer
- "Ready to print" lamp: green once you have marked the plate clean and the printer has no errors.
  It goes by what you told the hub, so still look at the plate before you print
- Pause at a layer, for example to put in a nut or change the filament. The hub sends the pause when the printer
  reports that layer, so a second or two of it may already be printed. For an exact place, add the pause in the slicer
- Clean Plate Club, off at first: looks at the plate with the printer's camera after a print (A1 mini, gold plate) and
  ends the reminder when the print is gone. Only you can say that the plate is clean: the camera doesn't see the
  front right corner, and it can miss gold, yellow or tan prints and pieces under about 8 mm. Tried with white and
  grey PLA
- "Check plate now": the same look when you ask for it, with your confirmation
- Print log on a microSD card, with the filament used, by name and color, and what is left on the reel. Every reel gets a
  word of its own to write on it
- Status screen on the hub, if you add one: progress, print name, time left, IP address, and the setup password
- Updates over Wi-Fi from a file in your browser, with a way back if the new version doesn't start. Only signed files are taken
- JSON API with a read-only token for other devices

By default the hub only reads. It sends the printer two status queries (`pushall`,
`get_version`) and nothing else until you turn on printer controls.

## Printer controls

Turn these on in Settings to pause, resume or stop a print, switch the light and change the
speed. On an A1 mini with firmware 01.09 only the light works as it is. The printer refused
speed and pause until Developer Mode is on, which you set at the printer; resume and stop are
the same kind of command. With Developer Mode on, the printer no longer checks where commands come from, so
keep the access code private.

If the printer pauses itself with an error or a question, answer it on the printer. Resume stays off until then.

### Moving the axes

A second switch in Settings, off by default, lets the page home an A1 mini and move X, Y and Z. It needs Developer Mode, nothing
printing, no error and the plate marked clean. It was tried with printer firmware 01.09.00.00 and works only with that version.

- Home once, then move as often as you like, with the X, Y and Z buttons or a tap on the plate's map
- The nozzle stays at least 10 mm above the plate and 5 mm from the end of every axis. Only homing goes lower
- If the printer reports anything unexpected, the hub sends nothing more, says why, and asks you to home again
- **Stay next to the printer, with the plate empty and hands clear.** The hub can't stop a move that has begun. The printer's power
  switch can. The hub uses commands that Bambu Lab doesn't document for this: see [DISCLAIMER.md](DISCLAIMER.md)

There are no controls for temperatures, fans or raw G-code, on purpose. The hub never acts on a print by itself: a pause at a layer is one that you set.

## Install

You need one of these boards, with its Wi-Fi antenna attached if it has a connector for one:

| Board | Build | Hub camera and microSD card |
|---|---|---|
| Seeed XIAO ESP32S3, plain or Sense | `hub_xiao_s3` | Used if fitted, and so is a [0.96 inch SSD1306 OLED](#oled-on-a-xiao): SDA to D4, SCL to D5, VCC to 3V3, GND to GND |
| Other ESP32-S3 with at least 8 MB PSRAM and 8 MB flash (N8R8, N16R8, N16R16) | `hub_s3_8mb` | No camera. Card off, can be turned on |
| LilyGO T-Display-S3 | `hub_tdisplay_s3` | No camera, no card. Status on its screen |

There is a ready-made file for each of the three. 1.7 has run on the XIAO, plain and Sense. The other two boards ran 1.5. For other pins or parts, a card
module or a screen on a dev kit for one, build it yourself: `platformio.ini` explains every flag and has examples.
A picker that sets this up without building is planned, see [ROADMAP.md](ROADMAP.md).

A board with 2 MB PSRAM (R2, most "S3 Mini" boards) or none can't run the hub. See
[Minimum requirements](#minimum-requirements).

**From the browser, the easy way:** open the [installer](https://grayhatguy.github.io/rhizome/) in Chrome, Edge or
Firefox (151 or newer) on a computer, with the board on a USB cable. Its firmware describes only common printer errors
and shows the number for the rest, see [Error descriptions](#error-descriptions).

**Later updates** go over Wi-Fi. Download the file for your board from the [releases](https://github.com/GrayHatGuy/rhizome/releases), the one
that ends in `-signed.bin`, and choose it in Settings, Update. The hub takes only files signed by Rhizome that way, and it never looks for
updates by itself. If you build your own firmware, see `HUB_SIGNED_UPDATES` in `platformio.ini`. By cable anything goes on.

**From the source**, with PlatformIO. The first build downloads a lot: allow for 10 GB of free space.

    pio run -e hub_xiao_s3 -t upload
    pio device monitor

Then, either way:

1. The monitor, "Logs & Console" in the installer, or the hub's own screen shows a setup network name and password. With a screen, scan its QR code
   with a phone's camera to join. Or join that network by hand and open
   `http://192.168.4.1`.
2. Enter your 2.4 GHz Wi-Fi details and choose a hub password, at least 16 characters. A few words are easiest. The hub joins your Wi-Fi and the page shows its
   address there, or says that the details were wrong. Then the hub restarts.
3. On your home Wi-Fi, open that address or `http://rhizome.local`. The name doesn't work on every device, Android
   phones for one. If you missed the address: it is in the monitor, on the hub's screen if it has one, and in your
   router's device list under `rhizome`.
4. In Settings, pick your printer, enter its LAN access code and save.

![The Settings page: printer, cameras and hub. The name, the address and the Wi-Fi network are painted over](docs/settings.png)

On a phone, use "Add to Home Screen" to open the dashboard like an app.

To clear all settings, hold BOOT for 8 seconds while the hub is running. Old passwords can stay behind in the chip, so before you
give the board away, connect it by cable and let the installer erase everything.
If the hub can't join Wi-Fi for a minute after starting, the setup network comes back.

### OLED on a XIAO

Optional. A 0.96 inch SSD1306 module with four I2C pins needs four wires and no setting. Unplug the board while you connect them.

| OLED | XIAO | Where, seen from the front with USB at the top |
|---|---|---|
| GND | GND | Right side, 2nd from the top |
| VCC | 3V3 | Right side, 3rd from the top |
| SDA | D4 (GPIO5) | Left side, 5th from the top |
| SCL | D5 (GPIO6) | Left side, 6th from the top |

```
            USB
        +---------+
     D0 |         | 5V
     D1 |         | GND   -> OLED GND
     D2 |         | 3V3   -> OLED VCC
     D3 |         | D10
SDA  D4 |         | D9
SCL  D5 |         | D8
     D6 |         | D7
        +---------+
```

Go by the names printed on the module: some have GND and VCC the other way round. Use 3V3, not 5V.

## Minimum requirements

| Part | Needs |
|---|---|
| Board | ESP32-S3 with 8 MB flash and 8 MB PSRAM (R8 or R16 in the module's name), 2.4 GHz Wi-Fi |
| microSD card, optional | FAT32, 32 GB or smaller. XIAO Sense: its own slot. Other boards: a 3.3 V card module on SPI, 4 pins, set with `HUB_SD=1` and the `HUB_SD_` flags |
| Hub camera, optional | XIAO ESP32S3 Sense only, with its own camera (OV2640, OV3660 or OV5640). Other boards have none; they can still show the printer's camera and up to 4 network cameras |
| Screen, optional | At least 128x64 pixels. XIAO: a 0.96 inch SSD1306 OLED on I2C is found by itself: VCC to 3V3, GND to GND, SDA to D4, SCL to D5. An SH1106, other pins and other boards: set with `HUB_LCD` and the `HUB_LCD_` flags. T-Display-S3: its own screen. Status only, no controls and no video |

Without a card there is no print log and no filament counter. Everything else works the same. `platformio.ini` explains the flags.

## API

Create a token in Settings, then send it as `Authorization: Bearer <token>`.

| Path | Returns |
|---|---|
| `GET /api/state` | Hub health, connection state, decoded printer data, events |
| `GET /api/raw` | Complete printer state, merged from all messages |
| `GET /preview.png` | Preview picture of the running print |
| `GET /api/history` | Card state and figures for the running print |
| `POST /api/filament` | `{"type":"PLA","color":"808080"}` resets a counter and forgets its start weight, `{"all":true}` does that for all. `"reset":true,"start_g":1000` resets it with a new start weight; `"start_g"` alone only sets the weight, 0 removes it, `"size_g"` is what a full spool holds; the totals of the whole log (`filament_total` in `/api/history`) stay. With `to_type` and `to_color` it corrects the log: one print if its `end` and `name` are given, else all prints of that counter. Login only `"to_type"` and `"to_color"` say what it really is: with `"new_reel":true` and `"start_g"` as a new reel, with `"load":true` as one in use |
| `GET /api/file?name=jobs.csv` | A log file. Add `&tail=16000` for only the last lines |
| `GET /api/cams` | Camera list with numbers, picture age and errors. Keeps snapshots running for 15 seconds, unless you add `?idle=1` |
| `GET /snap?cam=N` | Latest snapshot of camera N |
| `GET /stream` | Live video (MJPEG), up to 3 viewers. The printer's camera, or add `?cam=N` |
| `GET /capture` | One JPEG picture from the hub's own camera, or add `?cam=N` |

## Camera

The dashboard's video shows one camera at a time. Click the picture for the next camera, and after the last one for the
print preview. Right-click it, or hold it on a phone, to pick a picture from a menu, turn it green or pause it. The printer's
camera is always there, and the hub's if it has one; add
up to 4 network cameras in Settings.

- **Printer's camera**: the camera built into an A1 or P1 series printer. The dashboard starts
  with this one. An A1 mini sends about one 1680x1080 picture every 2 seconds. It gets very slow when several watch it at once,
  such as Bambu Studio, a second hub and this one. Close the others, and it recovers by itself.
- **Hub camera**: a XIAO ESP32S3 Sense with its camera fitted. It turns on when someone is watching
  and off 30 seconds later.
- **Network cameras**: other XIAO ESP32S3 Sense boards that you added. The hub fetches their `/capture` pictures and
  shares them, so viewers need only the hub's login.

The dashboard shows live video while printing and snapshots when the printer is idle, to keep
the Wi-Fi free for Bambu Studio.

The hub camera's defaults are 640x480 and at most 10 pictures per second.

To show it on a device that can't log in, turn on "Allow this camera's pictures without login" and use the hub's
`/capture` address there.

### More cameras

One hub is enough for a printer. For more views, put the same Rhizome firmware on another XIAO ESP32S3 Sense and use it as
a camera only:

1. Install Rhizome on it. At setup, choose "Camera only, for another hub". A board that is already set up can be switched
   under Settings > What this board is for
2. Its page then shows only the camera, at `rhizome-cam-` and four characters, such as `rhizome-cam-A1B2.local`. Reserve
   its IP address in your router, so it stays the same
3. On that board, open Settings > Access token and create one
4. On the hub, open Settings > Network cameras and enter the address and the token, up to 4 cameras

This has been tried with one such camera. Several at once haven't been tried (C6 in [VV.md](VV.md)). The hub finding
such cameras by itself is planned.

### Case and mount (beta)

Printable files for a camera case, a pole bracket, a bracket for an A1 mini's Z head, a desk stand and a frame for the
OLED are in [hardware/camera](hardware/camera/README.md). They are a beta (7): all parts have been
printed on an A1 mini and fit together, but nothing has been tested under load with a camera yet. Print the dovetail fit test first: it's
the first plate. Free and source-available, under
[CC BY-NC-SA 4.0](hardware/camera/LICENSE.txt), a different license from the firmware's.

[![Download the 3MF for Bambu Studio](docs/download-3mf.svg)](https://github.com/GrayHatGuy/rhizome/raw/main/hardware/camera/Rhizome_camera_stand_A1mini.3mf)

[![Download the STL files, for any slicer](docs/download-stl.svg)](https://github.com/GrayHatGuy/rhizome/releases/latest/download/rhizome-camera-stl.zip)
[![Download the STEP files, for CAD](docs/download-step.svg)](https://github.com/GrayHatGuy/rhizome/releases/latest/download/rhizome-camera-step.zip)
[![Download all files](docs/download-all.svg)](https://github.com/GrayHatGuy/rhizome/releases/latest/download/rhizome-camera-all.zip)

[![The camera case on its beam, with the OLED frame, as a drawing](hardware/camera/images/camera-with-lcd.png)](hardware/camera/README.md)

## Print log

Put a microSD card in the XIAO ESP32S3 Sense, with the power off. If the page says that the card can't be used, let the hub format it:
Settings, microSD card, Format card. That erases everything on it. The hub needs FAT32 with an MBR partition table, and Windows often
makes a GPT one. That looks fine on a PC and in the printer, but the hub can't read it.
A card that 1.7.0 formatted gets no drive letter in Windows. It is fine: add one in Disk Management, with a right click on its partition and Change Drive Letter and Paths.
On a board without a slot you can wire up a card module (SPI). Set its pins in `platformio.ini`, and `HUB_SD=1` if it
isn't a XIAO.

| File in `/rhizome` | Contents |
|---|---|
| `jobs.csv` | One row per print: times, result, pauses, errors, layers, slicer estimate, filament weight, type and colour, and minimum, average and maximum nozzle, bed and fan values |
| `prints/<start>.csv` | A sample every 10 seconds during that print |
| `jobs.bak` | The log as it was before the last filament correction |
| `filament.json` | Where each filament counter starts, the start weights, the reels' words, and what the printer calls each filament. Delete it with `filament.old` to count the whole log again |
| `events.csv` | Printer states, stages, errors, connections and commands, with a type column to filter on |

Averages are weighted by time and cover actual printing; heating, calibration and pauses are
timed separately. `max_dev` is the largest distance from the target, `pct_off5` the share of
time more than 5 degrees off, `pct0` and `pct100` the share of time a fan was off or at full
speed. Times are local. The printer reports fans in 15 steps, so they read 0, 7, 13 ... 100.
It doesn't say whether a print failed or was stopped by hand, so both are "stopped or failed".

The printer can't see an external spool, and its own screen offers only a few colors. So tell the hub what is really on it:
"New reel" in the Filament tile. Choose one of Bambu Lab's filaments and its color by name, or "Other" with any type and
color, and enter how much is on it. The counter starts from zero, and the reel gets a word such as "velvet": write it on the
reel. Prints are then logged under that name, whatever color the printer shows or Bambu Studio sends with a print.

Without an AMS, the reel you put on stays on until you say otherwise. **When you change it, tell the hub:** press "New reel" and choose a new one,
one that is in use, or one from the shelf. The hub notices by itself only when the material is another one, such as PETG after PLA. The Filament
tile shows which reel a print counts on. That holds for the whole print, so with a change in the middle of one, all of it counts for the
last choice. To correct one print, click its filament in the print log. With an AMS, each slot goes by the type and color that it reports,
and the weight is divided by printing time.

To see what is left, enter the start weight when you reset a counter for a new spool, later under Change, or by hand with
"Add a spool": the filament only,
without the empty spool. The percentage is of a full spool, 1 kg unless you choose another size, and a mark on the bar shows
where you reset the counter. Every reel has a counter of its own, and a running print is counted when it ends.
Prints without a slicer weight aren't counted, and a print that failed before its first layer counts as nothing.

Data is written once a minute, so a power cut loses at most the last minute.

### Two cards into one log

Did two hubs watch the same printer, or was the card swapped? `scripts/merge_cards.py` puts two print logs together. Copy the `rhizome`
folder of each card to your PC, then:

```
python scripts/merge_cards.py KEEP ADD OUT
```

`KEEP` is the copy whose reels and reel words stay, `ADD` the other one, and `OUT` a new folder for the result. Prints that both have count
once. It only reads the two copies, and writes a report of what it added. With no print running and the hub unplugged, rename the `rhizome` folder on the card and
copy the result there as `rhizome`. Keep the old folder until the page looks right. It needs Python 3.8 or later.

## Security

- It only works with the printer in LAN Only mode. The hub reads the mode from the printer's
  broadcast (UDP 2021) and makes no connection to it while the mode is off. If it hears no broadcast
  within 12 seconds, for example across separate networks, it connects and shows "Not known yet".
- With Developer Mode on, any device on your network that has the access code can control the
  printer. The Printer tile shows whether it is on.
- The access code and passwords are never sent back by the web interface, but they are
  stored unencrypted in the board's flash. Anyone holding the board could read them.
- The page uses plain HTTP, so someone already on your network could intercept the login.
  Don't forward the hub to the internet. Use a VPN for remote access.
- The printer's certificate is remembered at the first connection. If it changes, the hub
  stops and asks before sending the access code again.
- An exported settings file (Settings > Export and import settings) has no Wi-Fi details, passwords, access
  code or token, but it does show the printer's serial number and your local addresses, so
  don't post it. Importing a printer always asks for its access code, so the saved code never
  goes to an address that came from a file.

## Development

Fixes, printable parts, test results and bug reports are welcome: see [CONTRIBUTING.md](CONTRIBUTING.md) first.

Hardware test results are in [VV.md](VV.md).

    test/host/run.sh [ArduinoJson/src] [mqtt_messages.jsonl]

runs the decoder tests on a PC and can replay a capture made with `tools/bambu_lan_probe.py`,
a read-only survey of a printer's open ports, topics and camera.

`tools/bambu_start_probe.py` is experimental and for development of the next version: it starts a real print from
the printer's card, after you typed "start". The hub doesn't use it. It can damage a printer and may affect
your warranty or break Bambu Lab's terms, and it comes without any warranty. `--help` shows its manual: read the warning there before you use it.

### Browser installer

    python scripts/make_site.py --serve

builds the firmware without Bambu Lab's texts and opens the installer on this PC at `http://localhost:8000`. Run it in the
PlatformIO terminal. On GitHub, the "Installer" workflow does the same and puts it on GitHub Pages.

### Error descriptions

The printer sends only error numbers. The build reads what they mean from the list that Bambu
Studio keeps on your PC, so use Studio with your printer once before you build. The build prints
`Error texts: ...` with the number it found. For a printer other than the A1 mini, change
`custom_error_list` in `platformio.ini`. After Studio downloads a newer list, build again.

The texts are Bambu Lab's and are not in this repository. They are in the firmware you build, so
set `custom_error_list = none` before building firmware to publish. The browser installer does this by itself.

## Planned

See [ROADMAP.md](ROADMAP.md).

## How it was worked out

Everything here was learned from one A1 mini, owned by the author, in LAN Only mode on a home network:

1. **Listen.** The printer announces itself on the network. That gives its address, model and mode.
2. **Scan.** Nmap showed which ports are open. Rhizome uses three: status and commands (8883), files (990) and the
   camera (6000).
3. **Connect.** A small script logged in with the access code from the printer's own screen. The printer's TLS
   certificate contains its serial number, which is also the address for its messages.
4. **Record.** Wireshark captured the script's own session. The script saved its own encryption keys, so its messages
   could be read and matched to what the printer was doing.
5. **Build.** The hub's decoder was written from those messages and is tested against made-up examples of them.

No encryption was broken and no login was bypassed. The hub signs in with the code the printer shows its owner, and
remembers the printer's certificate. If that ever changes, the hub stops and asks.

The survey script is [tools/bambu_lan_probe.py](tools/bambu_lan_probe.py), so you can repeat this on your own printer.
Don't share its results: they can reveal your access code.

## Made with AI assistance

Rhizome's code and its camera hardware were designed with the help of Claude, Anthropic's AI model, under the creative
and technical direction of a human, GrayHatGuy. He set the goals, made the design decisions, and tested it on his own
printer and boards.

Code from other projects is listed in [THIRD-PARTY.md](THIRD-PARTY.md). What was tested, and what wasn't, is in
[VV.md](VV.md).

## About

<a href="docs/gray-hat-guy/README.md"><img src="docs/gray-hat-guy/gray-hat-guy-steampunk-full.svg" alt="GrayHatGuy logo: a figure in a gray hat and hood, with gears for eyes that spell GUY" width="200"></a>

Rhizome is made by [GrayHatGuy](https://github.com/GrayHatGuy). The logo files are in
[docs/gray-hat-guy](docs/gray-hat-guy/README.md).

## License and credits

Rhizome Personal and Educational License 1.0, based on the text of Apache-2.0 with added restrictions, see
[LICENSE.md](LICENSE.md). `src/camera.cpp` and `src/cam_stream.cpp`
are adapted from Espressif's CameraWebServer example
(Apache-2.0), in Seeed Studio's variant for the XIAO ESP32S3 Sense. All parts by others are in [THIRD-PARTY.md](THIRD-PARTY.md).

Commercial use? Ask for a license: open an issue with the title "Commercial license". Issues are public, so leave out
anything confidential.

The printable hardware in [hardware/camera](hardware/camera) has a different license, [CC BY-NC-SA 4.0](hardware/camera/LICENSE.txt).
