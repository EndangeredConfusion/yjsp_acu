IPC_SIZE = 61K;

ASSERT(IPC_SIZE <= LENGTH(SHARED_RAM), "IPC exceeds shared RAM")

SHARED_RAM_END = ORIGIN(SHARED_RAM) + LENGTH(SHARED_RAM);
IPC_BASE = SHARED_RAM_END - IPC_SIZE;

SECTIONS
{
    .ipc_shared IPC_BASE (NOLOAD) :
    {
        KEEP(*(.ipc_shared))
    } > SHARED_RAM
}

ASSERT(SIZEOF(.ipc_shared) == IPC_SIZE, "IPC storage size mismatch")