# Linux STM32 Sensor Gateway

**C11 / POSIX edge gateway for streaming STM32 telemetry to Linux**

![C11](https://img.shields.io/badge/Language-C11-00599C) ![Linux](https://img.shields.io/badge/Platform-Linux-FCC624) ![POSIX](https://img.shields.io/badge/API-POSIX-555555) ![UART](https://img.shields.io/badge/UART-115200%208N1-03234B) ![TCP](https://img.shields.io/badge/Output-CSV%20%7C%20TCP-00843D)

[Overview](#overview) · [Architecture](#architecture) · [Quick start](#quick-start) · [Protocol](#uart-protocol-v1) · [Testing](#testing-and-validation)

## Overview

A Linux userspace gateway that receives UART telemetry from an STM32 FreeRTOS sensor node, validates the protocol, persists samples to CSV and publishes newline-delimited JSON (NDJSON) to local TCP clients.

Companion firmware: [STM32 FreeRTOS Multisensor Monitor](https://github.com/simonanwork-ui/stm32-freertos-multisensor-monitor).

### Features

| Layer | Implementation |
| --- | --- |
| Serial input | POSIX `termios`, raw 115200 8N1, reconnect, incremental line framing |
| Protocol | Strict nine-field JSON contract, diagnostic filtering, sensor validity handling |
| Concurrency | POSIX threads, bounded ring buffer, mutex and condition variable |
| Persistence | CSV with host timestamp and sensor flags |
| Networking | Non-blocking TCP fan-out, up to 16 local clients |
| Reliability | Oversized/malformed input handling, explicit queue overflow policy, graceful shutdown |
| Verification | Automated C unit tests, Python PTY/TCP integration tests, sanitizer runs |

## Architecture

```mermaid
flowchart LR
    STM[STM32 FreeRTOS] -->|UART 115200 8N1| RX[Reader / termios]
    RX --> F[Line framer]
    F --> P[Protocol parser]
    P --> Q["Ring buffer (64 samples)"]
    Q --> W[Writer thread]
    W --> CSV[(CSV log)]
    W --> TCP[TCP NDJSON]
    TCP --> C1[Client 1]
    TCP --> C2[Client 2]
```

### Concurrency and failure handling

- **Reader (main thread):** polls input, reconstructs lines, parses DATA frames and attaches a host timestamp. Reopens a disconnected serial device after 250 ms and resets partial input.
- **Ring buffer:** bounded at 64 samples. A mutex protects queue state; a condition variable wakes the writer. When full, the new sample is dropped and counted. No mutex is held during output I/O.
- **Writer:** a single consumer sends the same sample to CSV, then TCP, so the two outputs cannot compete for queue entries. Non-blocking TCP clients that fail or accept only a partial send are disconnected.
- **Shutdown:** SIGINT/SIGTERM stop the reader, close the queue, wake the writer, drain pending samples and join before releasing resources. Disk I/O can extend shutdown time.

## Quick start

### 1. Build

Requirements: GCC, Make and glibc. Tests also require Python 3, PTY support and loopback networking. No third-party JSON library is required.

```sh
git clone https://github.com/simonanwork-ui/linux-stm32-sensor-gateway.git
cd linux-stm32-sensor-gateway
make clean all
```

### 2. Run without hardware

```sh
./gateway < sample.v1
cat gateway.csv
```

To view the TCP output while the gateway runs, start a continuous demo in terminal A:

```sh
while true; do cat sample.v1; sleep 1; done | ./gateway - demo.csv 9000
```

In terminal B (and optionally terminal C):

```sh
nc 127.0.0.1 9000
```

Netcat is optional and used only as a demo client. The demo repeats the sample tick; press Ctrl+C to stop.

### 3. Run with STM32 hardware

Connect MCU TX to the RX of a compatible 3.3 V USB-UART TTL adapter and share GND. Leave adapter TX disconnected for the one-way V1 protocol. Do not connect RS-232 directly. Check board logic levels and power first.

```sh
ls -l /dev/serial/by-id/
./gateway /dev/ttyUSB0 bench.csv 9000
```

Replace the serial path with the enumerated device (prefer a stable `/dev/serial/by-id/` symlink), confirm serial permissions such as `dialout`, and close any other serial monitor.

```sh
tail -f bench.csv
# In another terminal
nc 127.0.0.1 9000
```

### Command-line interface

`./gateway [DEVICE|- [CSV [PORT]]]`

| Argument | Default | Purpose |
| --- | --- | --- |
| DEVICE | stdin (`-`) | Serial device or stdin |
| CSV | gateway.csv | Append-only sample log |
| PORT | 9000 | TCP listener on 127.0.0.1 |

Use a separate CSV per process. Existing CSV header and terminal LF are validated before appending. Each row is flushed before TCP publication, but this is not a power-loss durability guarantee. CSV output errors result in a non-zero exit; pending samples may be lost.

The original learning-stage logger remains available: `./logger < samples.txt` produces a separate two-column `data.csv` (overwritten each run).

## UART protocol V1

The STM32 sends one DATA frame approximately every second, terminated by CRLF. The gateway accepts LF or CRLF and ignores unrelated status/monitor text.

```text
DATA:{"temp":32.0,"hum":60.0,"pitch":1.25,"roll":-2.00,"warn":0,"tick":1000,"reason":0,"dht11_data_ok":1,"mpu6050_data_ok":1}
```

| Field | Type | Meaning |
| --- | --- | --- |
| temp, hum | Finite number | Temperature °C, humidity % |
| pitch, roll | Finite number | Orientation in degrees |
| warn | uint32 | Cumulative warning-entry counter |
| tick | uint32 | MCU milliseconds since boot |
| reason | uint8 | Alarm bitmask (bits 0–4) |
| dht11_data_ok, mpu6050_data_ok | 0 or 1 | Validity of each sensor pair |
| host_ms | Unix milliseconds | Host timestamp added by the gateway |

The parser requires exactly nine unique keys in the incoming frame (order-independent, literal keys, no extra fields) with strict number types. Maximum line size is 512 bytes before LF, including CR. Lines with NUL, overflow or invalid JSON are rejected. Incomplete lines are discarded on EOF or disconnect.

If a sensor validity flag is zero, the corresponding measurements are blank in CSV and `null` in NDJSON. Both flags are retained, and a valid frame remains a valid frame even when a sensor is unhealthy. `tick` can wrap after about 49.7 days; without sequence numbers or a CRC, exact loss or bit-error detection is not guaranteed. Host timestamps use CLOCK_REALTIME.

Protocol reference: [STM32 telemetry implementation at 5c55a68](https://github.com/simonanwork-ui/stm32-freertos-multisensor-monitor/blob/5c55a68da6be23152495b87cf5b78dce9decab66/Core/Src/main.c#L966-L978).

## Testing and validation

```sh
make clean test
make sanitize
# If LeakSanitizer is unavailable in the environment:
ASAN_OPTIONS=detect_leaks=0 make sanitize
make clean all
```

### Automated tests

| Test area | Recorded result |
| --- | --- |
| GCC C11 build with -Wall -Wextra -Werror | PASS |
| Parser, line framing, queue FIFO/overflow/drain and CSV | PASS |
| PTY input, fragmented input and reconnect | PASS |
| Multiple TCP clients, slow client and port conflict | PASS |
| SIGINT / SIGTERM shutdown | PASS |
| ASan / UBSan (leak detection disabled) | PASS |

Test environment: GCC 14.2.0, Python 3.12.16. The slow-client test verifies 2,000 rows with a deliberately small TCP buffer. LeakSanitizer could not be verified due to the cloud environment.

### Replay of actual STM32 telemetry

Captured through Windows COM5 at 115200 8N1 on 30 Dec 2026 (local time), then replayed through the Linux gateway on cloud.

| Result | Observed |
| --- | ---: |
| Valid DATA frames | 15 |
| Diagnostic lines ignored | 115 |
| Malformed / dropped samples | 0 / 0 |
| CSV rows / TCP messages | 15 / 15 |
| Invalid MPU6050 values mapped to blank/null | 15 / 15 |
| Invalid DHT11 values mapped to blank/null | 1 / 15 |

A second replay used the full [STM32 M1 UART capture](https://github.com/simonanwork-ui/stm32-freertos-multisensor-monitor/blob/e80e4e22ad1403947be894f0f963c73594706585/docs/m1-evidence/M1-idle-20261230-uart.log): 102 valid DATA frames, 503 diagnostic lines ignored, zero malformed or dropped samples, and 102 CSV rows matching the recorded tick values in order. See [M1 review](https://github.com/simonanwork-ui/stm32-freertos-multisensor-monitor/blob/7806780015496d0db8284bbb1e67bb6cb32ea4f0/docs/M1-INDEPENDENT-REVIEW-VI.md).

These replays demonstrate protocol compatibility and downstream fault handling on recorded input, not a direct Linux USB-UART hardware test.

### V1 main-branch retest (30 Dec 2026)

Tested source revision: `8793f05400666fa2f9f0e83f6a504a341092fde5`.

| Scenario | Observed result |
| --- | --- |
| Cloud Linux and Ubuntu WSL2: clean build, unit and PTY/TCP integration tests | PASS |
| Cloud ASan/UBSan (leak detection disabled) | PASS |
| Actual STM32 UART capture replayed through Linux PTY | 65/65 CSV rows and 65/65 messages for each of two TCP clients, 0 malformed or dropped |
| Live physical STM32 → Windows COM5 (115200 8N1) → Ubuntu WSL2 Gateway stdin | 70/70 DATA frames, 266 diagnostic lines ignored, 0 malformed or dropped |
| Accelerated synthetic PTY throughput test | 7,200/7,200 CSV rows and matching output on two TCP clients, 0 malformed or dropped |

The live WSL2 test ran for approximately 70 seconds; MCU tick intervals were 999–1001 ms and all 70 DHT11 flags were valid. MPU6050 remained invalid (0/70), and its CSV angle fields were correctly blank. The Windows serial bridge demonstrates live STM32-to-Linux processing, not native Linux serial-device access. The 7,200-frame accelerated test ran in 15.85 seconds, not a two-hour soak.

### Direct USB-UART on Ubuntu WSL2 — two-hour soak

STM32F103C8T6 with DHT11 connected and MPU6050 intentionally disconnected. The CH340 USB-UART adapter was attached to WSL2 via USB/IP and opened directly by the C gateway as `/dev/ttyUSB0` (POSIX `termios`, 115200 8N1). Gateway source revision: `d613024c58fc16e9b44dfd78a0645096a1989469`. Build and unit/integration test passed again. A 15-second smoke test received 14 valid frames, ignoring 59 diagnostic lines, with zero malformed or dropped samples.

| Two-hour result (30 Dec 2026) | Observed |
| --- | ---: |
| Run duration | 7,200 seconds |
| Valid DATA frames / CSV rows | 7,103 / 7,103 |
| NDJSON messages per TCP client (two clients) | 7,103 each |
| CSV and both TCP streams match | Yes, all fields in order |
| Diagnostic lines ignored | 27,082 |
| Malformed lines / internal queue drops | 21 / 0 |
| MCU tick interval (min / p99 / max) | 996 / 1,001 / 3,001 ms |
| DHT11 valid / MPU6050 valid | 7,103 / 0 |
| Serial reconnects / TCP read errors | 0 / 0 |
| Graceful shutdown (SIGTERM) | Exit 0 |

**Result: direct serial operation and downstream data consistency verified; strict soak acceptance not met.** The gate required 7,198–7,202 valid frames, no malformed lines or drops, and maximum MCU tick gap at most 1,050 ms. The observed run had fewer valid frames, 21 malformed lines, and a maximum 3,001 ms gap. No internal queue drops were observed, but this does not prove zero UART loss. The origin of malformed lines and missing timing intervals remains to be isolated with a raw UART capture and firmware timing/diagnostic measurements. This WSL2 test does not establish performance on a standalone embedded Linux target, nor full dual-sensor validation.

### Hardware acceptance checklist

- [x] Run with the actual Linux serial device in WSL2 and verify a sustained stream.
- [x] Compare CSV and two TCP clients against the same sample ticks.
- [ ] Verify sensor failure and recovery using validity flags.
- [ ] Test MCU reset and adapter unplug/reconnect; record firmware SHA and hardware details.
- [ ] Resolve malformed lines and tick gaps; repeat two-hour soak for strict acceptance (graceful shutdown verified).

## Repository layout

```text
gateway.c       Process lifecycle and serial reader
gateway.h       Shared data types and interfaces
protocol.c      Line framing and V1 parser
queue.c         Bounded, thread-safe ring buffer
output.c        CSV writer and TCP fan-out
unit.c          C unit tests
integration.py  End-to-end PTY and TCP integration tests
sample.v1       Full V1 example frames
main.c          Original stdin/CSV logger
Makefile        Build, test and sanitizer targets
```

## Scope and limitations

V1 is a local, read-only telemetry gateway, not a remote control service. TCP binds to loopback, has no authentication or message acknowledgement, and provides no replay for new clients. It accepts clients when processing samples; no-data periods do not trigger automatic serial reconnect. Disk backpressure can fill the bounded queue. SQLite/MQTT, TLS, remote access and system service packaging are possible future extensions, not implemented features.
