# ACU Firmware Architecture

## 1. Goals

The ACU firmware repository should support:

- STM32H7 dual-core endpoint MCUs.
- Multiple physical boards and multiple endpoint applications.
- Normal STM32CubeMX configuration and ST-LINK build/debug workflows.
- A monorepo with reusable drivers, application logic, IPC definitions, and tooling.
- Strong separation between physical board/platform facts, reusable application behavior, contracts between independently built images, and concrete board × application build targets.
- Safe M7↔M4 IPC with one shared ABI and one shared-memory definition.
- Application-specific CubeMX changes without allowing critical board/platform settings to silently drift.
- Reproducible builds based on pinned STM32CubeH7/toolchain versions.
- High reliability, deterministic fault handling, and graceful recovery where possible.

The STM32H7 endpoint is one node in a larger Ethernet-connected system. Some critical endpoint functions are triplicated and externally voted by the flight computer, while other endpoints are not, so local uptime and fault containment still matter.

---

## 2. Repository Structure

```text
acu/
├── applications/                    # Reusable application behavior
│   ├── reference_app/
│   │   ├── application.c
│   │   ├── application.h
│   │   └── CMakeLists.txt
│   ├── valve/
│   ├── measurement/
│   └── ...
│
├── platform/                        # Hardware-coupled implementation
│   ├── boards/
│   │   ├── h755_nucleo/
│   │   │   ├── base.ioc            # Canonical starting IOC; not generated in place
│   │   │   ├── constraints.toml     # Protected board/platform invariants
│   │   │   ├── board.c
│   │   │   ├── board.h
│   │   │   └── memory_map.cmake
│   │   └── acu_rev_a/
│   │       └── ...
│   │
│   └── drivers/
│       ├── adc_ads1261/
│       │   ├── ads1261.c
│       │   ├── ads1261.h
│       │   ├── CMakeLists.txt
│       │   └── test/
│       ├── flash_w25q/
│       └── ...
│
├── interfaces/                      # Contracts between separately built images
│   ├── ipc/
│   │   ├── ipc_messages.h
│   │   ├── ipc_shared.h
│   │   ├── ipc_version.h
│   │   └── shared_memory.ld
│   └── image/
│       ├── image_header.h
│       └── image_version.h
│
├── targets/                         # Concrete board × application compositions
│   ├── h755_nucleo/
│   │   └── reference_app/
│   │       └── stm32/               # CubeMX project root / STM32 project leaf
│   │           ├── reference_app.ioc
│   │           ├── CMakeLists.txt
│   │           ├── CMakePresets.json
│   │           ├── mx-generated.cmake
│   │           ├── CM4/
│   │           ├── CM7/
│   │           ├── Common/
│   │           ├── Drivers/         # May exist during initial CubeMX bring-up
│   │           ├── gcc-arm-none-eabi.cmake
│   │           └── starm-clang.cmake
│   └── acu_rev_a/
│       ├── valve/
│       ├── measurement/
│       └── ...
│
├── common/                          # Small reusable hardware-independent utilities
│   ├── cli/
│   ├── ringbuf/
│   └── ...
│
├── third_party/
│   └── stm32cube_h7/                # Pinned/vendored CubeH7 package
│       ├── Drivers/
│       │   ├── CMSIS/
│       │   └── STM32H7xx_HAL_Driver/
│       └── Middlewares/
│           └── Third_Party/
│               ├── FreeRTOS/
│               └── LwIP/
│
├── cmake/                           # Shared build helpers/toolchains
├── tools/                           # IOC validation, flashing, image tools, project creation
├── docs/
├── CMakeLists.txt                   # Host tests / lint / repo-wide orchestration
└── CMakePresets.json
```

### Directory responsibilities

```text
applications/
    What should this endpoint do?

platform/boards/
    What is physically true about this PCB?

platform/drivers/
    How do we communicate with a particular device?

interfaces/
    What binary/shared-memory contract exists between images?

targets/
    How do we build application X on board Y?

third_party/
    Which exact external software versions are qualified?
```

---

## 3. CubeMX Project Boundary

CubeMX generates a complete STM32 project, not merely a board-support package.

A generated dual-core project naturally contains:

