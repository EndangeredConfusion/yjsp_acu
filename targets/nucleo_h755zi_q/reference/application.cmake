# Both core projects use the same application. ACU_CORE selects its implementation.
set(ACU_APPLICATION reference)

add_subdirectory(
    "${ACU_ROOT}/applications/${ACU_APPLICATION}"
    "${CMAKE_BINARY_DIR}/acu/${ACU_APPLICATION}"
)

# The application target exports the include directory containing application.h.
target_link_libraries(app_${ACU_APPLICATION} PRIVATE acu_layout)
target_link_libraries(${CMAKE_PROJECT_NAME} app_${ACU_APPLICATION})
