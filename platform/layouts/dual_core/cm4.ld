INCLUDE memory_map.ld
INCLUDE flash_layout.ld
INCLUDE ram_layout.ld

REGION_ALIAS("APP_HEADER", CM4_IMAGE_HEADER_FLASH)
REGION_ALIAS("APP_FLASH", CM4_IMAGE_FLASH)
REGION_ALIAS("APP_RAM", CM4_RAM)
REGION_ALIAS("APP_STACK", CM4_STACK)
REGION_ALIAS("APP_TASK_RAM", CM4_TASK_RAM)
REGION_ALIAS("APP_RTOS_HEAP", CM4_RTOS_RAM)

__lwip_heap_start = ORIGIN(LWIP_HEAP);

SECTIONS
{
    .eth_rx_desc (NOLOAD) : ALIGN(32) { KEEP(*(.RxDescripSection)) } > ETH_RX_DESC
    .eth_tx_desc (NOLOAD) : ALIGN(32) { KEEP(*(.TxDescripSection)) } > ETH_TX_DESC
    .eth_rx_pool (NOLOAD) : ALIGN(32) { KEEP(*(.Rx_PoolSection)) } > ETH_RX_POOL
}

INCLUDE sections.ld
INCLUDE ipc.ld
