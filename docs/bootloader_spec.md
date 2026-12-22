# Motivation

## Current Micro Update Strategy

Our current method of updating software that runs on microcontrollers (micros) is to use a serial link (ie. JTAG / SWD debugger), that must be physically connected to the micro, to update the contents of flash.

To do this, we must have access to the JTAG / SWD connector on the respective board, which is not realistic when the AVI bay is fully integrated.

Fundamentally, this methodology is extremely primitive and can cause hour(s) of delay during testing due to the need of de-integrating the AVI bay.

## Why are micros special?

Our micros won’t be running Linux!

The high level goal is that we should be able to update software on micros in a “remote” fashion, similar to how we can update software on beaglebones and raspberry pis (ethernet!). The typical workflow for those devices is

1. ssh into the device
2. copy updated software image into that device’s filesystem
3. run updated software image
4. observe behavior of updated image
    1. if behavior is nominal, continue operations
    2. if behavior is not nominal:
        1. diagnose the issue
        2. update software
        3. start from step 1 again

This is feasible because beaglebones and raspberry pis run Linux, which automatically have an ssh daemon, filesystem, etc. Our micros will not have these luxuries as they will not be running Linux.

# Proposal

## Assumptions

1. **Radiation bit flips are not a concern**

   This proposal does not design for potential radiation bit flips. The hardware does not take this into account either. The risk of radiation bit flips is documented in the risks section.

2. **The bootloader need not be updated remotely**

   We assume that the design of the bootloader is stable, and that it will not need to be updated remotely. The risk of a faulty bootloader is documented in the risks section.


## Requirements

1. **Update software remotely**

   We must be able to update the software without needing to reprogram flash over a serial connection.

   We can do this by using ***ethernet*** to perform a software update (and for general communication with micros).

2. **Resilience against faulty updates**

   A faulty update can look like updated software crashing, or manually observing off-nominal behavior with updated software. From either of these scenarios, we should be able to update the software such that we are not running a faulty image.

   To prevent a faulty image from bricking our micro, we will have a first-stage program that will be the first program to run when a micro is reset (the bootloader), which will handle the software update protocol on the micro-side.


## Bootloader

The first program to run on reset of the micro will be the bootloader. It is fundamentally responsible for:

1. Performing some specified action of the software update protocol (if one is required)
2. Booting into the desired system application

## High Level Software Update Flow

The steps shown below are explained in detail in the software update protocol section.

nominal_micro_update.svg

off_nominal_micro_update.svg

# Implementation

## Flash Layout

```
STM32H745 2 MB internal flash

Bank 1: 0x0800_0000 - 0x080F_FFFF
------------------------------------------------
0x0800_0000  Sector 0   128 KB   Bootloader (256 kb allocated)
0x0802_0000  Sector 1   128 KB   Bootloader
0x0804_0000  Sector 2   128 KB   System App (512 kb allocated)
0x0806_0000  Sector 3   128 KB   System App
0x0808_0000  Sector 4   128 KB   System App
0x080A_0000  Sector 5   128 KB   System App
0x080C_0000  Sector 6   128 KB   Metadata (ie. IP address, system app hash) (128 kb allocated)
0x080E_0000  Sector 7   128 KB   Free

Bank 2: 0x0810_0000 - 0x081F_FFFF
------------------------------------------------
0x0810_0000  Sector 0   128 KB   Free
...
0x081F_FFFF
```

The bootloader will be the first program to run on reset of the micro, and therefore will need to be placed at a location that the boot ROM can find it.

This location will be `0x0800_0000` , which is mentioned as the cortex-m7 flash boot address.

The rest of the locations are ultimately arbitrary, with the number of sectors allocated to them being an estimate of their maximum size. Note that RECO’s software image currently takes up `430 kb` , and links in a few large math libraries, so most other system apps should not exceed this amount.

## Stored Data In Flash

We store metadata about the contents in flash in a data structure within flash itself.

This information is useful to track, and will be telemetered to the flight computer so that we can observe the contents of flash remotely.

### `ImageInfo` Data Structure

`ImageInfo` contains information about the system application in flash, as detailed below:

