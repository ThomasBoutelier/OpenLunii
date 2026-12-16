# STM32F7 Hardware Drivers (Lunii V3)

> **Origin.** Written during iteration 3 for the V2, from the decompiled V2
> firmware. ADR 0014 moved these drivers to the V3: the V3 firmware 3.1.2
> configures the same peripherals on the same pins (docs/hardware/gpio-matrix.md,
> DOC-D) except where noted in [compatibility.md](compatibility.md). The
> per-driver V3 classification is in
> [../../development/v3-migration-audit.md](../../development/v3-migration-audit.md).

> **SAFETY NOTICE / AVERTISSEMENT**
> All drivers and diagnostic firmwares documented here are **compiled only — not validated on hardware** (status [DOC-D] / [HYP]).
> In accordance with AGENTS.md Safety Rules, no flash writes, option byte modifications, or unverified hardware commands may be executed. All diagnostics run strictly in RAM (0x20000000-0x20040000) loaded via SWD.

---

## 1. Overview and Status Conventions

Hardware facts are referenced from official firmware decompilation (`docs/hardware/lunii-v2/hardware.md`, `docs/hardware/gpio-matrix.md`):
- **[DOC-D]**: Discovered via reverse engineering / decompilation of official firmware v2.22. Software configuration is certain; physical wiring to be confirmed experimentally [EXP].
- **[HYP]**: Working hypothesis (e.g. controller model or crystal frequency deduced from software constants).
- **[EXP]**: Confirmed by physical measurement (none yet in this phase).

---

## 2. Clock Driver (`ol_clock`)

### Description
Configures the system clock to 96 MHz via the main PLL using the internal 16 MHz HSI oscillator as the reference source (the 25 MHz HSE crystal remains unconfirmed [HYP]).

### Frequencies & Prescalers
- **VCO input**: HSI 16 MHz / PLLM 16 = 1.0 MHz
- **VCO output**: 1.0 MHz × PLLN 192 = 192.0 MHz
- **SYSCLK**: 192.0 MHz / PLLP 2 = 96.0 MHz [DOC-D]
- **PLL48CLK**: 192.0 MHz / PLLQ 4 = 48.0 MHz (for USB OTG / SDMMC)
- **HCLK (AHB)**: SYSCLK / 1 = 96.0 MHz
- **PCLK1 (APB1)**: HCLK / 2 = 48.0 MHz (max allowed on APB1 is 54 MHz; timers run at 2 × PCLK1 = 96.0 MHz)
- **PCLK2 (APB2)**: HCLK / 2 = 48.0 MHz (selected to match official firmware DOC-D where APB1 = APB2 = 48 MHz; timers run at 96.0 MHz)

### Registers Used
- `RCC->CR`: `HSION`, `HSIRDY`, `PLLON`, `PLLRDY`
- `RCC->PLLCFGR`: `PLLM`, `PLLN`, `PLLP`, `PLLQ`, `PLLSRC`
- `RCC->CFGR`: `HPRE`, `PPRE1`, `PPRE2`, `SW`, `SWS`
- `FLASH->ACR`: **LATENCY only** (bits [3:0])

### Safety Exception & Rules
- **Narrow Exception**: In accordance with maintainer directive, `ol_clock` reads and writes **only** the `LATENCY` field of `FLASH->ACR`. Wait states are set to 3 (`FLASH_ACR_LATENCY_3WS`) BEFORE raising SYSCLK to 96 MHz, and restored to 0 (`FLASH_ACR_LATENCY_0WS`) AFTER returning to HSI 16 MHz.
- **Forbidden Registers**: `FLASH->KEYR`, `FLASH->OPTKEYR`, `FLASH->CR`, `FLASH->OPTCR`, `FLASH->OPTCR1`, `FLASH->SR` are strictly forbidden and never accessed.
- **Timeouts**: Every ready-flag loop (`HSIRDY`, `PLLRDY`, `SWS`) has a 200,000-cycle loop timeout. On failure, the driver cleans up and falls back to HSI 16 MHz, returning `OL_ERR_TIMEOUT`.

### Assumptions
- [DOC-D] 96 MHz core clock and 48 MHz APB1/APB2 bus rates.
- [HYP] HSI 16 MHz used as PLL reference source (since HSE 25 MHz crystal presence and routing are unconfirmed).

---

## 3. Amplifier Driver (`ol_amp`)

### Description
Controls the PAM8019 audio power amplifier and headphone output selection using the verified `ol_amp_seq` state machine.

