# Log Program (Embedded Logger) - Program Guide

**[简体中文](README.md) | English**

> This program is the logging component running on the **serial (invasive) mode** target side of [LinkScope](https://github.com/OpenChipLab/LinkScope).
> LinkScope is a general-purpose OpenOCD-based hardware chip debugger. This repository is a fork of the original project, mainly improving the UI/UX and rewriting the waveform view. The target (MCU) streams variable samples and logs over UART; the host (Qt application) runs a TCP service to parse the serial data for live variable inspection, online editing, waveform plotting, and log output.

---

## Table of Contents

- [Overview](#overview)
- [Related Files](#related-files)
- [How It Works](#how-it-works)
- [Configuration Options](#configuration-options)
- [Log Output API](#log-output-api)
- [Porting Guide](#porting-guide)
- [Important Notes](#important-notes)

---

## Overview

This logger is a **lightweight, configurable** embedded logging module consisting of only two files, `log.h` / `log.c`. It outputs formatted logs with a level, timestamp, and function name on the target device, for the host to collect and display in real time.

Logs are divided into four levels:

| Level | Macro | Purpose |
|-------|-------|---------|
| Info | `LOG_INFO` | Key status during normal operation |
| Debug | `LOG_DEBUG` | Detailed debugging information |
| Warn | `LOG_WARN` | Non-fatal anomaly or risk |
| Error | `LOG_ERROR` | Failure that breaks functionality |

---

## Related Files

| File | Description |
|------|-------------|
| `log.h` | Configuration section and log output API declarations; this is the file you mainly edit when porting |
| `log.c` | Definition and implementation of the log buffer queue |

The files are located in the repository's `lower/log` directory. They can also be found in the `log` folder of the embedded-program release archive.

---

## How It Works

```text
  Target (MCU)                    Host (PC, LinkScope)
+------------------+            +---------------------------+
|  Application      |            |  Qt Application           |
|    │ LOG_INFO/...  |            |    │                     |
|    ▼             |   UART      |    ▼                     |
|  log buffer queue | ─────────▶ |  TCP service parses serial|
|  (LogQueue)      |  serial     |    │                     |
|    ▲             |            |    ▼                     |
|  debug.c sampling |            |  Variable table / Wave / Log |
+------------------+            +---------------------------+
```

- When the target calls `LOG_INFO` and similar APIs, logs are **not sent to the serial port immediately**; they are first written into an in-memory ring buffer queue `LogQueue`.
- The host **periodically reads and reclaims** the logs from the buffer over the serial port (parsed via TCP) at a rate of about **10 logs per second**.
- Because logging is decoupled from host reading, high-frequency printing in a short burst will not block application code (excess logs beyond the buffer are dropped).
- This logger is independent of the variable-sampling component (`lower/serial/debug.c`): the former handles text logs, the latter handles variable sampling. They can be used separately.

---

## Configuration Options

All options are in the "Configuration" section at the top of `log.h`, grouped into three categories.

### Standard Library Function Configuration

Used to replace the underlying implementation on platforms without standard library support. Usually no change is needed.

| Macro | Default | Description |
|-------|---------|-------------|
| `LOG_MEMCPY(dst, src, len)` | `memcpy` | Memory copy |
| `LOG_SPRINTF(buf, fmt, ...)` | `sprintf` | Formatted string |
| `LOG_STRLEN(str)` | `strlen` | String length |

> Note: By default it depends on `stdio.h` and `string.h`. If the platform has no standard library, implement the three functions yourself and replace them in the corresponding macros.

### Buffer Size Configuration

| Macro | Default | Description |
|-------|---------|-------------|
| `LOG_MAX_LEN` | `100` | Maximum length of a single log, including tag, content, timestamp, function name, etc. Recommended to be no less than 100 |
| `LOG_MAX_QUEUE_SIZE` | `10` | Maximum number of log entries the buffer can hold; adjust based on printing frequency |

> Note: The **total buffer memory = `LOG_MAX_LEN` × `LOG_MAX_QUEUE_SIZE`**. Writing too many logs in a short time causes overflow, and the later logs are discarded.

### Other Configuration Options

| Macro | Description |
|-------|-------------|
| `LOG_GET_MS()` | Timestamp interface; must return milliseconds since system startup (default `HAL_GetTick()`, the STM32-HAL implementation) |
| `LOG_GET_FUNC_NAME()` | Returns the function name at the macro expansion site, usually via the compiler's `__FUNCTION__` macro; replace with empty string `("")` if unsupported |
| `LOG_ENABLE` | Log output enable. If commented out, all `LOG_*` statements become empty statements, fully disabling logs for release builds |

---

## Log Output API

All four APIs share the same signature: `tag` is the log tag, `msg` is the log content (supports `printf`-style format specifiers), followed by variable arguments.

| API | Description |
|-----|-------------|
| `LOG_INFO(tag, msg, ...)` | Outputs an information log |
| `LOG_DEBUG(tag, msg, ...)` | Outputs a debug log |
| `LOG_WARN(tag, msg, ...)` | Outputs a warning log |
| `LOG_ERROR(tag, msg, ...)` | Outputs an error log |

Example:

```c
LOG_INFO("sys", "code=%d", 123);
// Output: tag "sys", content "code=123", with timestamp and function name attached automatically

LOG_ERROR("i2c", "write failed, addr=0x%02X", dev_addr);
```

---

## Porting Guide

1. Add `log.h` and `log.c` to your project.

   > Note: If you prefer not to add a separate `log.c`, or your compiler does not support multiple source files, you can merge the content of `log.c` into any existing source file.

2. Modify configuration options per your platform:

   - **In most cases you only need to modify the timestamp `LOG_GET_MS()`**; leave the rest as default.
   - If memory is tight, or you need longer/more logs, adjust `LOG_MAX_LEN` and `LOG_MAX_QUEUE_SIZE`.
   - If the compiler does not support `__FUNCTION__`, replace `LOG_GET_FUNC_NAME()` with an empty string `("")`.
   - If the standard library is unavailable, implement `LOG_MEMCPY` / `LOG_SPRINTF` / `LOG_STRLEN` yourself.

3. In the source files where you want logging, `#include "log.h"` and call the APIs above. The host will periodically read and reclaim the logs from the buffer.

---

## Important Notes

- **Avoid sustained high output frequency**: the host reads logs at about 10 logs per second. Prolonged rates above this cause buffer overflow and log loss. If high-frequency logging is required, increase `LOG_MAX_QUEUE_SIZE` accordingly.
- **Zero overhead when disabled**: commenting out `LOG_ENABLE` in a release build completely removes the log code without affecting business logic.
- **Timestamp and function name are platform-dependent**: `LOG_GET_MS()` and `LOG_GET_FUNC_NAME()` must be implemented correctly for your chip and compiler; otherwise the timestamp/function name may be stuck at 0 or empty.
