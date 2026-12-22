# Reference firmware TODO

**Demo goal** — On the NUCLEO-H755ZI-Q, send two status requests from a host to the bootloader-provided IPv4 address. Each reply must carry the matching request ID and a counter advanced independently by a periodic CM7 FreeRTOS task. CM4 owns Ethernet, lwIP and network validation. CM7 keeps running through cable loss and the next request succeeds after reconnection.

Use the supplied bootloader `shared/memory.ld` layout below as the baseline. The [dual-core RFC](dual_core.md), [architecture brief](acu_firmware_architecture.md) and [H745 workbook](STM32H745%20Memory%20Map.xlsx) provide design context for the H755 target. The [older bootloader proposal](bootloader_spec.md) is historical background.

**Working protocol assumption** — Use UDP/FlatBuffers for the application. Confirm TCP/FlatBuffers for the bootloader with its maintainers. Keep loader transport details out of the application demo.

## 1. Fix CMake wiring

- [ ] Export `applications/reference/include` from `app_reference` and correct the `acu_ipc` include path to match [ipc.h](../interfaces/ipc/ipc.h). Build both images from the [target root](../targets/nucleo_h755zi_q/reference/CMakeLists.txt) using the vendored CubeH7 tree. Remove checkout-specific paths through reproducible generation or build integration. Record tool versions and presets.
## 2. Replace CubeMX's default linker layouts

The generated CM7 and CM4 images start at the loader and hardware config addresses respectively. **Verify both new ELF layouts before flashing a provisioned board.**

- [ ] Make [the board memory map](../platform/boards/nucleo_h755zi_q/memory_map.ld) the single source of physical regions selected by the target. Have both core scripts include it and share the same revision with the loader build. Track it as a CMake link dependency. Keep section placement in per-image scripts that survive Cube regeneration.
- [ ] Place each image header in its own 1 KiB region and its vector table at the start of the corresponding code region. Set VTOR accordingly. Verify the initial stack, reset entry, all flash load addresses and image packaging against each ELF. Preserve loader and hardware config sectors during application flashing.
- [ ] Preserve the loader's address-only symbols `__bl_img_start`, `__cm4_img_hdr_start`, `__cm4_img_start` and `__hw_config_start`. Derive any needed CM7 equivalents from region origins and agree on their names. Assert bounds, non-overlap and 0x400 vector alignment for both images.
- [ ] Record board variant and layout revision with the artifacts. Compare loader and app region origins and lengths before combining images. When only a loader binary is available, request its map or layout manifest. A matching board ID alone cannot detect two revisions of the same board map.

| Flash region | Origin | Length |
| --- | --- | --- |
| `BL_FLASH` | `0x08000000` | 128 KiB |
| `CM4_IMAGE_HEADER_FLASH` | `0x08020000` | 1 KiB |
| `CM4_IMAGE_FLASH` | `0x08020400` | 255 KiB |
| `CM7_IMAGE_HEADER_FLASH` | `0x08060000` | 1 KiB |
| `CM7_IMAGE_FLASH` | `0x08060400` | 639 KiB |
| `HW_CONFIG_FLASH` | `0x08100000` | 128 KiB |

| CM4 region | Alias origin | Length |
| --- | --- | --- |
| `M4_RAM` | `0x10000000` | 128 KiB |
| `LWIP_HEAP` | `0x10020000` | 32 KiB |
| `ETH_RX_DESC` | `0x10040000` | 96 B |
| `ETH_TX_DESC` | `0x10040060` | 96 B |
| `ETH_RX_POOL` | `0x100400C0` | 0x7F40 (32,576 B) |

## 3. Establish startup and the bootloader handoff

- [ ] Confirm option bytes, clock ownership, release order, jump state and timeouts. Cube currently uses CM7 clock setup and HSEM 0 to wake CM4. Reconcile this with the RFC's CM4-first loader and its separate note about CM7 early clock setup.
- [ ] Agree on header field offsets, byte order, version, image size units, CRC coverage, build identity and IPC version rules for independently updated images.
- [ ] Confirm whether the CM4 setup hook reads the carrier config directly via `__hw_config_start` in flash or consumes a loader-published copy. The supplied map defines flash config only. Agree on shared RAM location, size, alignment, publication order and warm-reset validity for transient handoff data.
- [ ] Define the loader record in a shared interface with fixed-width fields and compile-time size/offset checks. Include the proposed `hardware_config_t` fields (`meta_version`, `ipv4[4]`, `u_board_id`), FC discovery result and FC IPv4. Confirm which reset information and image metadata the loader copies and which headers each core reads directly from flash.
- [ ] Reserve the handoff in both linkers as `NOLOAD`, outside startup zero/copy ranges, stacks, heaps and queue clearing. Verify both startup paths preserve it. Map shared SRAM non-cacheable and shareable on CM7 before access. Keep the published loader record read-only to both apps. Assign one initializer for runtime IPC.
- [ ] Validate version, freshness, board identity and IPv4 before CM4 starts networking. Snapshot validated fields locally. For missing, stale or malformed device config, report a diagnostic and leave the interface down. A valid device config with an undiscovered FC should still bring up Ethernet and start discovery.
- [ ] Check both map files against the workbook's physical SRAM allocations. Count CM4's `0x10000000` and `0x30000000` D2 views once. Keep CM4 globals and stack in SRAM1, heaps in SRAM2, Ethernet DMA storage in SRAM3 and shared state in SRAM4. Verify CM7 private allocations separately.
- [ ] While the loader is unavailable, use a clearly labelled bench build on an unprovisioned board. Verify its reset entry reaches both tasks. Provide a fixture for the same config decoder with selectable board ID, IPv4 and FC discovery state. Test two IPs without IOC regeneration. Exclude the fixture from loader builds.