### Pins & Electrical Characteristics (DOC-D)
- **PC4**: Amplifier enable (1 = active, 0 = shutdown). Default: 0.
- **PC5**: Amplifier mute (1 = muted, 0 = unmuted). Default: 1.
- **PB0**: Output routing (0 = speaker, 1 = headphones). Default: 0.
- **PA7**: Headphone jack detect (1 = inserted, 0 = unplugged). Configured as digital input with internal pull-up.

### Registers Used
- `GPIOA->MODER`, `GPIOA->PUPDR`, `GPIOA->IDR`
- `GPIOB->MODER`, `GPIOB->PUPDR`, `GPIOB->BSRR`
- `GPIOC->MODER`, `GPIOC->PUPDR`, `GPIOC->BSRR`

### Pop Prevention Invariants
1. **DAC Mid-Scale Pre-bias**: DAC channel 1 is driven to midscale (2048 / `0x8000` left-aligned) BEFORE asserting PC4 enable and BEFORE releasing PC5 mute.
2. **Ramp Delays**: Power-on, power-off, and headphone jack plug/unplug transitions enforce a 20 ms delay while muted (`OL_AMP_RAMP_DELAY_MS`).
3. **Headphones Routing**: PB0 is switched ONLY while PC5 is actively muted.

### Assumptions
- [DOC-D] PAM8019 pin mappings PC4/PC5 and headphone select PB0.
- [DOC-D] PA7 active-high headphone jack detection.

---

## 4. Audio DAC Driver (`ol_audio_dac`)

### Description
Continuous audio streaming over DAC1 channel 1 using TIM6 TRGO update events and DMA1 Stream 5 circular ping-pong double-buffering.

### Peripherals & Mapping (DOC-D)
- **DAC**: DAC1 Channel 1 on PA4 in analog mode (`MODER` = 11b, `PUPDR` = 00b).
- **Timer**: TIM6 update event triggers DAC conversion via TRGO (`TIM_CR2_MMS = 010b`).
  - At 16 MHz HSI (TIMCLK = 16 MHz): PSC = 99, ARR = 9 -> exactly 16,000 Hz.
  - At 96 MHz PLL (TIMCLK = 96 MHz): PSC = 599, ARR = 9 -> exactly 16,000 Hz.
- **DMA**: DMA1 Stream 5, Channel 7:
  - Direction: Memory-to-peripheral (16-bit to 16-bit).
  - Mode: Circular (`DMA_SxCR_CIRC`).
  - Priority: Very high (`DMA_SxCR_PL = 11b`).
  - Interrupts: Half-Transfer (`HTIE`) and Transfer-Complete (`TCIE`).
  - Target register: `&DAC1->DHR12L1` (12 bits left-aligned, D15..D4).
- **Buffer**: Double buffer of 2 × 512 samples (1024 samples = 2048 bytes), 32-byte aligned.

### Cache and DMA Architecture Rules
- **D-Cache**: In these RAM diagnostics, D-cache is disabled (default after reset), ensuring full memory coherency between the CPU and DMA without cache maintenance.
- **Future D-Cache Enablement**: If D-cache is enabled in later application stages, the DMA buffer must either reside in a non-cacheable MPU region or be explicitly cleaned/invalidated via `SCB_CleanDCache_by_Addr` and `SCB_InvalidateDCache_by_Addr`.
- **STM32F7 Bus Matrix**: DMA1 masters SRAM1 (0x20010000) and SRAM2 (0x2003C000) via AHB1. In segregated memory maps where 0x20000000..0x2000FFFF is DTCM, DMA buffers must be placed in `.sram1` or `.data` at >= 0x20010000, because DMA1 has no master port to DTCM.

### Registers Used
- `GPIOA->MODER`, `GPIOA->PUPDR`
- `DAC1->CR`, `DAC1->DHR12L1`
- `TIM6->CR1`, `TIM6->CR2`, `TIM6->PSC`, `TIM6->ARR`, `TIM6->EGR`, `TIM6->SR`
- `DMA1_Stream5->CR`, `DMA1_Stream5->PAR`, `DMA1_Stream5->M0AR`, `DMA1_Stream5->NDTR`, `DMA1_Stream5->FCR`
- `DMA1->HISR`, `DMA1->HIFCR`

---

## 5. LCD Driver (`ol_lcd_ili9341`)

### Description
320×240 color display driver for ILI9341 controller over SPI4. Implements band rendering (20-line horizontal strips, 12.8 KiB buffer) without allocating a full framebuffer.

