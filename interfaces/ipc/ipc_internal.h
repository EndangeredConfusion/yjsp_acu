#ifndef IPC_INTERNAL_H
#define IPC_INTERNAL_H

#include "ipc.h"
#include <stddef.h>
#include <stdatomic.h>


// based on the memory map
enum {
    IPC_METADATA_BYTES = 1024,
    IPC_INBOUND_BYTES = 20 * 1024,
    IPC_OUTBOUND_BYTES = 40 * 1024
};

typedef struct {
    uint32_t size;
    uint8_t data[IPC_MAX_PAYLOAD];
} ipc_slot_t;

typedef struct {
    _Atomic uint32_t head;
    _Atomic uint32_t tail;
} ipc_indices_t;

/* Network perspective net -> M4 -> M7 is inbound. M7 -> M4 -> net is outbound */
typedef struct {
    ipc_indices_t inbound;
    ipc_indices_t outbound;
    uint8_t reserved[IPC_METADATA_BYTES - 2 * sizeof(ipc_indices_t)];
    ipc_slot_t inbound_slots[IPC_INBOUND_BYTES / sizeof(ipc_slot_t)];
    ipc_slot_t outbound_slots[IPC_OUTBOUND_BYTES / sizeof(ipc_slot_t)];
} ipc_shared_t;

// static checks as the .ld script and the headers ought to be aligned on queue size
_Static_assert(sizeof(ipc_slot_t) == 256, "IPC slot ABI changed");
_Static_assert(sizeof(ipc_indices_t) == 8, "IPC index ABI changed");
_Static_assert(__atomic_always_lock_free(sizeof(uint32_t), 0), "IPC requires lock-free indices");
_Static_assert(offsetof(ipc_shared_t, inbound_slots) == IPC_METADATA_BYTES, "Inbound offset");
_Static_assert(offsetof(ipc_shared_t, outbound_slots) == IPC_METADATA_BYTES + IPC_INBOUND_BYTES,
               "Outbound offset");
_Static_assert(sizeof(ipc_shared_t) == IPC_METADATA_BYTES + IPC_INBOUND_BYTES + IPC_OUTBOUND_BYTES,
               "IPC size mismatch");

#endif /* IPC_INTERNAL_H */
