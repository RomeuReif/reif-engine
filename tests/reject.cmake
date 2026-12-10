execute_process(
    COMMAND "${ENGINE}" validate "${SCENE}"
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
)
if(NOT status EQUAL 2 OR NOT output MATCHES "duplicate ID")
    message(FATAL_ERROR "Expected validation to reject a duplicate entity. Result: ${status}; ${output}")
endif()
