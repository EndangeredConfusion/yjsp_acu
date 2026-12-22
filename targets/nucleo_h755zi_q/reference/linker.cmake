set(board_dir "${ACU_ROOT}/platform/boards/nucleo_h755zi_q")
set(layout_dir "${ACU_ROOT}/platform/layouts/dual_core")
set(ipc_dir "${ACU_ROOT}/interfaces/ipc")

add_library(acu_layout INTERFACE)
target_include_directories(acu_layout INTERFACE "${layout_dir}/include")

target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${board_dir}"
    "${layout_dir}"
    "${ipc_dir}"
)

string(TOLOWER "${ACU_CORE}" core_script)
set_property(TARGET ${CMAKE_PROJECT_NAME} APPEND PROPERTY LINK_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/${STM32_LINKER_SCRIPT}"
    "${layout_dir}/${core_script}.ld"
    "${layout_dir}/sections.ld"
    "${board_dir}/memory_map.ld"
    "${layout_dir}/flash_layout.ld"
    "${layout_dir}/ram_layout.ld"
    "${ipc_dir}/ipc.ld"
)
