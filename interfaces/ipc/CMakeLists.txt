add_library(acu_ipc_headers INTERFACE)
target_include_directories(acu_ipc_headers INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_compile_features(acu_ipc_headers INTERFACE c_std_11)

add_library(acu_ipc OBJECT
        ipc.c
        ipc_internal.h
        include/ipc.h
        ipc.ld
)

target_link_libraries(acu_ipc
        PUBLIC
        acu_ipc_headers
        PRIVATE
        stm32cubemx
)
