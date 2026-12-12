add_executable(basalt_core_test system_identity_test.cpp)
target_link_libraries(basalt_core_test PRIVATE basalt_core)
add_test(NAME core.system_identity COMMAND basalt_core_test "${PROJECT_VERSION}")

add_test(
    NAME simulator.smoke
    COMMAND "${CMAKE_COMMAND}"
        "-DSIMULATOR=$<TARGET_FILE:basalt_simulator>"
        "-DEXPECTED_VERSION=${PROJECT_VERSION}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/simulator_smoke.cmake"
)
