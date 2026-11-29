# XCP demo slave

A host program that runs this XCP module with XCP on Ethernet over UDP and a few simulated
signals, so an XCP master can connect, set up DAQ and measure without an ECU.

## Build

```sh
cmake -S . -B build -DXCP_BUILD_DEMO=ON
cmake --build build --target xcp_demo_slave
```

It needs POSIX sockets (Linux, macOS). The AUTOSAR headers come from `test/stubs`, the XCP
configuration is `Xcp_Cfg.h` in this directory.

## Run

```sh
build/tools/XcpDemoSlave/xcp_demo_slave [port]     # UDP, default port 5555
```

Connect any XCP master with XCP on Ethernet over UDP to the port. Det errors are printed on
stderr.

## What the master sees

- Byte order little endian (Intel), MAX_CTO and MAX_DTO 255, no seed and key.
- Dynamic DAQ configuration, the master allocates its DAQ lists with FREE_DAQ, ALLOC_DAQ,
  ALLOC_ODT and ALLOC_ODT_ENTRY.
- Identification field: relative ODT number, absolute DAQ list number (word).
- DAQ timestamps of 4 bytes in ms.
- Event channel 0 "10ms" and event channel 1 "100ms".

The signals live in the debug memory of the module, address extension `0xFF`, where a master
can address them with small offsets also on a 64 bit host:

| Address | Type | Signal |
|---|---|---|
| `0x00` | F32 | sine, amplitude × sin at frequency |
| `0x04` | F32 | cosine, amplitude × cos at frequency |
| `0x08` | U16 | sawtooth, 0 to 1000 over 2 s |
| `0x0A` | U8 | square, 0.5 Hz |
| `0x0C` | U32 | counter, +1 per 10 ms |
| `0x10` | F32 | temperature, random walk around the setpoint |

Parameters a master can calibrate, by writing them with SET_MTA and DOWNLOAD in the same
address extension:

| Address | Type | Parameter | Default |
|---|---|---|---|
| `0x20` | F32 | amplitude of sine and cosine | 1.0 |
| `0x24` | F32 | frequency of sine and cosine in Hz | 1.0 |
| `0x28` | F32 | temperature setpoint | 40.0 |

The signals are updated on every 10 ms event, and the DAQ timestamps are the time the signals
were computed for.