```text
CM4/
CM7/
Common/
Drivers/
CMakeLists.txt
CMakePresets.json
*.ioc
mx-generated.cmake
linker scripts
toolchain files
```

Do not try to split this generated structure across `platform/`, `applications/`, and `interfaces/`.

Instead, treat the whole generated STM32 project as a fenced-off leaf:

```text
targets/<board>/<application>/stm32/
```

CubeMX is allowed to operate conventionally inside that directory.

The rest of the monorepo remains outside CubeMX ownership.

### Ownership rule

```text
CubeMX project leaf:
    generated startup
    generated peripheral initialization
    generated STM32 CMake
    linker entry points
    IOC configuration
    STM32-specific glue

Monorepo:
    reusable drivers
    application logic
    IPC ABI
    image ABI
    tests
    validation
    flashing/signing tooling
```

Do not manually edit Cube-owned `mx-generated.cmake` files.

User-owned CMake files generated once by CubeMX may be extended to pull reusable monorepo targets into the STM32 build.

---

## 4. Target Composition

A target is the combination:

```text
board + application + build configuration
```

Examples:

```text
h755_nucleo + reference_app
acu_rev_a    + measurement
acu_rev_a    + valve
```

The concrete target contains its own complete IOC because CubeMX does not support hierarchical/inherited IOC files.

The board's `base.ioc` is a template/reference configuration, not a generated runtime project.

```text
platform/boards/h755_nucleo/base.ioc
                |
                | copy / CubeMX Save As / project-creation script
                v
targets/h755_nucleo/reference_app/stm32/reference_app.ioc
```

The target IOC may legitimately change application-owned resources while remaining subject to board/platform constraints.

---

## 5. Application Entry-Point Contract

The target owns the actual `main()` functions.

Do not place `main()` inside reusable applications. This avoids fighting CubeMX-generated `CM4/Core/Src/main.c` and `CM7/Core/Src/main.c`.

Every reusable M7 application should expose a stable application API:

```c
void application_init(void);
void application_run(void);
```

Optionally, later:

```c
void application_shutdown(void);
void application_health_check(...);
```

A target-specific M7 `main()` becomes a thin composition layer:

```c
int main(void)
{
    /* Cube/platform initialization */

    application_init();

    for (;;) {
        application_run();
    }
}
```

CMake chooses exactly one application library for the target:

```cmake
target_link_libraries(<m7-target> PRIVATE
    app_measurement
)
```

Another target can link:

```cmake
target_link_libraries(<m7-target> PRIVATE
    app_valve
)
```

without changing the target-side entry-point contract.

### M4 entry point

The M4 is expected to remain largely common across applications:

```text
boot/update handling
Ethernet
lwIP
UDP
postcard
IPC transport
network health
```

Its target-specific `main()` should therefore also remain thin.

Application-specific M4 behavior should only be introduced if a concrete requirement appears.

---

## 6. Board and Driver Separation

Drivers should be board-agnostic where practical.

```text
platform/drivers/adc_ads1261/
    knows the ADS1261 protocol

platform/boards/acu_rev_a/board.c
    knows which SPI, CS, DRDY, DMA, and GPIO resources are wired to it
```

Keep the distinction:

```text
driver      = device knowledge
board       = wiring/resource knowledge
application = behavior/policy
```

Applications should avoid directly depending on Cube-generated global HAL handles where possible.

Prefer board/platform APIs or explicit driver configuration objects.

This keeps applications portable across development boards, production boards, and future board revisions.

---

## 7. Dual-Core Responsibility Split

### M7

```text
SPI / isoSPI / I2C / UART / ADC / GPIO / timers
DMA coordination
DSP and matrix math
state estimation / control
physical actuator authority
```

### M4

```text
boot/update ownership
Ethernet
lwIP
UDP
postcard serialization/deserialization
network protocol validation/routing
telemetry transport
```

The M4 converts external serialized network traffic into typed internal messages.

The M7 should not need to know about UDP/IP/postcard.

The M4 should not need to know how physical sensors and actuators are implemented.

---

## 8. Boot Architecture

Production intent is M4-first boot.

Hardware option bytes should be configured so:

```text
M4 boots
M7 remains held/gated
```

The M4 owns:

