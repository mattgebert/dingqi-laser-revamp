# Dingqi laser GRBL host

A C++17 Linux and Windows serial host library for a Nano running **GRBL 1.1**,
intended for a Rock 4 or other computer. It sends one G-code or GRBL command at a
time and waits for its response; it does not flash firmware, generate G-code,
provide a UI, or implement a job queue. It uses Qt 6 Core and SerialPort.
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

## Build and test

Requires Linux or Windows, CMake 3.16+, Qt 6.4+ (Core and SerialPort), and a
C++17 compiler. On Ubuntu install `qt6-base-dev` and `qt6-serialport-dev`.
On Windows install a Qt 6 build matching your compiler and set
`CMAKE_PREFIX_PATH` to its installation directory if CMake cannot find it.
Qt has its own licensing and deployment requirements.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

The serial tests use a Linux pseudo-terminal, not a physical engraver. Windows
builds are checked in CI, but do not yet have a virtual COM-port test. To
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
`lib/cmake/dingqi/dingqiTargets.cmake`; consumers must find Qt6 Core and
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
- `tests/`: simulated serial protocol tests.
- Nano: use and configure upstream GRBL separately; board-specific changes
  should not be made until the hardware is verified.

CI builds and tests with CMake, checks formatting and static analysis with
clang-format/clang-tidy, and builds API documentation with Doxygen.

## License

This project is licensed under the GNU General Public License version 3.0
only (GPL-3.0-only). See [LICENSE](LICENSE).
