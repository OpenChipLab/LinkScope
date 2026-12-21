[简体中文](README.md) | **English**

# LinkScope: turn MCU variables into live plots

Read variables through a WCH CH347 or another supported debug probe to inspect ADC readings, control signals, or firmware state over time. Debugger mode needs no UART logging and leaves the target UART free. Writable variables can be adjusted while testing to observe how the firmware responds.

**[Download for Windows](https://github.com/OpenChipLab/LinkScope/releases/tag/v1.1.0)** · **[CH347 Quick Start](#ch347-quick-start)** · [STM32 + ST-Link Example](#stm32--st-link-quick-start) · **[Report an issue](https://github.com/OpenChipLab/LinkScope/issues)**

![LinkScope plot window showing several variable traces](linkscope-plot-preview.png)

[Watch the full demo](imgs/oper-sample.gif) · This screenshot is from the existing UI demo, not a CH347 or STM32 hardware test.

## CH347 Quick Start

Use a [WCH CH347](https://www.wch-ic.com/products/CH347.html) probe to connect LinkScope to a target MCU, plot firmware variables, and tune parameters without adding UART logging.

1. **Wire the probe.** Set the CH347 module to JTAG mode. Follow the module and target board pinouts to connect TCK, TMS, TDI, TDO, and GND. Check the logic levels and power the target.
2. **Select the configurations.** Extract the Windows release and run `LinkScope.exe`. In debugger mode, select `ch347.cfg` as the probe and choose the configuration for your target MCU. The bundled `ch347.cfg` selects **JTAG**, not SWD.
3. **Plot and tune.** Load the ELF or AXF from the exact firmware build on the board, connect, and plot one changing global variable. When testing a live write, verify the value readback and waveform response on a test board. Flash the firmware separately; LinkScope does not flash it.

## STM32 + ST-Link Quick Start

If you already have an STM32 board and an ST-Link, use this example to try the same plotting workflow.

1. **Wire and flash the board.** Connect SWDIO, SWCLK and GND as specified by your hardware and power the target. Flash it with your usual programmer. Keep the ELF or AXF with symbols from that exact build. LinkScope does not flash firmware.
2. **Connect in LinkScope.** Extract the Windows release and run `LinkScope.exe`. Select debugger mode and your actual probe. For STM32F1, start with `stlink.cfg` and `stm32f1x.cfg`. Load the symbol file and connect.
3. **Plot a changing variable.** Start with one scalar global, such as a raw ADC reading. Once it changes on screen, add others. To try live tuning, use a test board and a safe parameter range, then verify both the readback and the observed response.

The Windows v1.1.0 archive contains the OpenOCD configuration files for ST-Link and STM32F1. This is a package check, not a hardware validation of every board, probe firmware or driver combination.

## What it does

- **Plot variables live:** inspect changes over time and compare multiple signals.
- **Tune parameters:** write supported variables on a test device and observe their effect.
- **Export and log:** save samples as CSV. Serial connection and logging require the corresponding target-side code.

## The OpenChipLab fork and its limits

This fork of [Skythinker616's LinkScope](https://github.com/Skythinker616/LinkScope) reworks the plot window and controls. Scroll to zoom, drag with the left button to pan, and hover to inspect values. Turn off live follow before fitting all data. Use CSV for exact sample values.

LinkScope polls software variables; it is not an oscilloscope or logic analyzer. The original project reports roughly 100 Hz in debugger mode and 80 Hz in serial mode under light, single-variable test conditions with logging off. Real rates and compatibility depend on the target, probe and workload.

## More from OpenChipLab

- [CH347 JTAG Scanner](https://github.com/OpenChipLab/CH347_JTAG_Scanner): inspect a JTAG chain and read device IDCODEs.
- [CH32H417-sigrok-cli](https://github.com/OpenChipLab/CH32H417-sigrok-cli): capture digital signals and decode bus traffic.
- [Explore OpenChipLab](https://github.com/OpenChipLab) · [LinkScope usage notes (Chinese)](https://blog.csdn.net/qq_43010294/article/details/163637840)

## Credits and license

Based on [the original LinkScope project](https://github.com/Skythinker616/LinkScope). Thanks to the upstream contributors. See the [GPL-3.0 license](LICENSE).

## Detailed usage and developer notes

## Main Menu Items

* `Refresh Connection Config`: Reload configuration files you’ve edited or created into the dropdown lists. See [Advanced Usage](#advanced-usage).

* `Save Config`: Save the configured connection mode, debugger type, MCU model, symbol file path, and variable setup to a config file.

* `Import Config`: Reload a previously saved config file.

* `Export Data`: Export all sampled variable data to a CSV file.

* `Advanced Settings`: Open the advanced settings dialog, with options for serial configuration, sample rate, GDB port, etc.

---

## Advanced Usage

* Variable expressions can be any C expressions supported by GDB.

	Assuming the following global variables in `main.c` of your target program:

	```c
	static int g_int = 0; // static global variable
	int g_arr[10] = {0}; // global array
	struct Pack {
		int var1, var2;
	} g_pack = {0}; // global struct variable
	```

	Example expressions:

	```c
	g_int // value of g_int
	&g_int // address of g_int
	g_pack.var1 // value of g_pack.var1
	g_pack.var1+g_pack.var2 // sum of two variables
	g_arr[0] or *g_arr // value of first element in g_arr
	g_pack // the whole struct (view only)
	g_arr[2]@3 // g_arr[2] through g_arr[4] (view only)
	'main.c'::g_int // specifically g_int from main.c
	*(int*)0x20005c5c // value at address 0x20005c5c (works even without a symbol file)
	```

* Custom OpenOCD configurations for debugger connection:

	* Files are located under `openocd/share/openocd/scripts/target` and `interface`; you can modify or add your configs there.

	* See [OpenOCD Config File Guidelines](https://openocd.org/doc/html/Config-File-Guidelines.html) for syntax.

	* After adding, load them into the software via `Refresh Connection Config`.

---

## Notes

* Without a symbol file, variable names are unavailable; only absolute addresses can be monitored.

* If you change the symbol file path, reconnect is required.

* This software does not perform flash programming—make sure your firmware has already been flashed before connecting. If you use a different debugger, even with the same MCU firmware, re-flashing is recommended.

* Serial and log firmware stubs should match the LinkScope version. Update the firmware after updating the PC software.

---

## Known Issues

* If the application crashes in debugger mode, it may not reconnect on next startup. If so, manually end any lingering `openocd.exe` processes.

* In serial mode, reading a single byte from address 0 always returns 0.

---

## Additional Information

**About Sampling Rate**

* Sampling rate depends on CPU load, number of variables, log output frequency, etc. The application samples as fast as possible.

* The rates in the introduction were measured on an `i5-8265U` CPU under nearly idle load, with a single variable and logging disabled.

* In debugger mode, fetching one log entry takes about 50ms; about 90ms in serial mode. Sampling is interrupted during log retrieval; many logs will reduce sampling rate.

**About Supported Hardware**

* While all OpenOCD-supported devices are theoretically compatible, real-world issues may prevent correct operation on some platforms.

* Devices listed in upstream documentation (not newly verified for this release):

	* Debuggers: STLINK-V2, CMSIS-DAP

	* Target MCUs: STM32F103RCT6, STM32F103C8T6, STM32F407ZGT6, STM32F407IGH6, ESP32C3 (built-in JTAG + [dedicated OpenOCD](https://github.com/espressif/openocd-esp32))

---

## Developer Notes

> Note: If you'd like to contribute, please read this section. If you only wish to use the software, you can ignore it.

**Development Environment**

* IDE: Qt Creator

* See [build.bat](build.bat) for the current Windows build settings

**Runtime Architecture**

* In debugger mode, when connecting, the program launches an OpenOCD process in the background and has GDB connect to it. In serial mode, OpenOCD is replaced by a TCP server that interprets GDB’s RSP protocol and forwards it over UART.

	![Process Block Diagram](imgs/process-block-diagram.png)

* The main process communicates with GDB via stdin/stdout. When you add a variable, it sends a `display expr` command to GDB’s display list. It sends `display` every 10ms, parses output via regex, and updates the UI.

* A microsecond timer records timestamps for each received variable sample, tagging data for plotting; the graph window continuously renders historied data.

* GDB does not accept non-ASCII paths for symbol files. Therefore, before connecting, the symbol file is copied to the GDB directory with an ASCII name and loaded via a relative path; the temp file is deleted on disconnect.

* The variable selection window uses a separate GDB process to parse the symbol file, storing variable structures as a tree. When you expand a node, it queries GDB with `info variables`, `whatis`, or `ptype` as needed, parses results via regex, and builds the hierarchy.

* The logging firmware stub maintains a queue; logs are output into the buffer, and the main program routinely dequeues and displays them via a GDB print command.

**Repository File Structure**

* `mainwindow.cpp/h`: Main window

* `graphwindow.cpp/h`: Plot window

* `listwindow.cpp/h`: Variable selection window

* `logwindow.cpp/h`: Log window

* `aboutwindow.cpp/h`: About dialog

* `helpwindow.cpp/h`: Help dialog

* `openocd.cpp/h`: OpenOCD process control

* `serialocd.cpp/h`: Serial server logic (receives GDB TCP, communicates with firmware via serial port)

* `gdbprocess.cpp/h`: GDB process control and output parsing

* `vartype.h`: Variable type definitions

* `qss`: QSS style files

* `gdb`/`openocd`: GDB and OpenOCD binaries/configs (not built, must be manually placed beside the executable after build)

* `lower/log`/`lower/serial`: Firmware code for logging/serial connection

**TODO**

* Increase sampling rate

* Add support for native (host) debugging
