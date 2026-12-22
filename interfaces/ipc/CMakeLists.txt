add_library(acu_ipc STATIC
        ipc.c
        ipc_internal.h
        include/ipc.h
        ipc.ld
)

target_include_directories(acu_ipc
        PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(acu_ipc
        PRIVATE
        stm32cubemx
)

target_compile_features(acu_ipc
        PUBLIC
        c_std_11
)
