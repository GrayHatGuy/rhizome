# Changelog

1.7.0 is the first version that was published. The ones before it were test builds.

## 1.7.1

- Format card lays the card out the way cards are sold. A card formatted by 1.7.0 works in the hub, but Windows gave it no drive letter, so it
  didn't show up in File Explorer. Such a card is fine: add a letter in Disk Management, or format it again with this version,
  which erases it.
- New: `scripts/merge_cards.py` puts the print logs of two cards together, see "Two cards into one log" in the README.
- Settings, Update names the signed file from the release page. It still named the unsigned one from a build, which a hub refuses.
- Fixed: for up to 90 seconds after joining your Wi-Fi, a new hub's serial log said "Not on your Wi-Fi".
- Without a card, the text no longer sounds as if one was needed.

## 1.7.0 (first public release)

- A count for every reel. When you start a new reel of a filament that is in use, the one before can go on the shelf, with its word
  and what is left on it. Under Filament, "Use" or New reel puts it back on, and it goes on where it stopped. Before, two reels of
  the same filament shared one counter. Going back to 1.6 keeps the print log but forgets the shelf.
- An AMS HT is shown as "AMS HT", not as "AMS 129, slot 1".
- Moving the axes of an A1 mini from the page: Home, buttons for X, Y and Z with steps of 0.1 to 50 mm, and a map of the plate to tap on. It slides
  out under the video, so you can watch. Off until you turn it on
  in Settings. At least 10 mm above the plate and 5 mm from the end of every axis. Read "Moving the axes" in the README first.
- "Check plate now" compares each spot with the plate around it. In daylight a white part could be taken for an empty plate before.
  It also looks when the light is off and the hub may not switch it, and shows what it measured.
- Fixed: after leaving the page during live video, the hub kept its line to the printer's camera open for a while without reading it. That
  could jam the printer's camera until the printer was restarted ("Printer camera stopped sending"). Now it hangs up at once.
- The video no longer stays black for up to a minute after a restart. The hub fetches the first picture by itself and keeps the last one,
  so the page shows it at once, with its age, while a new one is on its way. It says what it is waiting for.
- The hub hangs up on the printer before it restarts, and the page no longer waits forever for an answer that doesn't come.
- The reel you put on the printer stays on until you say otherwise, and the next prints count on it, whatever color Bambu Studio sends. Before, a
  synced print could count as another filament. The hub asks only when the material is another one. Without an AMS.
- You can also say during a print which reel is on.
- Fixed: after a new reel got its right name, prints could still count as the filament the printer reports.
- 7 more of Bambu Lab's filaments with their colors by name: PLA Translucent, PLA Wood, PLA Sparkle, PLA Galaxy, PLA-CF, ABS and TPU 95A HF.
- Format card, in Settings: the hub erases the microSD card and formats it the way it needs. With a card that can't be used yet,
  the dashboard asks. It never does that by itself.
- A microSD card that can't be used: the page says why, such as exFAT, a GPT partition table, or no card that answers. Before, it was "no card"
  for all of them. Cards that are too slow for the usual speed are tried at a lower one.
- The printer's camera is slow when several watch it, such as two hubs and Bambu Studio. The hub now waits up to 40 seconds for a picture as
  long as some of it keeps coming, and otherwise says how much came.
- The hub goes on trying to join your Wi-Fi every 30 seconds, whatever the reason was. Before, it could give up after one refused login
  until the next power cycle, and then looked like a new hub. By cable it now says why, and that the settings are still there.
- Signed updates: over Wi-Fi a hub takes only files signed with one of Rhizome's two keys. By cable anything still goes on. Going back to
  1.6 over Wi-Fi needs a signed copy of it. If you build your own firmware, see HUB_SIGNED_UPDATES in `platformio.ini`.
- The large buffers of encrypted connections are in PSRAM now, instead of the small internal memory.
- Built with ESP-IDF 5.5 and the Arduino core 3.3. The same source still builds with the old ones.
- Camera hardware, beta 7: a new camera case, a box and a lid with two screws. It was printed and fitted on one XIAO ESP32S3 Sense. The case
  from beta 6 and older doesn't fit the board.
- An eye beside the printer's name hides it: the page then says "printer", in every browser. A printer's default name holds part of
  its serial number. Hidden on a new hub; a hub that is updated keeps showing it until you press the eye. Settings, logs and
  exports keep the name.

