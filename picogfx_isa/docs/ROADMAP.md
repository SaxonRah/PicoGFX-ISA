# Development roadmap

- v0.1: VGA stand-alone pattern; READY/SPI handshake; INFO, CLEAR, RECT, PIXELS; custom ISA I/O mailbox. Validate with spare 2023 PicoGUS and actual PIM553. Record scope/logic captures. No overclock.
- v0.2 (this overlay): reuse actual MicroRender RGB565 core, Pico auto-discovery, native fill/line/triangle/text commands, 15-bit physical VGA. Validate on real boards.
- v0.3: PIO master, DMA on link, larger bulk packets, CRC/stats, sequence handling; benchmark command rate and pixel throughput across ISA8888. Verify SD-shared lines only with card removed.
- v0.4: Initialize Pico Plus 2 QSPI PSRAM correctly for its board, use as 8 MiB VRAM backing, retain SRAM scanline cache; add RGB555/RGB565, palette modes, text cache, sprites, masked blit, accelerated rectangles, line and triangle rasterization. Time PSRAM and scanline DMA under load.
- v0.5: ISA DMA uploads (separate device channel allocation and DACK/TC testing), a driver library for user-mode ISA8888 client through authorized Windows driver, optional DOS tests. Use the actual bridge mapping selected by ISA8888. No DMA is used in v0.2.
- v0.6: Buffered frame present/vblank, performance counters, MHz sweep and stress/soak; optional independently designed RP2350 HSTX or PIO DVI backend with proper output hardware. VGA Demo Base alone cannot emit DVI.
- v0.7: Direct WaveBlaster daughter PCB, keyed marked nonstandard interface, DGND return and protection, safe single-supply power design, video on bracket, confirm slot clearance. Preserve reversible harness during prototype.
- Alternate Option 1: Passive VGA breakout using PicoGUS GPIO instead of graphics daughter. Suitable for simple debugging / limited color. Resource and timing audit separately.
- Alternate Option 3: Single-wire transmit-only GP28 command protocol over unmodified WaveBlaster connector (no daughter driving GP28; host firmware configured TX). Low bandwidth but no audio-net solder jumpers. Separate firmware and jumper mode to prevent contention.
- Full VGA emulation: new ISA front end must expose /MEMR /MEMW and sufficient address decode; may use CPLD/FPGA or redesign, separate from current sound-card prototype. No claim of compatibility with unmodified VGA drivers.
