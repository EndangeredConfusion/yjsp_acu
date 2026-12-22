//
// Created by Kaeshev Alapati on 12/22/26.
//

#ifndef REFERENCE_IPC_H
#define REFERENCE_IPC_H

#include <stdint.h>

#define IPC_MAX_PAYLOAD 252U

typedef enum {
    GOOD,
    FULL_QUEUE,
    EMPTY_QUEUE,
    OVERSIZED_DATA,
    IPC_INVALID_ARGUMENT,
    IPC_CORRUPT_QUEUE,
} ipc_result_t;

/* Boot owner only. Both queues must be idle, with the peer held at startup. */
void ipc_reset(void);

/* Nonblocking SPSC. Each core must serialize its senders and its receivers.
 * A zero-length send succeeds without publishing a message. */
ipc_result_t ipc_send(const void *data, uint32_t data_length);

/* OVERSIZED_DATA leaves the message queued and reports its required length. */
ipc_result_t ipc_receive(void *buffer, uint32_t buffer_capacity, uint32_t *data_length);

#endif /* REFERENCE_IPC_H */
