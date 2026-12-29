# Linux STM32 Sensor Gateway

**Embedded Linux data acquisition and telemetry processing in C**

![C](https://img.shields.io/badge/Language-C-00599C) ![Linux](https://img.shields.io/badge/Platform-Linux-FCC624) ![STM32](https://img.shields.io/badge/Source-STM32-03234B)

This repository documents the progression from a small Linux sensor logger to a multithreaded UART-to-CSV/TCP gateway for the [STM32 FreeRTOS Multisensor Monitor](https://github.com/simonanwork-ui/stm32-freertos-multisensor-monitor).

> [!IMPORTANT]
> **Gateway V1 is available on the [gateway-v1 branch](https://github.com/simonanwork-ui/linux-stm32-sensor-gateway/tree/gateway-v1).** That branch contains the complete gateway, architecture, automated tests, UART protocol and hardware setup instructions. The `main` branch preserves the original learning-stage logger.

## Project progression

| Feature | Original logger (`main`) | [Gateway V1](https://github.com/simonanwork-ui/linux-stm32-sensor-gateway/tree/gateway-v1) |
| --- | --- | --- |
| Input | stdin | UART / stdin, incremental framing |
| Language | C | C11 / POSIX |
| Data | Temperature, humidity | Full STM32 telemetry and validity flags |
| Concurrency | Single thread | pthread, ring buffer, mutex, condition variable |
| Output | CSV | Timestamped CSV and multi-client TCP NDJSON |
| Validation | Sample file demo | Unit, PTY/TCP integration and actual-log replay tests |

## Quick start — Gateway V1

```sh
git clone -b gateway-v1 https://github.com/simonanwork-ui/linux-stm32-sensor-gateway.git
cd linux-stm32-sensor-gateway
make clean all
make test
./gateway < sample.v1
cat gateway.csv
```

See the [V1 README](https://github.com/simonanwork-ui/linux-stm32-sensor-gateway/blob/gateway-v1/README.md) for the data-flow diagram, hardware setup, TCP demonstration and limitations. The V1 automated tests and real STM32 log replay passed; direct Linux UART hardware acceptance remains pending.

## Original logger — current branch

The original logger reads sample lines from stdin, extracts temperature and humidity, and writes `data.csv`.

```sh
make
./logger < samples.txt
cat data.csv
```

Example input:

```text
DATA:{"temp":32.0,"hum":60.0}
```

Output:

```csv
temp,hum
32.0,60.0
```

This baseline accepts a fixed two-field format with temperature first, limits lines to 255 data characters, displays malformed or oversized line errors, and overwrites the CSV on each run. Values are written to one decimal place. Serial hardware, threads and network services are not implemented on `main`; switch to `gateway-v1` for those features.