```rust
/// Information about the system application in flash
struct ImageInfo {
	/// The hash of the image
	hash: u32,
	/// Size of the image (in kb)
	size: u16,
}
```

### IP Address

The IP address, which will be of type Ipv4, will also be stored in flash.

This will be baked into flash and write-protected against so that it cannot be overwritten, ultimately giving us a static IP for the device.

## Stored Data In Registers

To assist with the software update process, we store information in the real time control backup registers, AKA `RTC_BKPxR`.

These registers are 32-bits wide, save state on system reset, and only lose state on loss of power. Out of power-on-reset, these registers read `0` .

### Bootloader Action To Take (`RTC_BKP0R`)

`RTC_BKP0R` stores the bootloader action to take, with regards to the software update protocol. This action is the default action that will take place during a power-on-reset event.

The actions to take are described below:

```rust
enum BootloaderAction {
	/// Default action
	Update,
	CrashContingency,
}
```

#### Update

The `Update` action tells the bootloader that an update is needed for slot B’s image slot. This action is the default action.

<aside>

Note: This may not always result in an update taking place as the system app image might already match the image on the TFTP server.

</aside>

#### Crash Contingency

The `CrashContingency` action tells the bootloader that the app image that was attempted to be ran has crashed.

The bootloader notifies the flight computer of what happened, and waits for a command from the flight computer on next steps.

## TFTP Server

The software update will occur using the trivial file transfer protocol (TFTP).

Dnsmasq is an open-source software system that runs on Linux and runs a TFTP server.

A TFTP server will live on the host (meerkat in MC), containing a filesystem that holds the update contents. The filesystem will have subdirectories named after the IPs that our micros are assigned. Each subdirectory will hold the update contents for the corresponding micro.

For example, lets say that RECO’s IP is `192.168.1.70` . The TFTP server’s filesystem will look something like

```
load/                  # root directory of the TFTP server
└── 192.168.1.70/      # RECO subdirectory, named after RECO's static IP
    └── new_image.bin  # new firmware image
    └── new_image.hash # new firmware image's hash
```

The `.bin` file is the actual firmware image that is meant to be programmed into flash, and the `.hash` file contains the hash of the `.bin` file, which is used for validating that the image was correctly programmed into flash.

## Ethernet On Micros

To facilitate the software update, we will use ethernet communication between the host
(meerkat in MC) and the target micro. This involves “assigning” each micro a static IP, which can just be some IP that lives in flash.

We will be using TFTP since we will be interacting with a host that has a TFTP server that contains our desired new software.

## System Reset

A system reset is a way to restart the micro software without disconnecting power.

System resets ultimately land us back in the bootloader as the bootloader is the first program that runs on any reset of the micro.

A system reset can be issued by issuing the `SYSRESETREQ` signal from the cortex m7 core.

<aside>

Note: The RTC backup registers (`RTC_BKPxR`) still keep their state in a software reset as there has been no power loss.

</aside>

## Watchdog

The independent watchdog (IWDG) is a hardware mechanism that can automatically issue a system reset if it is not “fed”.

“Feeding” the watchdog simply means updating a register before its value reaches a certain threshold. In this case once the watchdog is enabled, it counts down from `0xFFF` . The count can be restarted (start counting down from `0xFFF` again) if `0x0000AAAA` is written to the `IWDG_KR` register.

The watchdog can help mitigate scenarios where the system app is stuck and is unable to receive commands from the flight computer, as documented in the risks section.

Information about configuring the IWDG itself can be found in the reference manual and also in this document.

## Software Update Protocol

The software update process will involve the host (flight computer) and the target device (micro who’s software is being updated).

### Protocol Steps

#### 1. Flight computer sends `Update` command to the target micro

A micro can receive the `Update` command in two states:

1. Already in the bootloader
    1. In this case, proceed to the next step.
2. In the system app
    1. In this case, we must go to the bootloader to perform the update. We do the following actions:
        1. Set the bootloader-action-to-take register to the value corresponding to `Update`
        2. Issue a system reset, which will take us to the bootloader

### 2. Micro obtains new software image’s hash

At this point, we are in the bootloader. The bootloader always checks the bootloader-action-to-take register to figure out what action it should take. In this case, it will indicate that an `Update` is required.