```text
global RCC/system clocks
voltage scaling
bootloader/update logic
image validation
shared IPC initialization
Ethernet/network ownership
M7 release
```

After validating the M7 image and completing required platform initialization, M4 explicitly releases M7.

This avoids ambiguous startup ordering and ensures Ethernet ownership never transfers between cores.

CubeMX currently models "both CPUs booting at once" in its GUI. Treat boot option bytes and the actual core-release policy as repository/programming-tool ownership rather than CubeMX ownership.

Programming tools should set and verify the required boot option bytes.

---

## 9. M7↔M4 IPC

Use two single-producer/single-consumer queues:

```text
M4 -> M7 : commands / configuration
M7 -> M4 : telemetry / status / faults
```

Use typed fixed-width structures.

Avoid:

```text
pointers across cores
heap ownership crossing IPC
compiler-dependent bitfields
implicit object ownership
```

Example:

```c
typedef struct {
    uint32_t sequence;
    uint32_t type;
    command_payload_t payload;
} ipc_command_t;
```

Use compile-time ABI checks where useful:

```c
_Static_assert(sizeof(ipc_command_t) == EXPECTED_SIZE, "IPC ABI changed");
```

---

## 10. Shared Memory and Cache Coherency

Reserve one shared-memory region from a single linker fragment:

```ld
SHARED_IPC_ORIGIN = 0x38000000;
SHARED_IPC_LENGTH = 16K;
```

Both linker scripts include the same definition.

Do not duplicate shared addresses manually.

The M7 MPU maps the IPC region as non-cacheable/shareable so M4 writes cannot be hidden behind stale M7 D-cache lines.

Memory barriers handle ordering; they do not flush caches.

Typical producer publication:

```c
queue->entries[index] = message;
__DMB();
queue->head = next_head;
```

HSEM notification is a wake-up/doorbell mechanism.

The queue state remains authoritative so a lost notification does not imply lost data.

---

## 11. IPC Compatibility Handshake

Each core publishes its own identity into shared memory:

```c
typedef struct {
    uint32_t firmware_version;
    uint32_t ipc_abi_version;
    uint32_t layout_hash;
    uint32_t boot_generation;
    uint32_t ready;
} core_identity_t;
```

Firmware versions do not need to match.

The IPC ABI version and shared-memory layout expectations must match.

Startup sequence:

```text
1. Core publishes identity.
2. Memory barrier.
3. Core publishes ready.
4. Both cores validate the remote ABI/layout.
5. Endpoint enters operational state only after compatibility succeeds.
```

A build-time ELF check should also verify both binaries agree on shared-memory symbols.

---

## 12. Pinned STM32CubeH7 Dependency

Treat STM32CubeH7 as one qualified dependency unit.

Vendor the chosen package in:

```text
third_party/stm32cube_h7/
```

This pins together the versions of:

```text
CMSIS
STM32H7 HAL
FreeRTOS
lwIP
ST middleware/glue assumptions
```

Do not independently float lwIP, FreeRTOS, HAL, and CMSIS versions unless there is a deliberate reason.

Benefits:

- deterministic builds,
- no dependency on `~/STM32Cube/Repository`,
- package-level bug analysis,
- coordinated upgrades,
- easier CI/offline builds,
- easier qualification of a known stack.

Record at least:

```text
CubeMX version
STM32CubeH7 package version
GNU Arm toolchain version
CMake version
```

Dependency upgrades should happen explicitly and be retested as a unit.

During initial bring-up it is acceptable to use CubeMX's local generated `Drivers/` copy first. After the vanilla generated project builds and debugs correctly, move to the pinned repository package.

---

## 13. IOC Strategy and Constraints

CubeMX does not provide hierarchical IOC inheritance.

Each concrete target has a complete IOC.

The board owns:

```text
platform/boards/<board>/base.ioc
platform/boards/<board>/constraints.toml
```

A new target begins from `base.ioc`.

### Board/platform invariants

Examples:

```text
MCU/package
oscillator assumptions
Ethernet PHY/RMII pins
Ethernet ownership by M4
bootloader-reserved resources
shared-memory assumptions
critical clock relationships
selected reserved DMA/IRQ resources
```

### Application-owned IOC settings

Examples:

```text
optional peripherals
application timers
ADC channel sequences
available DMA allocations
SPI operating parameters
application IRQ priorities within allowed ranges
```

The target IOC is checked by:

```text
tools/check_ioc.py
```

against:

```text
constraints.toml
```

The CMake build and CI should fail on violations.

Errors should be specific:

```text
ERROR: ETH peripheral ownership changed
Expected: CM4
Found:    CM7
```

The intent is not to make the target IOC identical to the base IOC.

The intent is to allow application-specific hardware-resource allocation without violating platform invariants.

---

## 14. CMake Direction

The STM32 target project is the embedded CMake root.

Prefer:

```text
targets/<board>/<app>/stm32/CMakeLists.txt
        |
        +-- pulls applications/<app>
        +-- pulls platform/drivers/*
        +-- pulls platform/boards/<board>
        +-- pulls interfaces/ipc
```

Avoid initially making the repository root directly `add_subdirectory()` the CubeMX project.

The repository root CMake may still own:

```text
host unit tests
lint/static analysis
formatting
repo-wide CI helpers
```

Reusable components should have one authoritative `CMakeLists.txt` used by both host tests and embedded targets where practical.

---

## 15. IntelliSense / Code Navigation

CMake is the source of truth for compiler context.

Enable:

```cmake
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
```

or configure it in presets.

Flow:

```text
selected CMake preset
        |
        v
CMake configure
        |
        v
compile_commands.json
        |
        v
clangd
        |
        +-- completion
        +-- go-to-definition
        +-- find references
        +-- diagnostics
        +-- hover/type information
```

A shared driver receives full navigation support as long as it is part of the active CMake target through normal:

```cmake
target_sources(...)
target_include_directories(...)
target_compile_definitions(...)
```

The source file does not need to live inside the CubeMX directory.

Use separate presets/build directories for different board/application configurations.

Example:

```text
h755-reference-debug
acu-rev-a-measurement-debug
acu-rev-a-valve-debug
```

Switching presets changes the active compilation context.

Prefer keeping generic drivers configuration-neutral so clangd is not forced to choose between multiple radically different compilation commands for the same source file.

---

## 16. Reliability Principles

- Prefer static allocation in critical paths.
- Give every peripheral/shared object one clear owner.
- Keep IPC structures small and deterministic.
- Use sequence numbers, timestamps, validity flags, and boot generations.
- Detect queue overflow explicitly.
- Prefer explicit invalid/fault telemetry over plausible incorrect values.
- Use watchdogs to prove forward progress, not merely CPU execution.
- Keep networking failures isolated from physical-control logic.
- Treat reset and recovery paths as first-class functionality.
- Use MPU, ECC reporting, fault handlers, and startup validation.
- Distinguish recoverable network/IPC faults from faults requiring full-node reset.
- For actuators, validate commands again on the physical/control side before changing outputs.

---

# New Project / Target Flow

## A. Initial Repository Bring-Up

Use a known development board first, such as `NUCLEO-H755ZI-Q`.

### 1. Create the monorepo skeleton

Create:

```text
applications/
platform/
interfaces/
targets/
third_party/
cmake/
tools/
docs/
```

Do not try to manually reproduce the CubeMX-generated project layout.

### 2. Vendor the selected STM32CubeH7 release

Place the known-good package under:

```text
third_party/stm32cube_h7/
```

Record the selected CubeMX, CubeH7, compiler, and CMake versions.

### 3. Create a reference board IOC

In CubeMX:

```text
select H755/Nucleo board
configure dual-core ownership
configure clocks
configure Ethernet/lwIP
configure other board defaults
save canonical IOC
```

Keep the canonical copy at:

```text
platform/boards/h755_nucleo/base.ioc
```

Do not generate the base project in place.

### 4. Create the first target

Create:

```text
targets/h755_nucleo/reference_app/stm32/
```

Copy/Save-As the board `base.ioc` into that target.

Generate the complete CubeMX dual-core CMake project into that directory.

### 5. Build the generated project unchanged

Before monorepo integration:

```text
configure
build CM4 + CM7
flash
debug
```

This is the known-good reference state.

Do not change linker layout, middleware sourcing, IPC, or generated project structure until the vanilla project builds.

### 6. Move reusable behavior out gradually