### Hardware Mapping (DOC-D)
- **Bus**: SPI4 master, 8-bit, mode 0 (CPOL=0, CPHA=0), MSB first, polling.
- **PE12**: SPI4_SCK (AF5)
- **PE14**: SPI4_MOSI (AF5)
- **PE15**: CS (chip select, active low, GPIO output)
- **PE11**: D/C (data/command: 0 = command, 1 = parameter/pixel data, GPIO output)
- **PE13**: RESET (hardware reset, active low, GPIO output)
- **PE9**: Backlight enable (1 = on, GPIO output)

### Registers Used
- `GPIOE->MODER`, `GPIOE->PUPDR`, `GPIOE->OSPEEDR`, `GPIOE->AFR`, `GPIOE->BSRR`
- `SPI4->CR1`, `SPI4->CR2`, `SPI4->SR`, `SPI4->DR`

### Band Rendering Interface
Connects to `firmware/app/gfx` through `ol_gfx_band_t`:
- Window is updated via `CASET` (0x2A), `PASET` (0x2B), and `RAMWR` (0x2C).
- Pixels are streamed as 16-bit RGB565 big-endian (MSB then LSB).
- Flushes in 20-line bands (320 × 20 pixels = 6400 pixels = 12,800 bytes).

---

## 6. Diagnostic Firmwares & Verdicts

Each diagnostic firmware compiles to an independent RAM-only ELF loaded by SWD without modifying flash. Output is formatted with French and English PASS/FAIL/WAIT-USER verdicts on UART4 (115200 8N1).

### 6.1 `diag-input` (`main_input.c`)
- **Purpose**: Verifies all physical user inputs.
- **Monitored Pins**:
  - Buttons: PA2 (HOME), PC1 (PAUSE), PC13 (OK).
  - Wheel: PD10..PD13 (10-position absolute rotary code).
  - Detectors: PA7 (headphone jack), PA10 (USB VBUS).
  - Hardware ID: PD0..PD3 (board PCB revision).
- **Console Verdict Output**:
  - `PASS: HW Version read: 0x%02X (%u) / SUCCÈS : Version matérielle lue : 0x%02X (%u)`
  - `WAIT-USER: Press OK, PAUSE, HOME; turn wheel; plug/unplug jack and USB.`
  - `PASS: OK button pressed / SUCCÈS : Bouton OK validé`
  - `PASS: Wheel CW (+1) -> position %u (code %u) / SUCCÈS : Molette horaire (+1) -> pos %u`
  - `PASS: Jack INSERTED / SUCCÈS : Casque INSÉRÉ (PA7=1)`
  - `PASS: USB CONNECTED / SUCCÈS : USB BRANCHÉ (PA10=0)`

### 6.2 `diag-audio` (`main_audio.c`)
- **Purpose**: Plays a 440 Hz pure sine tone for 2.0 s at safe low amplitude.
- **Safety Guards**:
  - Amplitude clamped to `OL_TONE_MAX_AMPLITUDE <= 128` (≤ 1/16 of full scale).
  - Output requires explicit user validation: pressing OK button (PC13) or sending 'p' on UART.
  - Automatically mutes and powers down amplifier after 2000 ms.
- **Console Verdict Output**:
  - `WAIT-USER: Press OK button (PC13) or send 'p' on console to play 440 Hz tone for 2 s`
  - `INFO: Starting 2.0s 440 Hz playback (output: SPEAKER / HAUT-PARLEUR)`
  - `PASS: 440 Hz sine wave played for 2000 ms / SUCCÈS : Son sinusoïdal 440 Hz joué pendant 2000 ms`
  - `INFO: Half-buffer refills: half0=%lu, half1=%lu (~%lu samples)`
  - `INFO: Buffer underruns: 0`

### 6.3 `diag-lcd` (`main_lcd.c`)
- **Purpose**: Verifies SPI4 communication and ILI9341 display operation with 3 visual patterns rendered in 20-line bands.
- **Patterns**:
  1. Standard 8-color vertical bars (White, Yellow, Cyan, Green, Magenta, Red, Blue, Black).
  2. 20×20 checkerboard.
  3. Text "OpenLunii" using `font8x8` Latin font at scale 2 on deep blue background.