## 1.6.11

- The dashboard's video shows every camera: a click on the picture goes to the next one, then to the print preview, and
  round again. The Cameras page is gone.
- A right click on the picture, or holding it on a phone, opens a menu: which picture, green or full color, picture in
  picture, the preview from the top, pause, and open the picture. It replaces the buttons below the video. The gear
  among the controls opens it too.

## 1.6.10

- A gear among the controls shows the camera and the preview in the terminal's green, or amber with that look. Full color
  is the default. Each browser remembers it; opened and saved pictures keep their colors.

## 1.6.9

- Resume is off while the printer reports an error or asks something on its screen: the answer is given there. Stop still
  works, and a print you paused yourself resumes as before.

## 1.6.8

- The page looks like an old terminal, with green text on a tube. Settings > Look changes it to amber or plain, for each
  browser. Camera pictures, filament colors, warnings and errors keep their own colors.

## 1.6.7

- First setup: a hub with a screen shows a QR code that joins a phone to the setup network, with the name, the password
  and the address as text beside it.

## 1.6.6

- A new hub password needs at least 16 characters. An older one still works; the page suggests changing it if it is shorter.
- Settings > Hub password changes it, and logs out every browser. Before, that took erasing all settings.
- Passwords are hashed with as many rounds as take the board about 0.7 seconds, instead of 4000. An existing one is hashed
  again at the next login after the update is confirmed. Versions up to 1.6.5 can't read it: going back to one by hand then
  takes erasing the settings with BOOT.
- The setup network's password has 12 characters instead of 10, from more kinds. It changes once with this update.

## 1.6.5

- Update: possible during a print, after a warning. The print goes on without the hub, and its log row continues after the
  restart. Refused only while a pause at a layer is set, as the hub has to send that.

## 1.6.4

- Filament by name: choose one of Bambu Lab's filaments and its color, such as "PLA Silk+ Silver". "Other" keeps the free
  type and color picker, and such a color shows as "custom".
- "New reel" in the Filament tile: says what is on the printer, enters how much is on it and starts its counter from zero,
  in one step. A reel that is already in use can be put back without a reset.
- The hub remembers what the printer calls a filament, usually only a type and a color that is close. The next prints are
  logged and counted under the real name, also when the printer still shows the wrong color.
- Every reel gets a word of its own, such as "velvet", to write on it.

## 1.6.3

- Dashboard: "Ready" and "Not ready", with "Check plate now", are above the video instead of below the controls.
- Dashboard: the top tile is called "Print" instead of "Printer's camera". The video's frame rate and picture size are
  in the Video bar.

## 1.6.2

- Dashboard: "Pause video", "Open picture" and "All cameras" are inside the video's roll-up.

## 1.6.1

- The notice on the setup page, the license and the disclaimer say that a camera-only board needs no printer.

## 1.6.0

- "Camera only": a XIAO ESP32S3 Sense can be set up as a camera for another hub, without a printer. Its page shows
  the camera and hides everything about a printer. Chosen at setup, or later under Settings > What this board is for.
- Each such camera has a name of its own, `rhizome-cam-` and four characters, instead of also being `rhizome.local`.
- The status screen says "Camera only" on such a board.

## 1.5.15

- Network cameras: another XIAO ESP32S3 Sense with Rhizome, set up without a printer, works as a camera for the hub. The
  hub logs in to it with that board's access token.

## 1.5.14

- Dashboard: "Controls" is below the video instead of on top of it, and the video has a roll-up of its own. With the
  video closed, the page asks the printer for no pictures; progress, status and controls stay. Each browser remembers it.

## 1.5.13

- Network cameras: each can have a password. The hub keeps it, sends it only to that
  camera's address, and leaves it out of exported settings.

## 1.5.12

- Settings: the text at "Allow this camera's pictures without login" is about any device that can't log in.

## 1.5.11

- Projects with many plates: the hub stopped reading the print file before it reached the G-code of the printed plate, so it
  showed the first plate's picture and no weight or estimate, and the print wasn't counted. It now reads up to 1 MB
  instead of 192 KB, and still stops as soon as it has what it needs. If it can't tell which plate is printing, it shows no
  picture instead of a wrong one.

## 1.5.10

- The setup, login and "LAN Only" pages show the official logo: the characters, the root and the name.

## 1.5.9

