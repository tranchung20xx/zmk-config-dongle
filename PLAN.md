# Migration Plan: ESB (`zmk-feature-split-esb`) to Nordic Gazell (`nrf_gzll`)

## Goal Description

Migrate the `zmk-config-dongle` project (Corne split keyboard with a dedicated `nice!nano` USB dongle) from Nordic's **Enhanced ShockBurst (ESB)** protocol (`damex/zmk-feature-split-esb`) to Nordic's **Gazell Link Layer (GZLL)** (`nrf_gzll`).

To keep the migration simple and focused:
- **Target topology:** True-wireless 3-node keyboard only — 1 USB-connected `nice!nano` dongle (**Gazell Host** / ZMK Central) and 2 battery-powered `nice!nano` Corne halves (**Gazell Devices** / ZMK Peripherals).
- **Removed scope:** Mouse/pointing (`CONFIG_ZMK_POINTING`, `mouse_layer`) and wired split (`CONFIG_ZMK_SPLIT_WIRED`) are excluded/removed.
- **Addressing:** Static pre-shared base + prefix addresses in Devicetree (matching the current `esb_shared.dtsi` pattern) rather than dynamic Gazell Pairing (`GZP`).

---

## Key Technical Constraints (from Nordic Gazell Docs & Repo Structure)

1. **External ZMK Module Required (`zmk-feature-split-gzll`):**
   - Upstream ZMK (`zmkfirmware/zmk`) does **not** include Gazell support because `nrf_gzll` is distributed as a precompiled proprietary static library inside Nordic's `sdk-nrfxlib` (Nordic 5-clause license), not open-source C in `hal_nordic`.
   - `zmk-config-dongle` builds via `.github/workflows/build.yml` (`zmkfirmware/zmk/.github/workflows/build-user-config.yml@v0.3`), which reads `config/west.yml` and `build.yaml`.
2. **32-Byte Max Payload (`NRF_GZLL_CONST_MAX_PAYLOAD_LENGTH`):**
   - Unlike ESB (`CONFIG_ESB_MAX_PAYLOAD_LENGTH=64`), Gazell has a hard **32-byte** maximum payload per packet (`NRF_GZLL_CONST_MAX_PAYLOAD_LENGTH = 32`).
   - Standard ZMK split keyboard events (key matrix state, battery level) fit comfortably within 32 bytes; dropping mouse/pointing and HID relay fits Gazell naturally.
3. **Exclusive Hardware Resource Usage on nRF52840 (`nice!nano`):**
   - `nrf_gzll` requires exclusive access to `NRF_RADIO` (BLE must stay disabled: `CONFIG_ZMK_BLE=n`, `CONFIG_ZMK_SPLIT_BLE=n`), 1 dedicated `TIMER` instance (`nrf_gzll_timer`), 3 `PPI` channels, and 1 software interrupt (`nrf_gzll_swi_irqn`).
4. **Avoiding `sdk-nrf` vs. ZMK Zephyr Conflicts:**
   - Pulling the entire `sdk-nrf` repository into `west.yml` risks Kconfig/Zephyr version mismatches with `zmkfirmware/zephyr`.
   - Instead, `zmk-feature-split-gzll` should import **only `sdk-nrfxlib`** (for `nrf_gzll.h` and `libnrf_gzll.a` Cortex-M4F hard-float) and implement a **minimal Zephyr `gzll_glue.c`** inside `zmk-feature-split-gzll`.

---

## Approach Comparison: Ground-Up (Option 1) vs. Forking `damex/zmk-feature-split-esb` (Option 2)