- **Console Verdict Output**:
  - `PASS: ILI9341 initialized on SPI4 / SUCCÈS : ILI9341 initialisé sur SPI4`
  - `PASS: Colour bars rendered in %lu ms (%lu KB/s) / SUCCÈS : Barres de couleur en %lu ms`
  - `PASS: Checkerboard rendered in %lu ms (%lu KB/s) / SUCCÈS : Damier en %lu ms`
  - `PASS: Text 'OpenLunii' rendered in %lu ms (%lu KB/s) / SUCCÈS : Texte en %lu ms`
  - `PASS: All 12 bands (320x240) pushed successfully / SUCCÈS : Les 12 bandes (320x240) envoyées avec succès`
- **Commands**:
  - '1', '2', '3': Select test pattern.
  - 'b': Toggle backlight on/off.
  - 'c': Toggle clock between HSI 16 MHz and PLL 96 MHz to measure SPI speedup.

### 6.4 `diag-sd` (`main_sd.c`)
- **Purpose**: Verifies SDMMC2 4-bit bus communication and FatFs filesystem reading in strictly read-only mode.
- **Workflow**:
  1. Initializes SDMMC2 at 400 kHz identification frequency and negotiates operating conditions (CMD0, CMD8, ACMD41).
  2. Queries CID (CMD2) and RCA (CMD3), reads CSD (CMD9), and transitions to transfer state (CMD7).
  3. Switches bus width to 4-bit (ACMD6) and clock frequency to 24 MHz (CLKDIV = 0).
  4. Mounts FatFs (FAT12/FAT16/FAT32/exFAT) in read-only mode.
  5. Enumerates root directory (`/`) items with file names and byte sizes.
  6. Completely reads a file into a 2 KB streaming chunk buffer, computes its CRC-32 incrementally, and measures read throughput (KB/s).
- **Console Verdict Output (Nominal / SUCCÈS)**:
  - `PASS: SD card initialized successfully / SUCCÈS : Carte SD initialisée avec succès`
  - `INFO: Card Type: SDHC/SDXC | Capacity: 15138 MB (30277632 sectors)`
  - `INFO: Manufacturer: SanDisk (MID: 0x03) | OEM ID: SD | Product Name: SL16G`
  - `PASS: Filesystem mounted successfully (format: FAT32) / SUCCÈS : Système de fichiers monté (FAT32)`
  - `PASS: Root directory listed (4 files, 1 dirs, 12582912 bytes total) / SUCCÈS : 4 fichier(s)`
  - `PASS: File '/diag/track.mp3' read successfully (CRC-32: 0x4B3A82C1, 3145728 bytes in 425 ms, 7228 KB/s)`
- **Console Verdict Output (Failure / ÉCHEC and Interpretation)**:
  - `FAIL: SD card initialization failed (err -7)`: Timeout waiting for card response (no SD card inserted, damaged card, or bad spring-pin contact in socket).
  - `FAIL: SD card initialization failed (err -8)`: Command response CRC error (electrical noise, weak pull-up resistors, or line capacitance issues).
  - `FAIL: FatFs mount failed (FR code 13)`: `FR_NO_FILESYSTEM` — card has no recognizable partition table or unsupported filesystem format.
  - `FAIL: Partial read`: Card read timed out or FIFO overrun (`RXOVERR`) occurred during data transfer.

### 6.5 `diag-mp3` (`main_mp3.c`)
- **Purpose**: Verifies real-time audio playback from SD card through `ol_mp3` streaming decoder, 12-bit DAC, and PAM8019 amplifier.
- **Safety Guards**:
  - Amplitude attenuated by compile-time constant `OL_MP3_VOLUME_ATTENUATION = 16` ensuring peak amplitude stays $\le$ 1/16 of 12-bit DAC full scale ($\le$ 128 / 2048 LSBs).
  - Stereo tracks are mixed down to mono: `((L + R) / 2)`.
  - DAC is pre-biased to midscale (0x8000) before amplifier unmute to avoid pops.
  - Playback only begins after explicit user confirmation: pressing OK button (PC13) or typing 'p' on console.
  - Playback automatically halts after 10.0 seconds (or immediately upon pressing OK button or 's' key).
  - Driver is physically read-only: absolutely no writes to SD card.