- OLED: many 0.96 inch screens show their top 16 rows in yellow and the rest in blue. The large text ("READY", the
  percentage) started inside the yellow rows and was cut in two colours. Now only the top line and the progress bar are
  in the yellow rows, and everything else starts below them. This holds for the setup page and the other pages too.

## 1.5.8

- XIAO: a 0.96 inch SSD1306 OLED on D4 (SDA) and D5 (SCL) is found by itself and shows the status. Without one the hub
  works as before. `-D HUB_LCD=0` leaves the two pins alone.
- The builds for other ESP32-S3 boards and for the T-Display-S3 have now run on real boards.

## 1.5.7

- Setup: the hub tries up to three times to join your Wi-Fi, and when it can't, the page says whether the network
  wasn't found or the password wasn't accepted. A space that a phone's keyboard added to the network name is left out.

## 1.5.6

- Setup: the hub joins your Wi-Fi while the setup page is still open. The page shows the hub's address, to open next
  to `http://rhizome.local`, which doesn't work on every device. Wrong Wi-Fi details are noticed there and then, and
  nothing is saved.
- "Check plate now": when the hub had to switch the light on and the camera can't tell, it looks a second time before
  it answers. The first look could come before the camera had adjusted to the light.
- "The camera can't tell" names a dark picture as a reason, and says when the light was off before the look.

## 1.5.5

Five reviewers went through 1.5.4, and a sixth checked each finding against the code. This version has the fixes.

Plate and printer:
- Only a person makes the lamp green. Clean Plate Club ends the reminder when the print is gone and says "Camera sees an
  empty plate"; "Ready to print" needs your tap. Before, the camera could mark a plate clean with a gold, yellow or tan
  print still on it, for example after the grey parts next to it were taken off.
- The camera doesn't see the plate's front right corner, about 3 x 7 cm and more after a tall print. The page says so.
- The page says when the printer's light is off, and to turn it on for a look.
- After a connection gap or a hub restart, the hub waits for the printer's new reports. Nothing is shown as ready, and
  no command is sent, because of data from before.
- Pause at a layer is never sent late after a gap, and is dropped when the same file was started again.
- Stop, pause and resume are only for the print the page shows. If another one runs by then, the hub refuses.
- The hub opens the printer's camera only next to a working printer connection. Right after a hub start it could
  connect with LAN Only mode off.
- An answer of "Check plate now" can't be confirmed after 2 minutes or after another print.
- "Check plate now" and Clean Plate Club show the seconds and a bar while the camera looks. If the hub stops answering,
  the dialog says so after 35 seconds.
- The light that the hub switched on for a look goes off again, also if the printer was busy at that moment.
- With an AMS attached, the printer keeps its own model name.

Print log and filament:
- A card that can't be read for a moment no longer wipes the counters or cuts the log during a correction.
- A reset or start weight entered just as a print ends is kept, and it's also saved with less than 20 MB free.
- A print sliced again under the same name is logged with its own weight.
- Changing a counter to a filament with older prints takes only its own prints off the spool.
- Of a file with several plates, only the printed one's picture and weight are used. Names can have 127 bytes.
- Write errors of the card are noticed, and the row is written again later.

Hub:
- A second look for the hub camera at the start can find it.
- One oversized network packet no longer stops the hub from hearing the printer's announcements.
- After weeks of running: the camera page, the session and the printer camera's retry no longer depend on a clock
  that starts again after 49 days.
- Another printer address needs the access code again, so the saved one can't be sent elsewhere. "Reset certificate"
  names the address.
- When the session ends, the login form shows, also in Settings and in front of an open dialog.
- The installer has the license texts of everything inside the firmware.

## 1.5.4

- "Check plate now": asks first, then the hub looks at the plate with the printer's camera and tells what it sees. You confirm
  whether the plate is clean; nothing is marked by itself. A1 mini, only while nothing prints. Works without Clean Plate Club.

## 1.5.3

- What is left is a percentage of a full spool (1 kg, or the size you choose) and no longer of the weight at the reset. A mark on
  the bar shows where the counter was reset. On a new, full spool the mark is at the end.

## 1.5.2

- What is left on a spool is shown in percent, large, and a filament without a start weight has a link to enter it.

## 1.5.1

- Fixed in 1.5.0: the Filament tile showed garbled text instead of the type and color. The log and the counters on the card
  were not affected.
- "Settings file" is now "Export and import settings", and says that firmware goes under Update.

## 1.5.0

