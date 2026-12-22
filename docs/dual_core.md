# Motivation

There currently doesn’t exist a unified firmware architecture. Additionally for our chose STM32H745 micro, the smaller Cortex-M4 core is left completely unused.

In order to improve utilization and create a development environment where a stable communications stack can support various changing applications on each ACU this RFC posits that the M4 core can cleanly be used to handle the comms stack.

This RFC additionally specifies bootloader changes required to support the dual core architecture.

## Why Dual Core?

The STM32H745 has a Cortex -M7 and Cortex-M4.

- The M7 core is clocked faster with a deeper pipeline, a designated cache, and a DSP unit.
- The M4 has a shallower pipeline and no cache.

As we are currently planning, the M7 core is sufficient for any of our application tasks. This RFC suggests the following split utilizing the M4 core:

1. **M7:** system application.
2. **M4:** lwIP/TCP/ftp, bootloader, FlatBuffer and inbound message verification.

## Why not just leave lwIP on the M7?

1. **Determinism**

Network traffic is inherently random and lwIP adds interrupts timer configurations and repeated memory fetches. These can both pollute the M7’s cache as well as create stackup when the network is busy and the M7 is performing critical work.

If we move the network processing to the M4 then we have parallelism and the M7 can be free to process network commands on its own time.

1. **Maintainability and Architecture**

Network code is expected to be fairly stable, but application code isn’t. Application code for various ACUs will vary and we can improve the developer environment by separating application and network code. Application developers can poll the inbound network queue with one function and push into the network with another greatly simplifying this part of development. If the network stack or anything else changes we don’t have to worry about a developer intertwining their application code with the network as we have a clear separation.

1. **Monitoring**

We can use the M4 core to observer the M7 core and help report back errors and log larger issues. The M7 core can monitor the M4 core’s progress in network tasks. This can help with debugging and faults as we can get a clearer picture of what is actually going wrong.]

## Flatbuffers

*I am told we want to use flat buffers.*

While flat buffers supports 0 copy parsing this RFC prefer copy-in/copy-out behavior between cores. The reason for this is that managing object lifetimes between cores can lead to whole classes of bugs. When observing existing RECO code the data size seems to be about ~200 bytes for which copying is trivial.

Flatbuffers provides validation code generation which we can place on the M4 to ensure that inbound messages are valid/not-corrupted.

# Proposal

## Assumptions

1. **The bootloader remains small and reusable.** It initializes only what is required for update/recovery, then hands off. Application peripheral state is initialized from scratch after handoff.
2. **Radiation bit flips and remote bootloader updates remain out of scope.** Same assumptions as the bootloader RFC.
3. **One Ethernet interface.** The expected network peer is the flight computer.
4. **No heap is required in the embedded message path.** Queue storage and FlatBuffer builders use bounded static storage.

## Requirements

1. **Network traffic reaches the M7 without an M7 network stack.** The M4 successfully transfers unpacked network traffic to the M7.
2. **Inter core communication is bounded and lock free.** SRSW queues with fixed bounds in shared SRAM to avoid locks.
3. **The M7 safety is tolerant to reasonable M4 faults**. If the network stack goes down the M7 core can still continue to operate and potentially reset itself if needed.
4. **Either core can detect loss of progress in the other.** Via heartbeat counters/watchdogs either core should be able to tell if the other is stalled. Only the M7 owns the board reset though.
5. **Each image is identifiable and integrity-checkable.** Metadata includes build identity, size, image integrity, and IPC compatibility.
6. **M7 and M4 firmware images are checkable for IPC compatibility.** An IPC value can be assigned based on the current Flatbuffers schema. This will enforce that the two images are compatible and help with debugging from issues such as ‘flashed the wrong image’.
7. **IPC queues are sized for expected traffic without runtime flow control**. Queue depth is selected with margin based on expected network traffic.

# Implementation

## High Level Architecture

image.png

## Core Responsibilities

|  | **M7** | **M4** |
| --- | --- | --- |
| Bootloader | No | Yes |
| System App | Yes | No |
| lwIP and TCP | No | yes |
| Flatbuffer Verification | No (anything in IPC is assumed correct) | Yes |
| Flatbuffer code | Yes | Yes |
| Hardware watchdog | Fed by M7 | No |
| Software Monitor | monitors IPC consumption and network consumption | monitors IPC consumption and app progress |

## Boot Sequence

