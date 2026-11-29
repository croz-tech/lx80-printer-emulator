# Epson LX-80 printer emulator for ESP32

Firmware that turns an ESP32 DevKit into an Epson LX-80 9-pin dot-matrix printer on a
legacy computer's Centronics parallel port. Everything the host prints is rendered as the
LX-80 would print it and stored in the ESP32's flash, where you can view and download it
from a web browser.

## Features

* **Full LX-80 command set** as documented in the [Epson LX-80 User's Manual](https://epson.com/Support/Printers/Impact-Printers/LX-Series/Epson-LX-80/s/SPT_C102#manuals) (appendix B):
  pica / elite / condensed / condensed-elite, expanded (SO and ESC W), emphasized,
  double-strike, italic, underline, super/subscript, NLQ with ESC a justification,
  Master Select (ESC !), 11 international character sets (ESC R), the 32 special
  graphics characters (ESC m 4), user-defined characters (ESC & / ESC % / ESC :),
  line spacing (ESC 0/1/2/3/A/J), form length (ESC C), skip-over-perforation (ESC N/O),
  margins (ESC l/Q), horizontal and vertical tabs including channels (ESC D/B/b//, ESC e, ESC f),
  bit-image graphics in all seven densities (ESC K/L/Y/Z/\*), ESC ? re-mapping,
  9-pin graphics (ESC ^), high-order control codes 128-159, italic characters 160-254,
  DC1/DC3 select, CAN, DEL, BS, BEL, /INIT and /AUTO FEED lines.
* **Output**: each page as a **PNG** (compressed, typically 10-100 KB) or **BMP** (uncompressed,
  about 550 KB) image at 216 dpi, plus a UTF-8 **text** file of each job, and optionally the
  **raw** printer data (.prn), which you can feed back in later.
* **Web interface**: browse, preview, download and delete prints; storage free and used;
  printer "DIP switch" settings; output format; sound; Wi-Fi setup; built-in self-test page;
  upload a .prn file to print it.
* **Wi-Fi**: an open access point `LX80-Printer` for setup (with a captive portal), then joins
  your secured network. It is also reachable as `http://lx80.local`.
* **Printer sound** through a MAX98357 I2S amplifier module, synthesised from the head pin firing, the carriage stepper,
  the paper feed and the beeper. Optional real-speed mode paces the host like a real LX-80 (about 100 cps).
* **Status LED**: slow blink = access-point mode, fast blink = connecting, steady = connected,
  flickers while print data arrives.
* **Wi-Fi reset button**: hold for 3 s to forget the network and return to access-point mode
  (the DevKit's BOOT button works too).
* **Out of storage** is reported to the host as *paper out* (PE high, /ERROR low, SLCT low,
  and BUSY stays high after the next byte), so the computer waits; printing resumes when you delete prints from the web page.

## Additional Documentation
* While the circuit is explained below, more information on the schematic, PCB and parts list are in [hardware.md](./hardware/hardware.md)
* For a 3d printable enclosure see [case.md](./case/case.md)

## Pin assignment (ESP32 DevKit / WROOM-32, 30- or 38-pin)

| Signal            | Direction    | ESP32 GPIO | DB-25 (PC) | Centronics-36 |
|-------------------|--------------|-----------:|-----------:|--------------:|
| /STROBE           | host → ESP32 | 13         | 1          | 1             |
| D0 … D7           | host → ESP32 | 26, 5, 34, 35, 32, 33, 27, 14 | 2 … 9 | 2 … 9 |
| /ACKNLG           | ESP32 → host | 17         | 10         | 10            |
| BUSY              | ESP32 → host | 16 (clears the BUSY flip-flop U4) | 11 | 11 |
| PE (paper end)    | ESP32 → host | 18         | 12         | 12            |
| SLCT (online)     | ESP32 → host | 19         | 13         | 13            |
| /AUTO FEED XT     | host → ESP32 | 22         | 14         | 14            |
| /ERROR            | ESP32 → host | 21         | 15         | 32            |
| /INIT             | host → ESP32 | 4          | 16         | 31            |
| GND               | —            | GND        | 18 – 25    | 16, 19 – 30   |
| Sound: I2S BCLK / LRCLK / DIN | output | 15 / 12 / 25 |  |              |
| Status LED        | output       | 2 (on-board LED) |      |               |
| Wi-Fi reset button| input        | 23 to GND (and BOOT / GPIO0) | |          |

The pins are defined in `src/config.h`. All of them are available on the common 30-pin
DevKit boards as well as the 38-pin ones. GPIO 16/17 are used, so the board must be a
WROOM module without PSRAM (WROVER modules use those pins for PSRAM).

GPIO12 is not used for data. It selects the flash voltage at reset, so if a data line held it
high the ESP32 would fail to boot. It carries the sound's LRCLK output instead, which nothing
drives at reset; a 10 kΩ pull-down from GPIO12 to GND makes sure of that. GPIO5 and GPIO14 briefly output a signal while the
ESP32 boots. Fit a 330 Ω-1 kΩ series resistor between the level shifter and each of these two
pins so the two outputs can't fight during that moment.

BUSY is not driven by a GPIO directly: it comes from a flip-flop (U4) that /STROBE sets in
hardware, and GPIO16 clears it (see below).

## Wiring (30-pin ESP32 DevKit)

The parallel port is 5 V TTL and the ESP32 is **not** 5 V tolerant, so every signal goes
through a level shifter. Four chips do the work:

| Chip | Type | Supply | Job |
|---|---|---|---|
| U1 | 74LVC573 | 3.3 V | latches the data byte and shifts it down to 3.3 V |
| U2 | 74LVC245 | 3.3 V | shifts /STROBE, /INIT and /AUTOFEED down to 3.3 V |
| U3 | 74HCT245 | 5 V | shifts /ACK, PE, SLCT and /ERROR up to 5 V |
| U4 | 74HCT74 | 5 V | the BUSY flip-flop |

### How the handshake works

To send a byte, the computer waits for BUSY to be low, puts the byte on D0-D7 and pulses
/STROBE low for about a microsecond. A fast computer (a DOS PC printing through the BIOS, or
Windows 95) then checks BUSY and changes the data lines within a few microseconds. That is
quicker than an ESP32 interrupt can be relied on to respond, so U1 and U4 do the
time-critical part in hardware, as a real printer does:

1. /STROBE going low sets the U4 flip-flop at once, so BUSY goes high within nanoseconds and
   the computer waits.
2. U4's /Q output drives U1's latch enable, so the same moment freezes the byte in U1.
3. The ESP32's /STROBE interrupt reads the frozen byte at leisure, stores it, pulses /ACK
   and then pulses U4's /CLR (GPIO16): BUSY goes low and U1 is ready for the next byte.
4. If the ESP32's buffer is full, it simply waits before step 3, and the computer waits
   with it.

If /STROBE is still low when the ESP32 is ready (a computer interrupted mid-strobe can hold it
low for a long time), the firmware waits for it to go high before clearing U4: while /STROBE is
low it holds U4's preset input, which overrides the clear. `src/parallel_port.h` describes
the firmware side in more detail.

U4 must be a **74HCT74**, not a 74HC74. GPIO16 drives its /CLR input directly with 3.3 V,
which an HCT part reads as high (anything over 2.0 V) but an HC part at 5 V does not (it needs
3.5 V).

The emulator takes the printer's place, so fit a **36-way Centronics female socket**
(a "printer-side" panel or PCB socket) and plug in the computer's existing printer cable. The
pin numbers below are the Centronics pins as used on the LX-80 itself (manual, appendix I).
For a computer with a DB-25 port the cable maps the signals across; see the pin table above.

ESP32 connections below use the labels printed on 30-pin DevKit boards (`D26` = GPIO26,
`3V3`, `VIN`, `GND`). The order of the header pins differs between board makers, so go by the
printed labels rather than by position.

### Data lines: U1, 74LVC573 (VCC = 3.3 V)

```
 Centronics-36 socket          U1  74LVC573                       ESP32 DevKit
                         ┌────────────────────────┐
              GND ───────┤ 1  /OE          VCC 20 ├─────── 3V3   (+100 nF to GND)
 pin 2  D0 ──────────────┤ 2  D0            Q0  19├──────────────────────── D26
 pin 3  D1 ──────────────┤ 3  D1            Q1  18├──── 1 kΩ ────────────── D5
 pin 4  D2 ──────────────┤ 4  D2            Q2  17├──────────────────────── D34
 pin 5  D3 ──────────────┤ 5  D3            Q3  16├──────────────────────── D35
 pin 6  D4 ──────────────┤ 6  D4            Q4  15├──────────────────────── D32
 pin 7  D5 ──────────────┤ 7  D5            Q5  14├──────────────────────── D33
 pin 8  D6 ──────────────┤ 8  D6            Q6  13├──────────────────────── D27
 pin 9  D7 ──────────────┤ 9  D7            Q7  12├──── 1 kΩ ────────────── D14
              GND ───────┤ 10 GND           LE  11├──── U4 pin 6 (/Q1)
                         └────────────────────────┘
```

The 573 numbers its pins differently from the 245: D0 on pin 2 comes out as Q0 on **pin 19**.
While LE is high (BUSY low) the latch is transparent; it holds the byte while LE is low.

### Control inputs: U2, 74LVC245 (VCC = 3.3 V)

```
 Centronics-36 socket              U2  74LVC245                   ESP32 DevKit
                             ┌────────────────────────┐
                  3V3 ───────┤ 1  DIR          VCC 20 ├─── 3V3   (+100 nF to GND)
 pin 1  /STROBE ──────●──────┤ 2  A1            /OE 19├─── GND
 pin 31 /INIT ────────●──────┤ 3  A2            B1  18├──────────────────── D13
 pin 14 /AUTOFEED ────●──────┤ 4  A3            B2  17├──────────────────── D4
                      │      │ 5  A4            B3  16├──────────────────── D22
                 4.7 kΩ to   │ 6  A5            B4  15├── not connected
                 VIN (5 V)   │ 7  A6            B5  14├── not connected
                 on each line│ 8  A7            B6  13├── not connected
                             │ 9  A8            B7  12├── not connected
                  GND ───────┤ 10 GND           B8  11├── not connected
                             └────────────────────────┘
                 A4-A8 (pins 5-9): tie to GND
```

The pull-ups go to 5 V (`VIN`), not 3V3, because these lines are on the computer side of
the level shifter. They keep /STROBE, /INIT and /AUTOFEED high when the computer is switched off
or unplugged, so the emulator does not see phantom data or resets. They also give a proper 5 V
high to computers whose port outputs can only pull low. Pulling up to 3V3 instead would let the
computer's 5 V high push current into the ESP32's 3.3 V supply. The 74LVC245 inputs are 5 V
tolerant, so this is safe.

A computer that is switched off but still connected can hold these lines low, and plugging the
cable in or out, or switching the computer on or off, can glitch /STROBE. The firmware copes with
both:

- A "job" that puts nothing on paper, such as a few stray bytes, is discarded. Its files are
  deleted and its job number is reused.
- The self-test page and files printed from the web page ignore /AUTOFEED, so they are never
  double-spaced by the state of the computer's port.
- Empty files left behind by a restart in the middle of a job are deleted at start-up.

### Status outputs: U3, 74HCT245 (VCC = 5 V)

```
 ESP32 DevKit                      U3  74HCT245                   Centronics-36 socket
                             ┌────────────────────────┐
            VIN (5 V) ───────┤ 1  DIR          VCC 20 ├─── VIN (5 V)  (+100 nF to GND)
 GND (spare) ────────────────┤ 2  A1            /OE 19├─── GND
 D17  /ACK ──────────────────┤ 3  A2            B1  18├── not connected
 D18  PE ────────────────────┤ 4  A3            B2  17├──────────────────── pin 10 /ACK
 D19  SLCT ──────────────────┤ 5  A4            B3  16├──────────────────── pin 12 PE
 D21  /ERROR ────────────────┤ 6  A5            B4  15├──────────────────── pin 13 SLCT
                  GND ───────┤ 7  A6            B5  14├──────────────────── pin 32 /ERROR
                  GND ───────┤ 8  A7            B6  13├── not connected
                  GND ───────┤ 9  A8            B7  12├── not connected
                  GND ───────┤ 10 GND           B8  11├── not connected
                             └────────────────────────┘
```

### BUSY flip-flop: U4, 74HCT74 (VCC = 5 V)

```
                                   U4  74HCT74
                             ┌────────────────────────┐
 D16 ──────────●─────────────┤ 1  /CLR1        VCC 14 ├─── VIN (5 V)  (+100 nF to GND)
               │      GND ───┤ 2  D1         /CLR2 13 ├─── VIN (5 V)
      10 kΩ to 3V3    GND ───┤ 3  CLK1          D2 12 ├─── GND
 pin 1  /STROBE ─────────────┤ 4  /PRE1       CLK2 11 ├─── GND
 pin 11 BUSY ────────────────┤ 5  Q1         /PRE2 10 ├─── VIN (5 V)
 U1 pin 11 (LE) ─────────────┤ 6  /Q1           Q2  9 ├── not connected
                      GND ───┤ 7  GND          /Q2  8 ├── not connected
                             └────────────────────────┘
```

* /STROBE goes to U4 pin 4 **and** to U2 pin 2 as before: the same node, with its 4.7 kΩ
  pull-up to 5 V. U4 sets BUSY on it, and the ESP32 still gets an interrupt from it through U2.
* U4 runs at 5 V, so Q1 drives the BUSY pin of the socket directly, and /Q1 (0-5 V) into the
  5 V-tolerant LE input of U1 is fine. The 3.3 V output of GPIO16 is a valid high for an HCT
  input, so D16 connects straight to /CLR1 without a level shifter.
* The 10 kΩ pull-up keeps /CLR1 high while the ESP32 is starting up, when GPIO16 is not yet
  driven.
* The second flip-flop is unused: its /PRE2 and /CLR2 go to 5 V, D2 and CLK2 to GND.

### Ground, power and the rest

```
 Centronics pins 16, 19-30, 33 (GND) ────────────── ESP32 GND  (and GND of U1-U4)
 Centronics pin 17 (chassis) ─────────────────────── cable shield / enclosure, if metal
 Centronics pins 18, 34, 35, 36 ─────────────────── not connected

 D15 ─────────────────────── MAX98357 BCLK
 D12 ──────────●──────────── MAX98357 LRC         (10 kΩ from D12 to GND)
 D25 ─────────────────────── MAX98357 DIN
 VIN (5 V) ───────────────── MAX98357 VIN         (+100-470 µF to GND near the module)
 GND ─────────────────────── MAX98357 GND
                             MAX98357 + and − ──► speaker, 4-8 Ω
                             MAX98357 SD, GAIN: leave unconnected

 D23 ──── push button ──── GND        (Wi-Fi reset; internal pull-up, hold 3 s)
 D2  ──── on-board blue LED           (external: D2 ── 330 Ω ── LED ── GND)
```

* Sound: the MAX98357 converts the digital audio and drives the speaker itself, so no analogue
  signal leaves the ESP32 for Wi-Fi noise to get into. Connect the speaker between the
  module's + and − terminals only: it is a bridged output, and neither terminal may go to
  GND. On the usual breakout boards, SD left open plays the average of both channels and
  GAIN left open gives 9 dB. Set the loudness with the volume setting. Keep the speaker leads away from
  the parallel cable.
* Power the board from USB (or 5 V into `VIN`); `VIN` then carries 5 V for U3, U4 and the
  MAX98357. Never power anything from the parallel port, and leave Centronics pin 18 (+5 V on
  a real printer) unconnected.
* The 1 kΩ resistors on `D5` and `D14` matter: those two pins briefly drive a signal while the
  ESP32 boots, and the resistor stops them fighting the level shifter. Anything from 330 Ω to
  1 kΩ will do.
* Fit a 100 nF ceramic capacitor between VCC and GND right at each chip.
* For U2 and U3, a 74LVC244/74LVC125 and a 74HCT244/74HCT125 can be used instead (different
  pinouts). U1 must be a 74LVC573 and U4 a 74HCT74. Tie every unused input to GND.
* Keep the parallel cable short (under 2 m) and the ground connection solid. The data is
  latched by U1 on the falling edge of /STROBE.

## First use

1. Power up. The LED blinks slowly and an open Wi-Fi network **LX80-Printer** appears.
2. Join it; the setup page opens automatically (otherwise browse to `http://192.168.4.1`).
3. *Network* tab → *Scan for networks* → choose yours → password → *Connect*.
   The page shows the new address. The access point turns off a minute after the connection
   succeeds, once no device is connected to it.
4. Open `http://lx80.local` (or the IP shown) from your normal network.
5. *Prints* → *Print self-test page* checks everything without the legacy computer.

If the saved network cannot be joined (wrong password, or away from home), the
`LX80-Printer` access point comes back automatically after 40 s so you can reconfigure.

## Settings

| Setting | Meaning |
|---|---|
| Save pages as images / format | PNG (recommended) or BMP, one file per page `jobNNNNN-pNN.png` |
| Save text | `jobNNNNN.txt`: printed characters with layout, form feeds become `\f` |
| Save raw | `jobNNNNN.prn`: the exact bytes received |
| Crop | end each page image ¼" below the last printed line instead of the full form length |
| Top-of-form offset | paper above the first print line in each page image (default ¼"; 0, 1/6", 1/3" or ½" also available). Each image is still exactly one form long, so on a full 66-line form the last line or two continue on the next image, just as they would cross the perforation on real paper. Use 0 for such documents. |
| Job idle time | a job (one set of files) ends after this many seconds without data; a job that printed nothing is discarded |
| Sound / volume / real speed | printer noise through the MAX98357; volume is logarithmic, 0.4 dB per step over a 40 dB range (100 = full, 75 = −10 dB, 50 = −20 dB, 0 = off, default 75); real speed throttles the host to LX-80 speed |
| DIP switches | character set, 11"/12" forms, NLQ, condensed, auto LF, slashed zero, beeper, DC1/DC3 |
| Host name / time zone | mDNS name and POSIX TZ string used for file times (clock comes from NTP) |

### Time zone

The time zone is a POSIX TZ string. It gives the standard-time name and offset, then optionally the
daylight-saving name and the rules for when it starts and ends. The offset is *west* of UTC, so
places east of Greenwich have a minus sign. The default is UK time. Some common ones:

| Location | TZ string |
|---|---|
| UK (London) | `GMT0BST,M3.5.0/1,M10.5.0` |
| Central Europe (Paris, Berlin, Rome) | `CET-1CEST,M3.5.0,M10.5.0/3` |
| US Eastern (New York) | `EST5EDT,M3.2.0,M11.1.0` |
| US Central (Chicago) | `CST6CDT,M3.2.0,M11.1.0` |
| US Mountain (Denver) | `MST7MDT,M3.2.0,M11.1.0` |
| Arizona (no daylight saving) | `MST7` |
| US Pacific (San Francisco, Los Angeles) | `PST8PDT,M3.2.0,M11.1.0` |
| India | `IST-5:30` |
| Japan | `JST-9` |
| Australia Eastern (Sydney, Melbourne) | `AEST-10AEDT,M10.1.0,M4.1.0/3` |
| New Zealand | `NZST-12NZDT,M9.5.0,M4.1.0/3` |

For anywhere else:

- **On Linux or macOS**, the string is the last line of the zone's file in the system time zone
  database. For example, `tail -n1 /usr/share/zoneinfo/America/Los_Angeles` prints the Pacific
  string. Zone names follow the `Region/City` pattern; `ls /usr/share/zoneinfo` lists them.
- **Online**, the [posix_tz_db](https://github.com/nayarsystems/posix_tz_db) project publishes a
  table (`zones.csv`, also as JSON) that maps every `Region/City` zone name to its POSIX string.

Paste the string into the time zone setting and save; it takes effect at once. An empty setting
returns to UK time.

## Flashing the prebuilt firmware

Ready-to-flash binaries are in `firmware/` (checksums in `firmware/SHA256SUMS`):

| File | Flash address | Contents |
|---|---|---|
| `lx80-emulator-full.bin` | `0x0` | **Everything in one image**: the easiest option |
| `bootloader.bin` | `0x1000` | ESP32 second-stage bootloader |
| `partitions.bin` | `0x8000` | partition table (from `partitions.csv`) |
| `boot_app0.bin` | `0xE000` | boot-partition selector |
| `firmware.bin` | `0x10000` | the emulator application |

The image is for an ESP32 (not S2/S3/C3) with 4 MB flash, DIO mode, 40 MHz.

### USB serial driver and permissions

The DevKit's USB chip is usually a CH340 (sometimes a CP2102).

* **Linux** has the drivers built in. The board appears as `/dev/ttyUSB0`. Your user must be in
  the `dialout` group: `sudo usermod -aG dialout $USER`, then log out and back in.
* **Windows / macOS**: install the CH340 driver from WCH (wch-ic.com) or the CP210x driver from
  Silicon Labs if the board does not show up as a COM port or `/dev/cu.*` device.

### Option A: esptool (any OS)

Install esptool (Python 3.8 or newer is required):

```
python3 -m pip install --user esptool          # Windows: py -m pip install esptool
```

On Debian/Ubuntu, where the system Python blocks `pip install`, use a virtual environment:

```
sudo apt install python3-venv
python3 -m venv ~/esptool-venv
~/esptool-venv/bin/pip install esptool         # then run ~/esptool-venv/bin/esptool
```

Flash the single image (replace the port with `COM3`, `/dev/cu.usbserial-xxxx`, etc.):

```
esptool --chip esp32 --port /dev/ttyUSB0 --baud 921600 write-flash 0x0 firmware/lx80-emulator-full.bin
```

Older esptool versions (v4 and earlier) spell the command `esptool.py ... write_flash`.
If the board was previously running other firmware, you can wipe old settings and data first with
`esptool --port /dev/ttyUSB0 erase-flash`. The print store is formatted automatically on first boot.
If the upload does not start, hold the board's **BOOT** button while it says "Connecting…".

### Option B: in the browser

In Chrome or Edge, open the Espressif web flasher <https://espressif.github.io/esptool-js/>,
press *Connect*, choose the board's serial port, add `lx80-emulator-full.bin` at address `0x0`
and press *Program*.

## Building from source

The firmware is built with [PlatformIO](https://platformio.org) using the Arduino framework.
The exact versions are pinned in `platformio.ini`: platform `espressif32@7.1.3`, which brings the
ESP32 Arduino core 2.0.17 (ESP-IDF 4.4) and the Xtensa GCC toolchain. PlatformIO downloads these
itself the first time you build (about 1 GB, a few minutes).

### 1. Install PlatformIO

You need Python 3.8 or newer.

**Linux (Debian/Ubuntu).** Use the official installer script, which creates its own Python
environment in `~/.platformio/penv`:

```
sudo apt install python3 python3-venv curl
curl -fsSL -o get-platformio.py https://raw.githubusercontent.com/platformio/platformio-core-installer/master/get-platformio.py
python3 get-platformio.py
echo 'export PATH="$PATH:$HOME/.platformio/penv/bin"' >> ~/.bashrc && source ~/.bashrc
pio --version
```

Or install it into a virtual environment yourself:

```
python3 -m venv ~/.local/share/pio-venv
~/.local/share/pio-venv/bin/pip install platformio
~/.local/share/pio-venv/bin/pio --version     # optionally add that bin folder to PATH
```

**Windows / macOS.** Install Python 3 from python.org (on Windows tick *Add python.exe to PATH*),
then run `python3 -m pip install platformio` (Windows: `py -m pip install platformio`).

**Any OS, graphical.** Install [Visual Studio Code](https://code.visualstudio.com) and the
*PlatformIO IDE* extension, then *File → Open Folder* on this project. The build, upload and
monitor buttons are in the blue status bar.

Also set up the USB serial driver and permissions described above.

### 2. Build

From the project folder (the one containing `platformio.ini`):

```
pio run
```

The output is in `.pio/build/esp32dev/`: `bootloader.bin`, `partitions.bin` and `firmware.bin`.

### 3. Flash and watch the log

```
pio run -t upload                              # add --upload-port COM3 etc. if needed
pio device monitor                             # serial log at 115200 baud, Ctrl+C to quit
```

`pio run -t upload` writes the bootloader, partition table, `boot_app0.bin` and the application.
`partitions.csv` gives 1.75 MB to the firmware and about 2.2 MB to LittleFS for prints.
Flashing a different partition table erases any stored prints.

### 4. Refresh the prebuilt binaries (optional)

After changing the source, regenerate the files in `firmware/`:

```
B=.pio/build/esp32dev
cp $B/bootloader.bin $B/partitions.bin $B/firmware.bin firmware/
cp ~/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin firmware/
esptool --chip esp32 merge-bin -o firmware/lx80-emulator-full.bin \
  --flash-mode dio --flash-freq 40m --flash-size 4MB \
  0x1000 firmware/bootloader.bin 0x8000 firmware/partitions.bin \
  0xe000 firmware/boot_app0.bin 0x10000 firmware/firmware.bin
(cd firmware && sha256sum *.bin > SHA256SUMS)
```

### Testing on a PC

`tools/host` builds the emulation core natively, without an ESP32. It needs a C++17 compiler and
make (`sudo apt install build-essential` on Debian/Ubuntu). It renders a print file to PNG/BMP/TXT:

```
cd tools/host && make
mkdir -p out
./lx80host - out/selftest           # built-in self-test page
./lx80host capture.prn out/job      # any captured printer data
./lx80host -b -c capture.prn out/x  # BMP output, cropped pages
```

## Notes and limitations

* The character shapes are a 5×7 dot-matrix design laid out on the LX-80's 9-pin, 12-position
  cell (with descenders, half-dot spacing, italic slant and NLQ smoothing). They are not a copy
  of Epson's ROM font. The 32 special graphics characters (box drawing, blocks, card suits,
  arrows) are approximations, because the manual only shows them as pictures.
* Dot positions, pitches, line spacing, graphics densities and page geometry follow the manual
  exactly (216 dpi raster, 1/72" dots).
* The ACK pulse is 6 µs (`ACK_PULSE_US`); the manual quotes about 12 µs. Increase it if an
  old host misses acknowledgements.
* Full justification (ESC a 3) applies to lines that wrap automatically; lines ended by CR
  are left-aligned, as on the real printer.
* **Diagnosing communication problems.** The serial console (USB, 115200 baud) logs every job
  and ends it with a summary of the handshake: how often and for how long BUSY was held
  because the buffer was full, the longest pause between bytes from the computer, and the
  number of "long strobes" (strobes still low when BUSY was due to be released; these are
  handled, but show the computer was interrupted mid-strobe). The same figures are in
  `/api/status` under `port`.
* A light grey dot pattern behind pictures printed from Windows is the printer driver's
  halftoning of a background that is not pure white; it is in the data Windows sends. Set
  *Dithering* to *None* in the printer's *Graphics* properties, or use a pure white background.

## License

Copyright (c) 2026 Steve Crozier.

This project is licensed under the **[PolyForm Noncommercial License 1.0.0](LICENSE.md)**:

* You may use, copy, modify and share it, and publish your own forks, for any **non-commercial**
  purpose: personal, hobby, research, education, or use by charities and public institutions.
* Anyone who passes on the software or a work based on it must include the license terms (or
  their URL) and the line `Required Notice: Copyright (c) 2026 Steve Crozier`.
* **Commercial use is not permitted**, including selling the firmware or devices running it.
  For a commercial licence, contact the copyright holder.

Source files carry `SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0` headers.

### Third-party components

The compiled firmware in `firmware/` also contains third-party software under its own licenses,
which this project's license does not change:

* [Arduino core for the ESP32](https://github.com/espressif/arduino-esp32): LGPL 2.1
* [ESP-IDF](https://github.com/espressif/esp-idf): Apache 2.0, including its bundled components

The complete source for this project, which is needed to rebuild and relink the firmware, is provided in this repository.

The Epson LX-80 User's Manual used as the reference for the emulation is Epson's copyrighted
document and is not distributed with this project. You can download it from Epson's support site:
<https://epson.com/Support/Printers/Impact-Printers/LX-Series/Epson-LX-80/s/SPT_C102#manuals>

Epson and LX-80 are trademarks of Seiko Epson
Corporation; this project is not affiliated with or endorsed by Epson.
