#ifndef ACU_MEMORY_H
#define ACU_MEMORY_H

/* Use on uninitialized static task stack arrays. FreeRTOS initializes the stack. */
#define ACU_TASK_STACK __attribute__((section(".task_stacks"), aligned(8)))

#endif
