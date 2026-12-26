# Dingqi laser GRBL host

A C++17 Linux and Windows application/library for a Nano running **GRBL 1.1**,
intended for a Rock 4 or other computer. The Qt image application imports and
processes raster images and exports dot-raster G-code. The host library sends
one G-code or GRBL command at a time and can flash an explicitly supplied
firmware image. Qt 6 provides image, UI, and serial functionality.
The Nano runs upstream GRBL; no
board-specific firmware or verified pin map is supplied here.

## Safety and board identification

**Do not connect or enable the laser until the board, wiring, polarity, laser
driver, power supply, and firmware pin mapping have been independently
verified.** Laser radiation and reflections can permanently injure eyes or
start fires. Use an appropriate enclosure, interlocks, rated eye protection,
ventilation, and a physical power disconnect; never leave an operating machine
unattended. Software feed hold or reset is not an emergency stop.

The reported red Dingqi board has one 7.5–12 V laser output, one X motor
connector and two Y motor connectors, with only one Y motor fitted. These are
user-reported characteristics, **not verified electrical specifications**.
The relationship between the two Y connectors, their pinout, and the laser
control signal are unknown. Do not assume the Y connectors are interchangeable,
connect a second motor, or infer output voltage/polarity from a label. Board
photos were provided but could not be retrieved for inspection in this
environment. Clear, accessible close-ups of both sides, component markings,
connectors, and the Nano orientation, plus continuity measurements with power
disconnected, are needed to identify the wiring. Consult a qualified person
before measuring live circuits.

