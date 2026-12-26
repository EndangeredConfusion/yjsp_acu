if(NOT DEFINED ACU_CORE)
    message(FATAL_ERROR
            "ACU_CORE must be set before adding applications/reference"
    )
endif()

if(ACU_CORE STREQUAL "CM4")

    set(ACU_REFERENCE_SOURCES
            cm4/application.c
    )

elseif(ACU_CORE STREQUAL "CM7")

    set(ACU_REFERENCE_SOURCES
            cm7/application.c
    )

else()

    message(FATAL_ERROR
            "Unsupported ACU_CORE: ${ACU_CORE}"
    )

endif()

add_library(app_reference STATIC
        ${ACU_REFERENCE_SOURCES}
)

target_include_directories(app_reference PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(app_reference
        PRIVATE
        acu_ipc_headers
        stm32cubemx
)

target_compile_features(app_reference
        PUBLIC
        c_std_11
)