We retrieve the update’s image hash, which is stored in a file under the micro’s ip-based subdirectory in the TFTP server, before retrieving and programming the update’s image in flash.

### 3. Micro decides on whether an update is required

The micro compares the recently-retrieved update’s image hash with the current image hash, which is retrieved from the `ImageInfo` data structure. The outcomes are detailed below:

1. Hash mismatch
    1. The bootloader deems that an update is necessary, so it pulls the update’s software image over TFTP, and programs it into the system app location in flash.
2. Hash match
    1. The bootloader deems that an update is NOT necessary and continues to the next step.

### 4. Micro jumps to system app, which has just been updated

Now that we have the appropriate image that we want to boot into, we can boot into that image.

### 5. Off-nominal update (program running but off-nominally)

At this point we are running the updated software, however we observe some off-nominal behavior with the system (ie. sensors not collecting data as expected, etc).

Our goal at this point is simply to update the program again. This can be done by repeating
step 1 to force the micro to run the software update protocol again.

In the event that our program runs but is in a state such that it cannot interpret an `Update` command, refer to the risks section for the expected behavior.

### 6. Off-nominal update (system app crashed)

At this point we are running the updated software, however the software crashed due to some error.

Our goal at this point is to notify the flight computer of what happened and wait for a command on what to do next. Refer to the crashed programs section to see how this is handled.

### 7. Nominal update

At this point we are running the updated software and observe nominal behavior.

There is nothing left for us to do at this point, and the software update has completed.

# Risks

## System App Crashes

System app crashes are the result of a runtime error in the app.

Program crashes lead to specific fault handlers (ie. `BusFault` , `MemManage` , `HardFault` ), where handlers that are not enabled automatically escalate to the `HardFault` handler which is always enabled.

We can configure handlers that we want to enable to set some state in the RTC backup registers and then perform a system reset. This will land us in the bootloader, which can observe the state that was set and can take appropriate measures from there.

## System App Is Stuck

System apps can get stuck if they are unable to progress due to infinite loops, etc. A stuck system app may also look like an app that is simply not performing key expected functionalities.

We can recover from stuck system apps using the independent watchdog (IWDG). Programs can “feed” the watchdog periodically in nominal behavior.

Programs that are stuck in infinite loops / flat out not “feeding” the watchdog will result in the micro issuing a system reset which will land us back in the bootloader, where we can identify an IWDG-initiated system reset by checking the status of the `IWDG1RSTF` bit in the reset status register (`RCC_RSR`). If the bit is set, we can telemeter this information to the flight computer and wait for a command on next steps.

## Radiation Bit Flips

Per assumption 1, radiation bit flip protection is not in scope of this design.

In the event that a radiation bit flip occurs in the system app section of flash, we can detect this by comparing the actual hash of the image in flash with the stored hash of the image (from when it was initially programmed into flash). If these differ, we can automatically pull an update.

In the event that a radiation bit flip occurs in the bootloader, we will need to reprogram the bootloader into flash over a serial link.

## Faulty Bootloader

Per assumption 2, a faulty bootloader is not in scope of this design.

We will need to reprogram the bootloader into flash over a serial link.

## Malicious Writes

Malicious writes look like a system app overwriting sections of flash that it is not supposed to overwrite.

We can mitigate this by adding flash-write protection for sections of flash that should not be written to at all (ie. the bootloader, ip address).

For sections of flash that we want to protect against malicious writes, but are still written to in nominal behavior (ie. data structures in flash, system app itself via the bootloader):

1. Data structures in flash (`ImageInfo`)
    1. This data structure simply stores info about the system app, and we use this information in the bootloader to see whether an update is needed (image hash).
        1. A corrupted image hash just looks like an update is needed, so an update will occur which will reprogram the system app and also updated the image hash.
2. System app
    1. A system app that is overwritten maliciously will most likely end up crashing, which we can handle.

# Timeline

Allocate 2-3 weeks for dev + test

notes:

- add general micro health telem section that can include things like
    - chip temp sense
    - partition hashes
    - ip
    - etc

# Sources

stm32h745 reference manual

stm32h745 datasheet

stm32h7 series cortex-m7 programming manual

IWDG manual