- A status screen on the hub, off by default: connection, progress, print name, time left, layer and IP address, and the
  setup network with its password when the hub is new. It only shows things. `HUB_LCD` and its pins are explained in
  `platformio.ini`: SSD1306 and SH1106 OLEDs with 128x64 on I2C.
- A build for the LilyGO T-Display-S3 with its own screen, `hub_tdisplay_s3`. Its second button flips the pages.
- Filament tile, "Add a spool": a start weight by hand for any type and color, also before its first print.

## 1.4.0

- Boards without a camera or a card slot. A new build for other ESP32-S3 boards with 8 MB PSRAM or more:
  `hub_s3_8mb`. See the usage text in `platformio.ini`. Not tried on real boards yet.
- Install from the browser, over USB: `site/` and `scripts/make_site.py`, put on GitHub Pages by the "Installer" workflow.
- The hub looks for its own camera once at start. Without one, "Hub camera" and its settings are left out of the page.
- Without a card slot, the page leaves out the print log and the filament counters.
- `HUB_SD` turns the card on or off in the build. Boards other than the XIAO need its pins too, and the build stops with
  a message if one is missing. The hub's own camera is for the XIAO Sense only.
- An update over Wi-Fi is refused if the file was built for another board. The Hub tile shows the board.
- On a board without PSRAM, or with the wrong build, the serial monitor says so and the hub doesn't start.
- The progress bar, time left and layer are above the picture, with the rest of the print's status.
- Start weight per filament: enter what is on the spool when you reset its counter, or later under Change. The Filament
  tile then shows what is left, in orange below 10 %.
- Without a card, a long print no longer takes up to 60 KB of memory for samples.

## 1.3.11

- After a hub restart the page could show the last print's preview for up to an hour.

## 1.3.10

- No more "Is the plate clean?" once a print has started: it came too late to help. The reminder after a print and
  the "Ready to print" lamp stay, and a start on a plate that wasn't marked clean is still in Recent events.

## 1.3.7

- All controls are in one row. Pause at a layer has its own button, which opens a popup for the layer.

## 1.3.6

- "Controls" is a bar across the top of the picture that opens with a click: stop, pause, speed, light, and a
  place for moving X, Y and Z later.
- Pause at a layer: enter it under Controls, and the hub pauses the print when that layer starts. Needs
  Developer Mode and the hub connected at that moment. It never pauses late.
- The status bar shows the filament and the nozzle: size and temperature.

## 1.3.5

- On a computer the page now looks like on a phone: one column of full-width tiles, as wide as the picture.
- Camera, Preview and Picture in picture are in a row below the picture on every screen, never on it.
- The print log is a list with one block per print, so nothing scrolls sideways.

## 1.3.4

- Filament tile: switch between "Since reset" and "All prints", which adds up the whole log and is never reset.

## 1.3.3

- A print that failed before its first layer counts as 0 g. Earlier totals correct themselves.
- The dashboard and the print log round a print's weight the same way.
- After a power cut, events get their time as soon as the hub knows it, instead of an empty one.
- microSD pins can be set in platformio.ini.

## 1.3.2

- Recent events also shows the hub's own messages: updates, filament corrections, counter resets, imports.
- Downloaded CSV files open in Excel with names in any language.
- Long names are no longer cut in the middle of a letter.

## 1.3.1

- The filament of every print in the log can be set or corrected: click it in the print log.
- "Change" on a counter now corrects the log too, so old prints get their filament there as well.
- Counters are always added up from the log, from each filament's last reset. Resets and changes made with
  1.3.0 start over.
- "Older prints" shows more of the log.

## 1.3.0

- The print log notes each print's filament type and colour, as set on the printer. New columns at the end of
  jobs.csv; the old file is kept as jobs_old.csv.
- Filament tile: grams used per type and colour, counted from the whole print log. Every counter can be reset
  or corrected on its own, or all at once; the log itself stays. Older prints show as "Not recorded" until
  you say what they were.
- Stopped prints show and count the part that was printed, not the whole estimate.

## 1.2.0

- One frame for the printer's camera and the preview. Choose the big picture with Camera and Preview;
  "Picture in picture" shows the other one small on top. Drag the small one to any corner, click it to
  swap. The controls, progress and lamp are above and below the picture. Each browser remembers its choice.