Add:

```text
applications/reference_app/
```

with:

```c
void application_init(void);
void application_run(void);
```

Modify the target's user-owned CMake to link that application into the M7 image.

Keep target `main.c` as a thin composition layer.

### 7. Add one reusable driver

Add a simple driver under:

```text
platform/drivers/
```

Link it into the target through CMake.

Confirm build, navigation, flash, and debug still work.

### 8. Add shared IPC

Introduce:

```text
interfaces/ipc/
```

then:

```text
shared linker fragment
non-cacheable M7 MPU region
two SPSC queues
HSEM notification
ABI/version handshake
```

### 9. Move to pinned CubeH7 sources

After the generated project is known-good, switch HAL/CMSIS/lwIP/FreeRTOS source references to:

```text
third_party/stm32cube_h7/
```

Do this as a separate integration step.

### 10. Add validation/tooling

Add:

```text
IOC checker
ELF/shared-memory checker
option-byte verification
flash scripts
project-creation script
CI
```

---

## B. Creating a New Application on an Existing Board

Example: add `measurement` to `acu_rev_a`.

### 1. Create application source

```text
applications/measurement/
├── application.c
├── application.h
└── CMakeLists.txt
```

Implement:

```c
void application_init(void);
void application_run(void);
```

### 2. Create a concrete target

Create:

```text
targets/acu_rev_a/measurement/stm32/
```

### 3. Start from the board reference IOC

Copy or CubeMX Save As:

```text
platform/boards/acu_rev_a/base.ioc
        ->
targets/acu_rev_a/measurement/stm32/measurement.ioc
```

### 4. Edit application-specific resources in CubeMX

The developer may change:

```text
SPI/DMA allocation
ADC sequences
application timers
optional GPIO
application IRQs
```

They must not violate board/platform constraints.

### 5. Generate CubeMX code

CubeMX generates only inside:

```text
targets/acu_rev_a/measurement/stm32/
```

### 6. Link the application

The target CMake links:

```text
applications/measurement
platform/boards/acu_rev_a
required drivers
interfaces/ipc
```

into the appropriate core image.

### 7. Build

The build runs:

```text
IOC validation
CMake configure
CM4/CM7 compile
ABI/linker checks
image generation
```

### 8. Flash/debug normally

The target STM32 project remains conventional enough for STM32 tooling/ST-LINK integration.

---

## C. Adding a New Board

Example: `acu_rev_b`.

### 1. Add board package

```text
platform/boards/acu_rev_b/
├── base.ioc
├── constraints.toml
├── board.c
├── board.h
└── memory_map.cmake
```

### 2. Implement board bindings

Map generic drivers and platform APIs to the new PCB wiring/resources.

### 3. Create target(s)

For each required application:

```text
targets/acu_rev_b/<application>/stm32/
```

Create the target IOC from the new board's `base.ioc`.

### 4. Reuse existing applications unchanged where possible

A good architecture should allow:

```text
applications/measurement
```

to link against both:

```text
acu_rev_a
acu_rev_b
```

with board-specific differences contained in the platform layer.

---

## D. Developer Day-to-Day Flow

### Code-only change

```text
clone repo
select/open target project
select CMake preset
edit application/driver/common code
Build
Debug/Flash
```

CubeMX is not needed.

### Hardware-resource change

```text
open target .ioc
edit CubeMX configuration
Generate Code
Build
IOC validator runs automatically
Debug/Flash
```

### New target

Prefer a helper tool eventually:

```bash
./tools/new_target.py     --board acu_rev_a     --application measurement
```

The tool can:

```text
create target directory
copy board base.ioc
create/preset CMake shell
record board/application selection
optionally invoke CubeMX generation
```

---

## 17. General Rule

Use CubeMX for:

```text
pinmux
clock tree
DMA/DMAMUX
NVIC
peripheral/core ownership
peripheral initialization
middleware configuration/glue
```

Use the monorepo architecture for:

```text
applications
drivers
board abstraction
IPC/image ABI
shared linker contracts
dependency pinning
tests
validation
flashing/signing
target composition
```

The goal is not to make CubeMX understand the monorepo.

The goal is to give CubeMX a conventional project leaf where it can operate normally while the repository owns the larger software architecture.