1. The non-volatile config bytes are pre-provisioned into each STM to start only the M4 core from (#BOOT_START).
2. Bootloader starts on the M4 core from (#BOOT_START)
3. Bootloader records reset state and performs requested updates/actions checks images etc. (detailed in the bootloader RFC).
4. Bootloader configures the network peripherals/stack to be nominal for the M4.
5. Bootlaoder releases M7 core to run starting from the application image.
6. Bootloader jumps (BX) into M4 network code.
7. Network code reconfigures peripherals in case boot loader was out of contract.
8. M4 and M7 cores do compatibility handshake. M4 ready → M7 ready → M4 active.
9. System is in running state.

Either application ought to not depend on the hardware state left by the bootloader.

## Image Metadata Header

The existing bootloader RFC details a metadata header. In the two core design some more metadata can be stored in each image. The image locations themselves are fixed by the linker script(s).

```c
typedef struct __attribute__((packed)) {
		uint16_t meta_version;
		uint16_t ipc_major;
		uint16_t ipc_minor;
		uint32_t image_size_bytes;
		uint32_t image_crc;
		uint8_t  git_hash[20];
} image_header_t;
```

| Item | Function |
| --- | --- |
| `meta_version` | Version of `image_header_t` |
| `ipc_major`  | Breaking version of IPC/message formats. |
| `ipc_minor` | Non breaking version of IPC/message formats for bookkeeping. |
| `image_size_bytes` | Size of image for integrity check. |
| `image_crc` | CRC for integrity check. |
| `git_hash[20]` | What version of the firmware did the image come from. |

## Hardware Config Header

Both cores (especially the M4 though) should have access to the hardware config header which describes the IP address and unique board ID. This is mentioned in the bootloader RFC but codified here. The MAC address of the device can be generated from the ipv4 as it is specified unique if needed.

```c
typedef struct __attribute__((packed)) {
		uint16_t meta_version;
		uint8_t ipv4[4];
		uint16_t u_board_id;
} hardware_config_t;
```

This header ought to be provisioned configured one time over debug to the chip on the interfacing board and then expected to remain static regardless of application image status (same as the bootloader). The bootloader will then copy it over + additional metadata into shared memory.

## Memory Ownership

| Owner | Function |
| --- | --- |
| M7-Private | m7 stack, owned peripheral buffers etc. |
| M4-Private | m4 stack, owned peripheral buffers, lwIP provisioned buffers. |
| Shared | IPC queues, IPC handshake state, per core health status, minimally the header of the other image (readable). **All shared memory must be marked non-cacheable to avoid cache coherency issues with the M7 core.** |

The memory ownership can be specified via linker scripts builds should fail if reserved regions overlap.

TODO spreadsheet memory map once images are more codified.

## The Inter-Core Queues

The serialized FlatBuffers can be copied into/out of two fixed-size SRSW rings. Pointers into queue storage should never be exposed to application code as there is no lifetime guarantee.

1. M4→M7: Inbound messages that will be checked then passed to the M7 core for action.
2. M7→M4: outbound telemetry, responses, and other traffic that goes to the FC.

This split allows telemetry to not clog inbound commands that could be timing sensitive. Right now there is no flow control so when the queues fill up **excess messages will be dropped.** If the queues are sized appropriately this won't be an issue but V2 can bolster the design.

Each slot in the queue should be fixed length for simplicity and can be length prefixed. This lets us observe queue fill by number of slots used.

```c
typedef struct {
		uint16_t length_bytes;
		uint8_t data[IPC_MAX_MESSAGE];
} ipc_slot_t;
```

## Queue Access

### M4→M7

1. Reassemble the network frame.
2. Run validity checks and throw out an invalid frame.
3. Run the FlatBuffer verifier.
4. Copy the complete FlatBuffer into an IPC slot.

### M7→M4

The same but reversed.

## Memory Ordering

Each ring has one writer for head and one writer for tail.

image.png

To ensure proper memory access ordering:

Producer ought to:

1. Write slot payload and length
2. DMB
3. Publish the new HEAD (increment head position)

(this ensures that the data is fully committed to memory before the head position is)

Consumer ought to:

1. Observe HEAD (when head is not right in front of tail there are things to be read)
2. DMB
3. Copy the slot into it’s own memory
4. DMB
5. Publish new TAIL

(this ensures that the data corresponds to the head position we think it does)

As is conventional with this queue:

- If head == tail: queue is empty.
- If next(head) == tail: queue is full.

## Schema

The FlatBuffer schema should be the source of truth for the FC ↔ micro and M4 ↔ M7 messages.

## Envelope

Each message should include metadata about what IPC version it is on for robustness.

## Flatbuffers

There are 2 Flatbuffers libraries (flatc and flatcc). Flatc is written by google in C++. Flatcc is open source and written for C.

We can use flatcc with the rest of the C-based microcontroller C code.

## Inter Core Health Monitor

Health monitoring can potentially be very complicated but this RFC will describe a simple implementation. Each core owns a status block in shared non-cacheable memory. The owner is the only writer, the other core reads it.

There are health statuses we can track like this

1. Core is stuck/not executing
2. Core isn’t stuck but it’s service is down
3. Core is healthy but something downstream of it isn’t working.

Each status block is updated with a seq counter. (writer increments before and after writing, must be even before/after times for a valid read).

```c
typedef struct {
		uint16_t seqlock;
		uint16_t core_health_heartbeat;
		uint16_t service_health_heartbeat;
		uint16_t upstream_issue;
} core_status_t;
```

For instance `core_health_heartbeat` is incremented in the main loop (similar to KICK_COP style), and `service_health_heartbeat` is incremented in the main service task.

This allows the M7 to effectively measure if the M4 continues to use it’s network tasks.

The M4 can monitor similar diagnostics about the M7 with less patience than the IWDG to send warnings back to the FC or cache logs.

## Reset Ownership

As stated, the M7 has reset ownership and owns the IWDG. If the M4 stalls the M7’s behaviors are application defined as some applications might not care and some might care a lot.

# Risks

## M4 Crash/bad network stack

If the M4 networking stack goes down. The m7 ought to detect this and then application code decides what to do.

## M7 crash/is stuck

The M4 core ought to be able to log this or report to the FC before the reset occurs if it desires.

## Queue overflow/corruption

There is no flow control so overflow packets will be dropped (loss of data).

## IPC version mismatch

If the IPC **major versions** mismatch the device ought to not boot. additionally when looking at metadata packets that somehow have an IPC mismatch should be dropped/ignored.

## Malformed buffers from the FC

The M4 will verify every inbound FlatBuffer before queuing it. Bad TCP frames will be dropped. Application code can do semantic validation on inbound message if desired.

# Validation and Test Plan

The implementation is not complete until the following are tested on hardware:

1. Force M4 stalls and verify the M7 distinguishes a stopped M4 from link-down and FC-disconnected states.
2. Force M7 stalls and verify the M4 detects the missed application heartbeat before the IWDG timeout.
3. Stall each IPC consumer independently and verify queue-progress monitoring detects the failure even while the peer heartbeat still advances.
4. Force queue overflow, malformed frames, and IPC-major mismatch and verify bounded failure behavior.
5. Verify application boot after the bootloader has used Ethernet/TFTP.
6. Verify the bootloader never boots an invalid image or an IPC-major-incompatible M7/M4 pair.
7. Verify both bootloader and M4 derive the same MAC from the provisioned static IPv4 address.

# Timeline

Estimated dev time for POC: 1-1.5 weeks. Required hardware: stm32h745 dev board. Bootloader is nice to have but not strictly blocking.

# References

stm32h745 reference manual

stm32h745 datasheet

stm32h7 series cortex-m7 programming manual

IWDG manual

flatbuffers documentation

lwip documentation

bootloader RFC

# Notes: Bootloader Changes

## Bounded Bootloader Wait

The bootloader ought not wait indefinitely for the flight computer when it has a valid image. After completing validation and finishing network bringup it ought to enter a fixed intervention window where it:

Also the flight computer needs a way to find existing devices so:

1. The bootloader ought to: send a bootloader beacon (udp multicast with it’s metadata) so the flight computer can discover the device and request that it remain in the bootloader.
2. If the bootloader is successfully discovered this information must be populated to shared memory so that the M4 knows that it has been found. The IP of the flight computer should be populated there for the M4 to.
3. If no IP was found the M4 will multicast until resolved.
4. Wait for FC commands only in this interval
5. If the FC requests an update remain in the bootloader and perform it.
6. If the interval expires and al the images are valid boot M7/M4.

## Bootloader Changes to Boot on the M4 (instead of M7)

1. Read provisioned hardware config.
2. Validate both images.
3. Hold the m4 until the m7 has initialized 0th stage peripherals (shared clocks).
4. Release to the m4 image boot address.
5. Does not leave ethernet/dma active such that the M4 networking code will break.

## Independent updates

The M4 and M7 image should be able to be independently updated.