- Top view: with the preview big, click it or press "Top view" to see the plate from above.
- Clean Plate Club (Settings, off at first): after a finished print the hub looks at the parked plate with
  the printer's camera. It marks the plate clean by itself once it has seen the print and then sees it
  gone, and it looks first when someone presses "Plate is clean". A1 mini with a gold plate only.
- Updates over Wi-Fi: Settings > Update takes a firmware file from the browser. If the new version doesn't
  start properly, the hub goes back to the old one by itself.

## 1.0.0 (2026-12-24)

- After a stopped print, the status and the banner both say "Stopped", in orange. The printer doesn't
  tell whether a print failed or was stopped by hand; the event log has its error text.
- Removed the code that moved settings and logs over from the project's first name. Update from 0.10.0 or
  later, and export your settings again: files exported before 0.10.0 no longer import.

## 0.11.1

- The dashboard always shows the printer's camera. The setting for another camera is gone; the Cameras
  page still shows them all, and its button moved from the title bar to below the dashboard's camera.
- `GET /capture` without a number now returns the hub's own camera, for small displays. Add
  `?cam=3` for the printer's. `GET /stream` without a number is the printer's camera.

## 0.11.0

- The print's name, status, progress and controls are now on the preview picture. Stop, pause/resume,
  speed and light are icons. The tiles for temperatures, fans and filament moved below the pictures.
- New "Ready to print" lamp on the preview. It is green only after someone has marked the plate clean,
  no print has started since, and the printer is connected without errors. After a hub restart, or 3
  minutes without the printer, it says "Check the plate" until someone does.
- The preview shows when the last print ended. This needs the print log on the microSD card.
- Pointing at the controls, the lamp and the print's name explains them. On a phone, tap the lamp.

## 0.10.0

- The project is now called Rhizome. The hub's address is `http://rhizome.local`. Saved settings and
  the print log move over by themselves, and settings files exported under the old name still import.

## 0.9.9

- Added a disclaimer: `DISCLAIMER.md`, with a short version in the README, on the setup page and on
  the LAN Only splash screen.

## 0.9.8

- The hub only connects to a printer in LAN Only mode. It listens for the printer's broadcast before
  it connects, disconnects if the mode is turned off, and shows a splash screen until it is on.
  This covers status, commands, the printer's camera and print files.

## 0.9.7

- The Printer tile shows LAN Only mode and Developer Mode, and changes to either are in Recent
  events and events.csv.

## 0.9.6

- The plate reminder and the warning at the start of a print open as a popup too. "Not yet" closes
  it and leaves the banner.

## 0.9.5

- Pause, Stop and Speed are off while the printer calibrates. With Developer Mode on, an
  A1 mini accepts a pause then. It finishes the current step first and may not complete the
  calibration.

## 0.9.4

- After a print, a banner over the preview reminds you to clean the plate until someone presses
  "Plate is clean". If a new print starts before that, the page asks whether the plate is clean
  while there is still time to stop it. The hub can't see the plate or stop the print itself.

## 0.9.3

- A paused print shows a banner over the preview with how long it has been paused, and how many
  times if it was more than once. The time is in the status box too, for prints without a preview.

## 0.9.2

- Printer errors say what they mean, next to the number: on the dashboard, in Recent events, in
  events.csv and in `/api/state` (`printer.faults`). The build takes the descriptions from Bambu
  Studio on the same PC (about 2,500 for the A1 mini). Without it, common codes are still described.
- Every active health message is logged, not only the first.

## 0.9.1

- New icon and logo. The logo spells 竹根, bamboo root, in bamboo; the small icon is its first
  character growing from the root. The logo is on the login and setup pages.

## 0.9.0

- New terminal look. The strip on top is green when the printer is connected, amber while
  connecting and red when it isn't.
- The dashboard's tiles roll up. Closed tiles show their main reading, and the browser remembers
  which ones are open. Temperatures, fans and filament moved above the pictures.
- Settings are grouped by printer, cameras and hub, and roll up the same way.
- Phone layout: Cameras and Settings sit at the bottom of the screen, tiles stack like a menu, and
  the print log is a list instead of a table that scrolls sideways.
- New icon: bamboo growing from its rhizome.

## 0.8.0

- Settings can be exported to a JSON file and imported again, on this hub or another one. Wi-Fi
  details, passwords, the access code and the token are never in the file. Importing a printer
  asks for its access code.

## 0.7.4

- The CSV buttons say when a file has been saved, or why it couldn't be.

