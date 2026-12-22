#include "ipc_internal.h"
#include <stdatomic.h>
#include <string.h>

static ipc_shared_t ipc_shared __attribute__((section(".ipc_shared"), aligned(32), used));

/* These pointers are private to each image. Only the indices and slots are shared. */
typedef struct {
    ipc_indices_t *indices;
    ipc_slot_t *slots;
    uint32_t capacity;
} ipc_queue_t;

static const ipc_queue_t inbound = {
    .indices = &ipc_shared.inbound,
    .slots = ipc_shared.inbound_slots,
    .capacity = sizeof(ipc_shared.inbound_slots) / sizeof(ipc_slot_t)
};

static const ipc_queue_t outbound = {
    .indices = &ipc_shared.outbound,
    .slots = ipc_shared.outbound_slots,
    .capacity = sizeof(ipc_shared.outbound_slots) / sizeof(ipc_slot_t)
};

#if defined(CORE_CM4) == defined(CORE_CM7)
#error "Select exactly one IPC core"
#elif defined(CORE_CM4)
#define TX_QUEUE inbound
#define RX_QUEUE outbound
#else
#define TX_QUEUE outbound
#define RX_QUEUE inbound
#endif

void ipc_reset(void) {
    atomic_store_explicit(&ipc_shared.inbound.head, 0, memory_order_relaxed);
    atomic_store_explicit(&ipc_shared.inbound.tail, 0, memory_order_relaxed);
    atomic_store_explicit(&ipc_shared.outbound.head, 0, memory_order_relaxed);
    atomic_store_explicit(&ipc_shared.outbound.tail, 0, memory_order_relaxed);
    atomic_thread_fence(memory_order_seq_cst);
}

ipc_result_t ipc_send(const void *data, uint32_t data_length) {
    if (data_length == 0) {
        return GOOD;
    }
    if (data == NULL) {
        return IPC_INVALID_ARGUMENT;
    }
    if (data_length > IPC_MAX_PAYLOAD) {
        return OVERSIZED_DATA;
    }

    const ipc_queue_t *queue = &TX_QUEUE;
    uint32_t head = atomic_load_explicit(&queue->indices->head, memory_order_relaxed);
    uint32_t tail = atomic_load_explicit(&queue->indices->tail, memory_order_acquire);
    if (head >= queue->capacity || tail >= queue->capacity) {
        return IPC_CORRUPT_QUEUE;
    }
    uint32_t next = (head + 1) % queue->capacity;
    if (next == tail) {
        return FULL_QUEUE;
    }

    ipc_slot_t *slot = &queue->slots[head];
    memcpy(slot->data, data, data_length);
    slot->size = data_length;
    atomic_store_explicit(&queue->indices->head, next, memory_order_release);
    return GOOD;
}

ipc_result_t ipc_receive(void *buffer, uint32_t buffer_capacity, uint32_t *data_length) {
    if (buffer == NULL || data_length == NULL) {
        return IPC_INVALID_ARGUMENT;
    }
    *data_length = 0;

    const ipc_queue_t *queue = &RX_QUEUE;
    uint32_t tail = atomic_load_explicit(&queue->indices->tail, memory_order_relaxed);
    uint32_t head = atomic_load_explicit(&queue->indices->head, memory_order_acquire);
    if (head >= queue->capacity || tail >= queue->capacity) {
        return IPC_CORRUPT_QUEUE;
    }
    if (head == tail) {
        return EMPTY_QUEUE;
    }

    const ipc_slot_t *slot = &queue->slots[tail];
    uint32_t size = slot->size;
    if (size == 0 || size > IPC_MAX_PAYLOAD) {
        return IPC_CORRUPT_QUEUE;
    }
    *data_length = size;
    if (size > buffer_capacity) {
        return OVERSIZED_DATA;
    }

    memcpy(buffer, slot->data, size);
    atomic_store_explicit(&queue->indices->tail, (tail + 1) % queue->capacity, memory_order_release);
    return GOOD;
}