| Criteria | Option 1: Ground-Up (using `damex` structure & config style) | Option 2: Fork `damex/zmk-feature-split-esb` |
| :--- | :--- | :--- |
| **Ease & Speed** | **Easier.** Write only the minimal ~400–600 lines needed to bridge `nrf_gzll` to ZMK's split transport. | **Harder.** Must strip out ~70–80% of the codebase (channel hopping, HID relay, ESB FIFO/CRC, weighted reply queues). |
| **Code Cleanliness** | Purpose-built around Gazell's 32-byte payload limit and Host/Device callbacks. | Leftover ESB assumptions (64-byte payloads, manual radio timing, polling) cause friction. |
| **Config Familiarity** | **Same UX** as `damex/zmk-feature-split-esb` (`west.yml`, `gzll_shared.dtsi`, `chosen { zmk,gzll-self = &left; }`). | Same UX, but cluttered unless heavily cleaned. |
| **Debugging** | Easy to trace `gzll_glue_init()` -> `nrf_gzll_init()` -> ZMK split events. | Harder to separate Gazell issues from leftover ESB state-machine code. |

**Decision:** Use **Option 1 (Ground-Up)**, referencing `damex/zmk-feature-split-esb` only for Zephyr module boilerplate (`zephyr/module.yml`, `CMakeLists.txt`, `Kconfig`, `dts/bindings/`) and ZMK split transport registration.

---

## ESB Features NOT Needed When Using Gazell

| Current ESB Feature / Config | Current Location | Needed in Gazell? | Why / Gazell Equivalent |
| :--- | :--- | :--- | :--- |
| **Custom Channel Hopping** (`hop-threshold`, `hop-min-active`, `hop-mask-threshold`, `hop-restore-windows`, `hop-window-ms`) | `boards/shields/corne_dongle/esb_shared.dtsi` | **No** | Gazell has **built-in timeslot-based frequency hopping** (`nrf_gzll_set_channel_table()`) and automatic out-of-sync sweeping. |
| **Idle Keepalive & HID Relay Polling** (`idle-keepalive-ms`, `CONFIG_ZMK_SPLIT_ESB_HID_RELAY*`) | `esb_shared.dtsi`, `config/corne_dongle.conf` | **No** | Gazell Host continuously monitors channels in rotating timeslots; Devices sleep until key events occur. |
| **Fast Ramp-up & CRC Bits** (`use-fast-ramp-up`, `crc-bits`, `CONFIG_CRC`) | `esb_shared.dtsi`, `config/corne_esb.conf` | **No** | Managed internally by the `nrf_gzll` stack and its 600 us+ timeslot engine. |
| **Weighted Pipe Scheduling & Reply Queue** (`weight`, `reply-queue-depth`) | `esb_shared.dtsi` | **No** | Gazell natively multiplexes Pipes 0–7 on the Host; Host->Device data uses **ACK payloads**. |
| **ESB FIFO / IRQ / Payload Kconfigs** (`CONFIG_ESB_*`, `CONFIG_ZMK_SPLIT_ESB_*`) | `config/corne_dongle.conf`, `config/corne_esb.conf` | **No** | Replaced by `CONFIG_GZLL=y`, `CONFIG_GAZELL=y`, `CONFIG_CLOCK_CONTROL_NRF=y`, and `CONFIG_ZMK_SPLIT_GZLL=y`. |
| **Mouse / Pointing & Wired Split** (`CONFIG_ZMK_POINTING`, `mouse_layer`, `CONFIG_ZMK_SPLIT_WIRED`) | `config/corne_dongle.conf`, `config/corne_dongle.keymap` | **No** | Removed to keep the firmware simple and keyboard-only. |

---

## Phased Execution Plan

### Phase 0: Protect Current Stable Firmware (`zmk-config-dongle`)

1. Create and check out a new branch `gzll` from the current ESB branch (`esbv2`):
   ```bash
   git checkout -b gzll esbv2
   ```
2. Keep `esbv2` and `esb` untouched so stable ESB firmware remains intact.

---

### Phase 1: Build & Validate `zmk-feature-split-gzll` Module First

Make the Gazell split transport module complete, compilable, and usable **before** wiring it into the Corne keyboard config.