GRBL's standard Nano/ATmega328P pin mapping is a firmware configuration, **not**
evidence that this board is wired to it. Verify the actual board against the
exact [GRBL version and configuration](https://github.com/gnea/grbl), including
laser PWM and enable signals, motor drivers, end stops and power. Test initially
with the laser physically disconnected. Configure travel limits and laser
settings only after the hardware is identified.

`config/nano-pins.json` is a record of the **actual board wiring**, not a
firmware configuration: all pin entries are unknown until measured. Record
the Nano pin names for X step/direction/enable, Y1 step/direction/enable, and
laser PWM/enable/direction where connected. Shared signals can have the same
pin; use `null` for unknown or absent signals and record that distinction in
the notes. Y1 here means the one fitted Y motor, not an assumption that the
second Y connector is independent. Update `board_verified` only after verifying
the whole mapping. The file is not read by the host or flashed to the Nano.
It neither changes nor validates GRBL's pin mapping.

For comparison only, upstream GRBL 1.1h's default ATmega328P build uses D2/D5
for X step/direction, D3/D6 for Y step/direction, D8 for shared stepper
disable, and D11 for spindle PWM. A separate enable is optional and its behavior
depends on the compile-time settings. These are **firmware defaults, not a
board pinout**; verify the exact build and electrical connections before use.
See the upstream [CPU map](https://github.com/gnea/grbl/blob/v1.1h.20190825/grbl/cpu_map.h)
and [configuration](https://github.com/gnea/grbl/blob/v1.1h.20190825/grbl/config.h).

## Flash a configured GRBL image

The host can flash an existing **Intel HEX** image to a classic ATmega328P Nano
via a separately installed [AVRDUDE](https://avrdudes.github.io/avrdude/).
It does not build, download, modify, or authenticate GRBL, and does not apply
`nano-pins.json`. First build GRBL from a trusted source with settings matching
the verified board; upstream documents [building GRBL](https://github.com/gnea/grbl/wiki/Compiling-Grbl)
and [flashing it](https://github.com/gnea/grbl/wiki/Flashing-Grbl-to-an-Arduino).
Review the exact image and settings yourself. GRBL `$` settings are stored
separately in EEPROM and are not configured by this flashing option; review
them after flashing. Do not assume EEPROM contents were preserved or reset.

**Disconnect the laser physically**, close Candle and all other serial clients,
and confirm the device, MCU and bootloader. Flashing overwrites the existing
application; an interrupted or failed write can leave unusable firmware. The
command requires `standard` (Arduino bootloader, 115200 baud) or `old` (57600)
explicitly and does not automatically retry with another profile. These are
bootloader upload speeds, not GRBL's normal serial speed. They do not cover
every Nano variant or bootloader.

```sh
./build/dingqi-flash /dev/ttyUSB0 /path/to/configured-grbl.hex standard
```

On Windows use `build\Release\dingqi-flash.exe COM3 C:\path\configured-grbl.hex old`
with your actual port and bootloader selection. Install AVRDUDE separately and
put it on `PATH`, or pass the absolute path to the executable as a fourth
argument. Type `FLASH` at the confirmation prompt to start. AVRDUDE's default
device-signature check and flash readback verification remain enabled; no fuse
or bootloader writes are requested. Never use an untrusted AVRDUDE executable.
Use a real serial port with suitable permissions. Afterward, wait for the Nano
to boot and identify GRBL, then review machine settings and test with the
laser still disconnected. No hardware flashing is performed in the tests.

The C++ API is `dingqi::flash_nano(FlashOptions)` in `<dingqi/flash.hpp>`. It
is a synchronous, destructive operation, so applications must provide their
own explicit confirmation and safety checks. Destroy any existing `Grbl` session
for the port before calling it. It reports AVRDUDE output and nonzero exit
status; timeouts and process errors throw. A successful flash is not proof of
correct board wiring or a safe GRBL configuration.

## Convert an image to G-code

Build and run the Qt application:

```sh
cmake --build build
./build/dingqi-image
```

On Windows, launch `build\Release\dingqi-image.exe`. Open a PNG, JPEG, BMP,
TIFF, WebP, or another format supported by the installed Qt image plugins.
The app limits input images to 20 million pixels, scales them to the selected
maximum raster width, converts to grayscale, then applies brightness, contrast,
gamma, and optional ordered or Floyd–Steinberg dithering. Processing and
G-code generation are deterministic and available separately through
`<dingqi/raster.hpp>`.

The output is a **dot-raster job**: black pixels map to the selected `S` power,
white pixels are skipped, and each engraved pixel uses an explicit
`G0` positioning move, `M3`, and `G4` dwell followed by `M5`. Exposure is
specified in milliseconds per engraved pixel (converted to seconds for GRBL
dwell); it is not calibrated optical energy. Pixel pitch determines spacing,
and width/height in millimeters are shown in the preview summary. The app
limits generated rasters to 50,000 pixels to keep jobs and memory bounded.
Dithering trades grayscale tones for a 1-bit pattern; compare the preview
before export.

Maximum laser power defaults to **0**; this safely generates no active laser
pixels until deliberately configured. GRBL power depends on the controller's
`$30` setting and the actual firmware/board laser input. Match the power range
only after verifying the exact machine configuration. There is no direct
machine connection, homing, motion, or G-code streaming in this app: export
the file, inspect it, and if using Candle or another sender, ensure only that
sender owns the serial port.

**Keep the laser physically disconnected while evaluating images and G-code.**
Verify image dimensions, pixel pitch, machine travel, `$30`, laser polarity,
and dwell behavior with the board and firmware before any powered engraving.
The preview visualizes generated raster power, not physical travel, acceleration,
limits, or delivered laser energy. Dot-raster G-code can take a long time and
should be previewed in the intended sender before running. Software checks are
not safety interlocks.

## Build and test

Requires Linux or Windows, CMake 3.16+, Qt 6.4+ (Core, Gui, Widgets and SerialPort), and a
C++17 compiler. On Ubuntu install `qt6-base-dev` and `qt6-serialport-dev`.
On Windows install a Qt 6 build matching your compiler and set
`CMAKE_PREFIX_PATH` to its installation directory if CMake cannot find it.
Qt has its own licensing and deployment requirements.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

The image tests verify grayscale filters, dithering, output dimensions, bounded
jobs, and G-code power/exposure. The serial tests use a Linux pseudo-terminal,
not a physical engraver. The flashing tests use a mock AVRDUDE process on Linux
and Windows. Windows builds
are checked in CI, but do not yet have a virtual COM-port test. To
identify a connected controller with the laser disconnected:

```sh
./build/dingqi-identify /dev/ttyUSB0
```

On Windows, build with `cmake --build build --config Release` and run
`build\Release\dingqi-identify.exe COM3`, replacing `COM3` with the port shown
in Device Manager. The Qt runtime DLLs must be available; use Qt's
`windeployqt` for deployment. On Linux, use the correct `/dev/serial/by-id/...`
or tty device and appropriate serial device permissions. Opening the serial port can itself reset a Nano via DTR:
wait until its boot/reset has finished at the prompt. Confirming the prompt
sends a GRBL soft reset and then `$I`. A reset interrupts motion and may lose
position; re-home or otherwise establish position safely as required by the
machine. Never run multiple programs against the same serial device.

## Library use

Link the CMake target `dingqi_grbl` and include `<dingqi/grbl.hpp>`. An installed
target export is also provided as `dingqi::dingqi_grbl` in
`lib/cmake/dingqi/dingqiTargets.cmake`; consumers must find Qt6 Core, Gui, and
SerialPort before including that export. See `examples/identify.cpp` for a
complete example. The key sequence is:

1. Construct `dingqi::Grbl` with the device path; no commands are sent
   intentionally on open. Wait for any automatic board reset to finish.
2. Explicitly call `reset(timeout)` to discard old input, send Ctrl-X, and wait
   for a GRBL 1.1 startup banner. This aborts motion and invalidates position.
3. Call `command(line, timeout)` with one line (at most 79 printable ASCII
   characters, no newline or GRBL real-time characters). Inspect `status` and
   `messages`, which include the terminating `ok`, `error:...`, `ALARM:...`,
   or unexpected startup banner. `ok` means GRBL accepted the line, **not**
   that motion has finished.
4. `realtime('?', timeout)`, `realtime('!', timeout)`, and
   `realtime('~', timeout)` send status, feed hold, and resume respectively.
   Status reports are collected as messages during the next `command()`; there
   is currently no standalone asynchronous status reader.

Calls are synchronous and not thread-safe. A timeout, I/O failure, alarm, or
unexpected reset invalidates line-command synchronization: do not retry the
command, because it may already have executed. Real-time feed hold can still be
attempted if the port works, but is not a safety interlock. Resolve the cause,
then explicitly reset and safely re-establish position before continuing. Reset
itself can fail; a session remains unsynchronized until a banner is received.
Only one caller may use the port, and unsolicited controller resets must be
treated as loss of machine position. Create a `QCoreApplication` (or
`QApplication`) before using the library, and construct, use, and destroy each
session in the same Qt-managed thread.

## Project layout

- `include/dingqi/` and `host/`: documented public API and cross-platform host code.
- `examples/`: minimal host application.
- `app/`: image conversion, filter controls, raster preview and G-code export UI.
- `host/raster.cpp`: grayscale preprocessing and bounded dot-raster generator.
- `tests/`: simulated serial protocol tests.
- `config/`: unverified Nano pin-mapping record; does not configure firmware.
- Nano: build and configure upstream GRBL separately after hardware verification.

CI builds and tests with CMake, checks formatting and static analysis with
clang-format/clang-tidy, and builds API documentation with Doxygen.

## License

This project is licensed under the GNU General Public License version 3.0
only (GPL-3.0-only). See [LICENSE](LICENSE).
