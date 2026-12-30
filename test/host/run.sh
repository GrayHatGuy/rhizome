#!/bin/bash
# Host tests. Usage: test/host/run.sh [ArduinoJson/src folder] [mqtt_messages.jsonl]
set -e
cd "$(dirname "$0")/../.."
v="$(sed -n 's/.*BR_VERSION "\(.*\)"/\1/p' include/version.h)"
grep -q "const PAGE=\"$v\"" web/index.html || { echo "PAGE in web/index.html must be $v"; exit 1; }
# Windows ignores case in file names: none of ours may match an Arduino core header.
for f in src/*.h include/*.h; do
  case "$(basename "$f" | tr 'A-Z' 'a-z')" in
    arduino.h|binary.h|client.h|esp.h|hardwareserial.h|ipaddress.h|macaddress.h|print.h|printable.h|server.h|stream.h|streamstring.h|udp.h|usb.h|wcharacter.h|wire.h|wifi.h|wifiudp.h|wificlient.h|wifiserver.h|sd.h|fs.h|spi.h|update.h|preferences.h|dnsserver.h|httpclient.h|espmdns.h)
      echo "$f has the same name as an Arduino header on Windows"; exit 1 ;;
  esac
done
AJ="${1:-.pio/libdeps/hub_xiao_s3/ArduinoJson/src}"
out="$(mktemp)"
g++ -std=gnu++11 -Wall -Wextra -g -fsanitize=address,undefined -Iinclude -I"$AJ" test/host/test_core.cpp -o "$out"
"$out" "${@:2}"
g++ -std=gnu++11 -Wall -Wextra -g -fsanitize=address,undefined -Iinclude -I"$AJ" test/host/test_history.cpp -o "$out"
"$out"
g++ -std=gnu++11 -Wall -Wextra -Wno-misleading-indentation -g -fsanitize=address,undefined -Iinclude -I"$AJ" test/host/test_move.cpp -o "$out"
"$out"
g++ -std=gnu++11 -Wall -Wextra -g -fsanitize=address,undefined -Iinclude -I"$AJ" test/host/test_backup.cpp -o "$out"
"$out"
g++ -std=gnu++11 -Wall -Wextra -O1 -g -fsanitize=address,undefined -Iinclude test/host/test_plate.cpp -o "$out"
"$out"
g++ -std=gnu++11 -Wall -Wextra -g -fsanitize=address,undefined -Iinclude -I"$AJ" test/host/test_screen.cpp -o "$out"
"$out"
g++ -std=gnu++11 -Wall -Wextra -g -fsanitize=address,undefined -Iinclude test/host/test_print_file.cpp -o "$out" -lz
tmp="$(mktemp -d)"
python3 test/host/test_merge_cards.py
python3 test/host/make_samples.py "$tmp"
"$out" "$tmp"/*.3mf
g++ -std=gnu++11 -Wall -Wextra -Wno-unused-parameter -g -fsanitize=address,undefined -Itest/host/fake -Iinclude -Isrc -I"$AJ" test/host/test_card.cpp -o "$out" -lz
"$out" "$tmp"/sizes.gcode.3mf "$tmp"/again.dat
sed 's/plateLookAt(jpg, len, k);/fakeLook(k);/' src/plate_cam.cpp > "$tmp/plate_cam_test.inc"
g++ -std=gnu++11 -Wall -Wextra -Wno-unused-parameter -g -fsanitize=address,undefined -Itest/host/fake -Iinclude -Isrc -I"$AJ" -I"$tmp" test/host/test_plate_cam.cpp -o "$out"
"$out"
python3 - "$tmp" <<'PY'
import sys
s = open('src/printer.cpp', encoding='utf-8').read()
a, b = s.index('static core::MoveLock moveLockNow('), s.index('static void askStatus(const char* serial) {')
open(sys.argv[1] + '/move_part.inc', 'w', encoding='utf-8').write(s[a:b])
PY
g++ -std=gnu++11 -Wall -Wextra -Wno-misleading-indentation -g -fsanitize=address,undefined -Iinclude -I"$AJ" -I"$tmp" test/host/test_move_off.cpp -o "$out"
"$out"