#### Module Structure
```text
zmk-feature-split-gzll/
├── zephyr/
│   └── module.yml              # Registers Kconfig, CMake, and dts_root
├── west.yml                    # Imports sdk-nrfxlib (for nrf_gzll)
├── dts/
│   └── bindings/
│       └── zmk,split-gzll.yaml # Devicetree schema (base-address, channels, pipes)
├── Kconfig                     # CONFIG_ZMK_SPLIT_GZLL (+ GZLL, CLOCK_CONTROL_NRF)
├── CMakeLists.txt              # Compiles driver sources + links libnrf_gzll.a
└── src/
    ├── gzll_glue.c             # Minimal Zephyr RTOS glue (TIMER, 3x PPI, SWI, RADIO)
    ├── gzll_common.h/.c        # <=32B packet struct, DT address/channel/pipe setup
    ├── gzll_central.c          # NRF_GZLL_MODE_HOST (Dongle): RX callback -> ZMK central
    └── gzll_peripheral.c       # NRF_GZLL_MODE_DEVICE (Halves): ZMK kscan -> TX FIFO
```

#### Implementation Details
1. **Addressing & Pipes:**
   - In Gazell, Pipe 0 uses `base_address_0`, while Pipes 1–7 share `base_address_1`.
   - Map `left` to **Pipe 1** (`prefix = 0x93`) and `right` to **Pipe 2** (`prefix = 0x6D`) so both halves share `base_address_1`.
   - Configure static channel table via `nrf_gzll_set_channel_table()` (e.g., `<4 12 24 38 52 64 76>`) and `nrf_gzll_set_max_tx_attempts()`.
2. **Host / Central Driver (`gzll_central.c`):**
   - `gzll_glue_init()` -> `nrf_gzll_init(NRF_GZLL_MODE_HOST)` -> configure addresses/channels -> `nrf_gzll_enable()`.
   - `nrf_gzll_host_rx_data_ready()` fetches packet via `nrf_gzll_fetch_packet_from_rx_fifo()`, queues it to a Zephyr `k_msgq` / `k_work`, and dispatches key/battery events to ZMK central.
3. **Device / Peripheral Driver (`gzll_peripheral.c`):**
   - `gzll_glue_init()` -> `nrf_gzll_init(NRF_GZLL_MODE_DEVICE)` -> configure addresses/channels -> `nrf_gzll_enable()`.
   - On local key matrix event, pack `<= 32`-byte packet and call `nrf_gzll_add_packet_to_tx_fifo(pipe, payload, len)`.
   - Handle `nrf_gzll_device_tx_success()` and `nrf_gzll_device_tx_failed()` callbacks.
4. **Phase 1 Usability Gate:**
   - Confirm `zmk-feature-split-gzll` builds cleanly for both Central (`NRF_GZLL_MODE_HOST`) and Peripheral (`NRF_GZLL_MODE_DEVICE`) roles before proceeding to Phase 2.

---

### Phase 2: Migrate `zmk-config-dongle` on the `gzll` Branch

#### 1. West Manifest & Build Matrix
- **Modify `config/west.yml`**: Replace `damex/zmk-feature-split-esb` with `zmk-feature-split-gzll` (with `import: true` so `sdk-nrfxlib` is pulled in).
- **Modify `build.yaml`**:
  - `corne_dongle` -> `artifact-name: corne_gzll_dongle`
  - `corne_gzll_left` -> `artifact-name: corne_gzll_left`
  - `corne_gzll_right` -> `artifact-name: corne_gzll_right`
  - `settings_reset` -> `artifact-name: settings_reset`

#### 2. Kconfig & Keymap Simplification (`config/`)
- **Modify `config/corne_dongle.conf`**:
  - Remove `CONFIG_ZMK_SPLIT_ESB*`, `CONFIG_ESB_*`, `CONFIG_CRC`, `CONFIG_ZMK_POINTING`.
  - Enable `CONFIG_ZMK_SPLIT_GZLL=y`, `CONFIG_GZLL=y`, `CONFIG_GAZELL=y`, `CONFIG_CLOCK_CONTROL_NRF=y`.