## 0.7.3

- The dashboard shows live video only while printing. When idle it takes a snapshot every 10
  seconds (printer's camera 30), which leaves the Wi-Fi free for Bambu Studio's uploads. "Live
  video" turns it on for 5 minutes.
- The hub closes the printer's camera connection as soon as nobody needs it.

## 0.7.2

- The print preview has its own tile beside the camera, the same size.
- The page reloads itself after the hub's firmware was updated.
- Added `VV.md`, the list of tests on real hardware.

## 0.7.1

- Builds on Windows again: `src/stream.h` had the same name as the Arduino core's `Stream.h`
  apart from capitals, so it is now `cam_stream.h`. This broke 0.6.0 and 0.7.0 there.
- Fixed the print log: the column titles were missing from new files, so the table stayed
  empty. Files already on the card are repaired, with the original kept as `<name>_old.csv`.
- A command that the printer refuses for lack of Developer Mode is reported as refused, not as
  unanswered, and no longer appears as a printer error.

## 0.7.0

- Preview picture, filament weight and slicer estimate of the running print, read once from the
  first part of its file on the printer (FTPS). Can be turned off in Settings.
- Print log: `estimated_s`, `filament_g` and `filament_m` added at the end of `jobs.csv`. An
  existing file gets the new header, and the original is kept as `jobs_old.csv`.
- Cameras pause during the read, and it is skipped if memory is low.

## 0.6.0

- Cameras page: the printer's camera and the hub's, plus up to 4 network cameras. Snapshots
  every 10 seconds (printer 20), live video for the camera you select.
- Limits: one camera is read at a time, 300 KB per snapshot, snapshots only while the page is
  open, and none when the hub's memory runs low.
- `/stream`, `/capture` and `/snap` take `?cam=N`. The single network camera of earlier
  versions becomes the first of the four.

## 0.5.0

- Print log on the microSD card (XIAO ESP32S3 Sense): `jobs.csv` with one row per print and
  minimum, average and maximum temperatures and fan speeds, a sample file every 10 seconds per
  print, and `events.csv`.
- The running print survives a hub restart or a lost printer connection.
- The hub sets its clock from pool.ntp.org, which can be turned off in Settings.
- Corrected the Developer Mode note: on an A1 mini the light works without it, speed does not.

## 0.4.1

- Health message 0500-0500-0001-0031 (connected software doesn't match the printer) is shown
  as a plain notice in the Printer box, not as a printer error, and is listed once in events.

## 0.4.0

- The printer's own camera can be the dashboard's video source (A1 and P1 style, port 6000).
  It uses the printer's saved access code and remembered certificate.

## 0.3.0

- Printer controls: pause, resume, stop, light and speed. Off until enabled in Settings,
  login only (the API token stays read-only), Stop asks for confirmation.
- A command is sent once, checked against the printer's state first, and never sent later
  after a lost connection. The dashboard shows whether the printer accepted it.
- Recent printer firmware needs Developer Mode for these.
- Host tests pass. The controls are not yet verified on a printer.

## 0.2.2

- The dashboard draws only complete camera pictures, so a slow or dropped connection no
  longer leaves a partial one on screen. It reconnects after 2 seconds instead of 5.
- The hub discards pictures that lack the JPEG end marker and takes another.
- Slow viewers get 2.5 seconds per picture instead of 1.5 before they are dropped.
- The Hub box counts damaged pictures and dropped viewers, and the monitor says why a
  viewer was dropped.
- Events show the health message code instead of only a count.

## 0.2.1

- Fixed a restart loop that kept the setup network from appearing. A single low reading on
  the BOOT pin could erase the settings and restart at once instead of after 8 seconds.
- The setup network is checked after starting and retried if it failed. The monitor now
  shows why the board last restarted.

## 0.2.0

- Webcam on the dashboard, from the hub's own XIAO Sense camera or from another
  board on the network.
- `/stream` (video, up to 3 viewers) and `/capture` (one picture). Both need a login or
  token; `/capture` can be opened to the network for devices that can't log in.
- Settings saved by 0.1.0 are kept.
- Compiles; decoder and streaming logic pass host tests. Not yet verified on hardware.

## 0.1.0

- New hub firmware for the XIAO ESP32S3: printer data over MQTT, network discovery,
  password-protected web dashboard, JSON API.
- Compiles and passes host tests. Not yet verified on hardware.
