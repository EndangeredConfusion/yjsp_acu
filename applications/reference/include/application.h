#ifndef REFERENCE_APPLICATION_H
#define REFERENCE_APPLICATION_H

/* Called once after osKernelInitialize(). Create RTOS objects and tasks,
 * then return so main can start the scheduler. CM4 initializes lwIP later. */
void application_init(void);

#endif /* REFERENCE_APPLICATION_H */
