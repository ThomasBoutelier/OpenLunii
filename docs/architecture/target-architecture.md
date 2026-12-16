# Target architecture after the V3 migration

Status: proposal adopted with ADR 0014 (2026-12-16). It maps the layout the
maintainer suggested onto the code that exists, and says what moved now,
what moves later, and why. Principle: **move code when a real boundary
appears, never for cosmetics**; no empty directories for features that do
not exist.

## Layers and their current home

| Layer | Rule | Current location | Proposed location | Moved now? |
|---|---|---|---|---|
| System core (app manager, events, launcher) | no hardware, no allocation | `firmware/app/sys/`, `firmware/app/core/` | `firmware/core/` | no: the include prefix `sys/`, `core/` is used by ~60 files; renaming brings no new boundary |
| Applications | talk only to services and the app API (ADR 0010) | `firmware/app/apps/{audiobooks,settings}`, `firmware/app/ui/` | `firmware/apps/` | no (same reason); `podcasts/`, `music/` are not created until they exist |
| Shared services | audio, media, graphics, persistence, network | `firmware/app/{audio,player,gfx,library,progress,net,input}` | `firmware/services/*` | no; `power/`, `timers/`, `storage/` do not exist yet |
| Portable hardware sequences | pure logic of drivers, host-tested | `firmware/app/hw/` | `firmware/drivers/*/` next to their driver | later, with the first second platform |
| Ports (HAL interfaces) | the only seam between app and hardware | `firmware/hal/`, port structs in modules | unchanged | — |
| Peripheral drivers | registers allowed, no app logic | `firmware/drivers/stm32f7/`, `firmware/drivers/fatfs/` | `firmware/drivers/{display,audio,sdmmc}/` | no: one MCU family; split by function when a second family appears |
| Platform (MCU support) | CMSIS, startup, clocks, UART/GPIO helpers | `firmware/bsp/stm32f7/` | `firmware/platform/stm32f7/` | no: cosmetic rename |
| Board | pinout and **hardware profiles** per revision | `firmware/boards/lunii-v3/` | same | **yes** (from `lunii-v2/`, with profiles) |
| Boot components | custom boot stages | — | `firmware/boot/` | not created: none exists, no validated method (docs/installation) |
| STM32 ↔ ESP32 transport | SDIO on SDMMC1 | — | `firmware/drivers/sdmmc/` (SDIO mode) | not created |
| ESP-AT protocol | AT command framing over the transport | — | `firmware/drivers/esp_at/` | not created |
| Network service | sockets/HTTP for apps, behind `ol_net.h` | `firmware/app/net/ol_net.h`, `ol_http.*` | `firmware/services/network/` | no, see below |
| Integrations | Audiobookshelf client | `firmware/app/net/ol_abs*` | `integrations/audiobookshelf/` | no, see below |
| Simulator | real app code, desktop ports | `simulator/` | same | — |
| Tools | diagnostics, media conversion, install/recovery | `tools/bench`, `tools/firmware-flash` (RAM loader), `tools/audiobook-converter` | `tools/diagnostics`, `tools/media-converter`, `tools/installer`, `tools/recovery` | no; installer/recovery do not exist |
| Hardware docs | per model, legacy separated | `docs/hardware/lunii-v3/`, `docs/hardware/legacy/` | same | **yes** |
| Installation research | | `docs/installation/` | same | **yes** (research framing, no procedure) |

## Network stack (ADR 0009, kept)

Applications never talk to the ESP32. The layering, top to bottom:

```
apps (audiobooks, podcasts...)            no network calls of their own
  └─ integrations: Audiobookshelf client  firmware/app/net/ol_abs*   (exists, host-tested)
       └─ HTTP client                     firmware/app/net/ol_http*  (exists, host-tested)
            └─ network port ol_net.h      sockets abstraction        (exists)
                 ├─ desktop: simulator/ports/posix_net.c, fake_net.c (exist)
                 └─ V3: network service over ESP-AT                  (to write)
                      └─ ESP-AT protocol driver                      (to write)
                           └─ SDIO transport on SDMMC1               (to write)
                                └─ official ESP32 firmware (ESP-AT)  (kept, never replaced)
```

The split of `firmware/app/net/` into `services/network/` and
`integrations/audiobookshelf/` happens in the same change that adds the
ESP-AT service: that is when a second implementation of the port appears
and the boundary becomes real. Doing it earlier would only rename files.

A custom ESP32 firmware is out of scope until the official ESP-AT firmware
is shown insufficient (ADR 0009); ESP32 eFuses are never written.

## Adding another platform later

The seams that make a new platform possible without a rewrite already exist:
ports in `firmware/hal/`, all app logic in `firmware/app/`, one board folder
per product with its profile table, and MCU code isolated in
`firmware/bsp/<family>` and `firmware/drivers/<family>`. A new platform
adds a board folder (and a family folder if the MCU differs) and its CMake
targets; nothing in `firmware/app/` changes.