## 4. Bring up CM4 Ethernet and lwIP

- [ ] Define how the loader stops ETH DMA and interrupts before jumping. Reinitialize application peripherals, descriptors, PHY and lwIP from a known state. Verify the LAN8742 driver, RMII pins, reference clock, IRQ and link thread after both cold boot and loader network activity.
- [ ] Provide a CM4 application setup hook that reads the validated config header, selects mask and gateway, and derives the MAC before [MX_LWIP_Init()](../targets/nucleo_h755zi_q/reference/CM4/Core/Src/main.c#L213). Cube assigns `192.168.2.4/24` and a zero gateway **inside** that function. Apply runtime values in [USER CODE IP_ADDRESSES](../targets/nucleo_h755zi_q/reference/CM4/LWIP/App/lwip.c#L79) before address conversion and `netif_add`. An assignment before the call alone gets overwritten.
- [ ] Agree on a one-to-one locally administered unicast MAC mapping that retains all four unique IPv4 octets. Share test vectors with the loader. Replace the generated MAC in [USER CODE MACADDRESS](../targets/nucleo_h755zi_q/reference/CM4/LWIP/Target/ethernetif.c#L234) before `HAL_ETH_Init`. Check that the loader, MAC hardware and lwIP interface agree. Regenerate from the IOC and repeat the identity checks.
- [ ] Bind [LWIP_RAM_HEAP_POINTER](../targets/nucleo_h755zi_q/reference/CM4/LWIP/Target/lwipopts.h#L55) to the board's `LWIP_HEAP` instead of Cube's `0x30004000`. Account for allocator overhead within 32 KiB and reserve the FreeRTOS heap separately.
- [ ] Map `.RxDescripSection`, `.TxDescripSection` and `.Rx_PoolSection` to their SRAM3 regions above. Check descriptor sizes against 96 B per direction, alignment, section bounds and non-overlap at link time. Verify the addresses actually passed to ETH DMA for descriptors and buffers are DMA-accessible. The supplied addresses are CM4 aliases.
- [ ] Keep the [driver's 12 buffers](../targets/nucleo_h755zi_q/reference/CM4/LWIP/Target/ethernetif.c#L98). The payload alone uses 18 KiB. Check the linked pool including custom pbuf headers, padding and lwIP overhead against 32,576 B, then exercise burst traffic. The [IOC](../targets/nucleo_h755zi_q/reference/reference.ioc) has no explicit RX pool setting. The linker reservation supersedes the workbook's 16 KiB estimate.
- [ ] Prove link-up, ARP, ping and a CM4-local UDP reply on the provisioned address. Verify the generated IP never appears on the wire when a different IP is supplied. Reuse a valid discovered FC address, otherwise multicast until discovery succeeds.

## 5. Run the application and exchange messages

- [x] Call `application_init()` in each core's `main()` after kernel initialization and before scheduler startup.
- [ ] Create a periodic task in CM7's `application_init()`. Implement a periodic CM7 counter with a documented period and an optional board LED via the board API. Verify timing with Ethernet disconnected. Keep the network service on CM4.
- [ ] Implement two bounded single-producer/single-consumer rings in [interfaces/ipc](../interfaces/ipc). Check the proposed SRAM4 budget of 20 KiB inbound, 40 KiB outbound and 1 KiB metadata against the handoff, health blocks and alignment. Size slots for expected bursts, copy payloads, validate lengths, order index publication with memory barriers and count full-queue drops.
- [ ] Implement CM4 ready → CM7 ready → CM4 active with per-core identity, boot generation, IPC version checks and bounded waits. Reject incompatible majors before accepting traffic. Use dedicated HSEM notifications for runtime wakeups and recheck queue state after missed signals.
- [ ] Define FlatBuffers request and response schemas. Verify inbound UDP payloads on CM4 before copying them into IPC. Route a validated status request through CM4 → CM7 → CM4. Return the request ID and current counter. Bound response waits and reject stale responses. Exercise the IPC round trip independently before enabling host requests.
- [ ] Publish separate core and service heartbeats with consistent snapshots. Track queue progress independently. Distinguish a stalled peer, stalled consumer, link loss and absent FC. Confirm CM7 watchdog/reset ownership, update and crash action encodings in `RTC_BKP0R`, and responsibility for capturing reset flags before they are cleared.

## 6. Acceptance checks

- [ ] Document build, ST-LINK flash ranges, host subnet, UDP port, request bytes, expected counter delta and diagnostics. Repeat the demo after cold boot, software reset and cable reconnection. Verify a malformed request, a full ring and a missing peer produce bounded failures.
- [ ] Stall each consumer while its heartbeat advances. Stall CM4 and verify CM7 continues its periodic task. Stall CM7 and verify CM4 detects loss of progress before the watchdog expires.
- [ ] Once loader artifacts are available, compare the fixture against a real handoff dump. Test both FC discovery paths, boot after a network update, matching MACs, preserved config across independent image updates, and rejection of corrupt or IPC-incompatible images. Verify update and crash resets return to the expected loader action.