- **Replace `config/corne_esb.conf` with `config/corne_gzll.conf`**:
  - Same Gazell Kconfigs + `CONFIG_ZMK_KSCAN_DEBOUNCE_PRESS_MS=3`, `CONFIG_ZMK_KSCAN_DEBOUNCE_RELEASE_MS=5`, `CONFIG_ZMK_SLEEP=n`, no `CONFIG_ZMK_POINTING`.
- **Modify `config/corne_dongle.keymap`**:
  - Remove `ZMK_POINTING_DEFAULT_MOVE_VAL`, `<dt-bindings/zmk/pointing.h>`, `&msc`, `&tog 4`, and `mouse_layer`.

#### 3. Shield Overlays & Devicetree (`boards/shields/`)
- **Replace `boards/shields/corne_dongle/esb_shared.dtsi` with `gzll_shared.dtsi`**:
  ```dts
  / {
      gzll_link {
          compatible = "zmk,split-gzll";
          base-address = [D2 4B A7 6E];
          channels = <4 12 24 38 52 64 76>;
          tx-power-dbm = <8>;
          bitrate-kbps = <2000>;
          max-tx-attempts = <15>;
          peripheral-timeout-ms = <5000>;

          peripherals {
              left: peripheral_left {
                  pipe = <1>;
                  prefix = <0x93>;
              };
              right: peripheral_right {
                  pipe = <2>;
                  prefix = <0x6D>;
              };
          };
      };
  };
  ```
- **Modify `boards/shields/corne_dongle/corne_dongle.overlay`**:
  - Include `"gzll_shared.dtsi"` instead of `"esb_shared.dtsi"`.
  - Keep `Kconfig.defconfig` (`CONFIG_ZMK_SPLIT_ROLE_CENTRAL=y`, `CONFIG_ZMK_SPLIT=y`, `CONFIG_ZMK_SPLIT_BLE_CENTRAL_PERIPHERALS=2`).
- **Rename `boards/shields/corne_esb/` -> `boards/shields/corne_gzll/`**:
  - Rename `corne_esb.dtsi` -> `corne_gzll.dtsi`, `corne_esb_left.overlay` -> `corne_gzll_left.overlay`, `corne_esb_right.overlay` -> `corne_gzll_right.overlay`.
  - Update `Kconfig.shield` and `Kconfig.defconfig` (`SHIELD_CORNE_GZLL_LEFT`, `SHIELD_CORNE_GZLL_RIGHT`).
  - Replace `esb_shared.dtsi` with `gzll_shared.dtsi` and set `chosen { zmk,gzll-self = &left; };` (and `&right`).

---

## Verification Plan

### Automated Build Verification
Run via GitHub Actions (`.github/workflows/build.yml`) or local `west build` for all 3 targets:
- `nice_nano//zmk` + `corne_dongle`
- `nice_nano//zmk` + `corne_gzll_left`
- `nice_nano//zmk` + `corne_gzll_right`

Verify zero linker/Kconfig errors for `CONFIG_GZLL` / `nrf_gzll` and no `TIMER` / `PPI` / `SWI` conflicts.

### Manual Hardware Verification (`nice!nano` + Corne + Dongle)
1. Flash `corne_gzll_dongle.uf2`, `corne_gzll_left.uf2`, and `corne_gzll_right.uf2`.
2. Plug the dongle into USB and confirm it enumerates as `Corne` HID keyboard.
3. Test simultaneous typing, fast key rolls, and layer holds (`&mo 1`, `&mo 2`, conditional layer 3) on both halves.
4. Test 2.4 GHz interference resilience near Wi-Fi to confirm Gazell frequency hopping prevents stuck/dropped keys.
5. Power-cycle one half while the dongle is connected and verify automatic resync on the next keypress.
