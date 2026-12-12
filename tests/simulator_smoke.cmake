execute_process(
    COMMAND "${SIMULATOR}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(NOT result STREQUAL "0")
    message(FATAL_ERROR "Simulator exit result: ${result}\n${error}")
endif()
if(NOT output STREQUAL "Basalt OS ${EXPECTED_VERSION}\n")
    message(FATAL_ERROR "Unexpected simulator output: [${output}]")
endif()
