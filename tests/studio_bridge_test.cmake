# Run the actual desktop bridge over files (no sockets, host credentials or device).
if(NOT DEFINED BRIDGE OR NOT DEFINED WORK)
    message(FATAL_ERROR "Bridge test requires executable and test output folder")
endif()
# One down-navigation request and an enter request.
string(ASCII 131 13 requests)
file(WRITE "${WORK}/studio-requests.bin" "${requests}")
execute_process(COMMAND "${BRIDGE}" INPUT_FILE "${WORK}/studio-requests.bin"
    OUTPUT_FILE "${WORK}/studio-frames.bin" RESULT_VARIABLE status TIMEOUT 10)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "Bridge exited: ${status}")
endif()
file(SIZE "${WORK}/studio-frames.bin" count)
if(NOT count EQUAL 194424)
    message(FATAL_ERROR "Expected exactly three full 240x135 RGB565 frames, got ${count}")
endif()
# BSF1 f0 00 87 00; the next frame must reflect the change of selection.
file(READ "${WORK}/studio-frames.bin" frames HEX)
string(SUBSTRING "${frames}" 0 16 first_header)
string(SUBSTRING "${frames}" 129616 16 next_header)
string(SUBSTRING "${frames}" 259232 16 last_header)
if(NOT first_header STREQUAL "42534631f0008700" OR
   NOT next_header STREQUAL first_header OR NOT last_header STREQUAL first_header)
    message(FATAL_ERROR "Unexpected protocol header")
endif()
string(SUBSTRING "${frames}" 16 129600 first)
string(SUBSTRING "${frames}" 129632 129600 second)
if(first STREQUAL second)
    message(FATAL_ERROR "Navigation did not change rendered pixels")
endif()
# A reserved byte must not be interpreted as a shell instruction.
string(ASCII 2 invalid)
file(WRITE "${WORK}/studio-requests.bin" "${invalid}")
execute_process(COMMAND "${BRIDGE}" INPUT_FILE "${WORK}/studio-requests.bin"
    OUTPUT_FILE "${WORK}/studio-frames.bin" RESULT_VARIABLE status TIMEOUT 10)
file(SIZE "${WORK}/studio-frames.bin" count)
if(NOT status EQUAL 2 OR NOT count EQUAL 64808)
    message(FATAL_ERROR "Reserved input was not rejected cleanly")
endif()
