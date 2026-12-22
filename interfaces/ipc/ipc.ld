IPC_SIZE = 61K;
ASSERT(IPC_SIZE <= LENGTH(SHARED_RAM), "IPC exceeds shared RAM")

/* Pull the IPC object from the archive even before application tasks use it. */
EXTERN(ipc_send ipc_receive)

SECTIONS
{
    .ipc_shared ORIGIN(SHARED_RAM) + LENGTH(SHARED_RAM) - IPC_SIZE (NOLOAD) :
    {
        __ipc_start = .;
        KEEP(*(.ipc_shared))
        __ipc_end = .;
    } > SHARED_RAM
}

ASSERT(__ipc_start % 32 == 0, "IPC alignment mismatch")
ASSERT(SIZEOF(.ipc_shared) == IPC_SIZE, "IPC storage does not match reserved size")