- **Console Verdict Output (Nominal / SUCCÈS)**:
  - `PASS: Found MP3 file / Fichier trouvé : '/diag/sample.mp3'`
  - `WAIT-USER: Press OK button (PC13) or send 'p' on console to start playback (10s)`
  - `PASS: MP3 stream opened / SUCCÈS : Flux MP3 ouvert`
  - `INFO: Sample Rate: 44100 Hz | Channels: 2 (Stereo -> Mono mixdown) | Bitrate: 128 kbps`
  - `INFO: Playing audio... Press OK button or 's' to stop`
  - `PASS: MP3 playback completed (10000 ms played, 382 frames) / SUCCÈS : Lecture MP3 terminée`
  - `INFO: Frames decoded: 382 | Sample rate: 44100 Hz`
  - `INFO: Decode time per frame: min=1420 µs, avg=1650 µs, max=2110 µs`
  - `INFO: Half-buffer refills: half0=430, half1=430`
  - `INFO: DAC underruns: 0 | Ring buffer underruns: 0`
- **Failure Verdicts and Meaning**:
  - `FAIL: No *.mp3 found in /diag or /`: No MP3 file found on card. User can enter an explicit absolute path via console.
  - `FAIL: Could not parse MP3 stream`: File is corrupted or header format is invalid.
  - `FAIL: Amplifier ramp-up timeout`: Amplifier sequencing failed to enter active playing state within 200 ms.

---

## 7. SDMMC2 Driver (`ol_sdmmc`) and FatFs Integration

### Description
Provides strictly read-only access to SD memory cards (SDSC, SDHC, SDXC) through the STM32F730 SDMMC2 peripheral on APB2.

### Hardware Mapping [DOC-D]
- **Clock**: PD6 — SDMMC2_CK (AF11, no pull, very high speed)
- **Command**: PD7 — SDMMC2_CMD (AF11, 47 kΩ pull-up, very high speed)
- **Data 0**: PG9 — SDMMC2_D0 (AF11, 47 kΩ pull-up, very high speed)
- **Data 1**: PG10 — SDMMC2_D1 (AF11, 47 kΩ pull-up, very high speed)
- **Data 2**: PG11 — SDMMC2_D2 (**AF10!** per STM32F730 datasheet alternate function map, 47 kΩ pull-up, very high speed)
- **Data 3**: PG12 — SDMMC2_D3 (AF11, 47 kΩ pull-up, very high speed)
- **Card Detect**: None physically wired. Driver assumes card is always present [DOC-D].

### Registers Used
- **Clock & Reset**:
  - `RCC->DCKCFGR2`: `CK48MSEL = 0` (PLL48CLK from main PLL Q=4), `SDMMC2SEL = 0` (48 MHz kernel clock selected).
  - `RCC->APB2ENR`: `SDMMC2EN` (bit 7) — APB2 peripheral clock enable.
  - `RCC->APB2RSTR`: `SDMMC2RST` (bit 7) — APB2 peripheral software reset.
- **SDMMC Control & Data**:
  - `SDMMC2->POWER`: `PWRCTRL = 11b` (0x03) — power-up control.
  - `SDMMC2->CLKCR`: `CLKDIV`, `CLKEN`, `WIDBUS` (00b for 1-bit, 01b for 4-bit), rising edge, no bypass, no power-save, no hardware flow control.
  - `SDMMC2->ARG`, `SDMMC2->CMD`: command index, argument, CPSMEN, and WAITRESP (0: none, 1: short R1/R3/R6/R7, 3: long R2).
  - `SDMMC2->RESP1..RESP4`: 128-bit / 32-bit response registers.
  - `SDMMC2->DTIMER`: data timeout in SDMMC_CK cycles (2,400,000 cycles = 100 ms at 24 MHz).
  - `SDMMC2->DLEN`: data length in bytes (`count * 512`).
  - `SDMMC2->DCTRL`: `DTDIR = 1` (card to host), `DBLOCKSIZE = 9` (512 bytes), `DTEN = 1` (enable data transfer).
  - `SDMMC2->STA`, `SDMMC2->ICR`: status checking (`DCRCFAIL`, `DTIMEOUT`, `RXOVERR`, `RXFIFOHF`, `RXDAVL`, `DATAEND`) and flag clearing.
  - `SDMMC2->FIFO`: 32-word FIFO polled in burst mode (8 words per loop when `RXFIFOHF` is set).

### Read-Only Safety Guarantee
The driver implements **only** read and identification commands:
- Identification: CMD0, CMD8, ACMD41 (with CMD55), CMD2, CMD3, CMD9, CMD7, ACMD6, CMD16.
- Read: CMD17 (single block read), CMD18 (multiple block read), CMD12 (stop transmission).
- Write and erase commands (CMD24, CMD25, CMD32, CMD33, CMD38) are completely absent. The driver cannot write to the SD card.
- In `diskio.c`, `disk_write()` unconditionally returns `RES_WRPRT` (Write-Protected).

