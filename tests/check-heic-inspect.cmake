if(MODE STREQUAL "write-failure" OR MODE STREQUAL "broken-pipe")
  if(MODE STREQUAL "broken-pipe")
    execute_process(COMMAND "${BROKEN_PIPE_RUNNER}"
      RESULT_VARIABLE status OUTPUT_QUIET ERROR_VARIABLE error TIMEOUT 10)
  else()
    execute_process(COMMAND "${INSPECTOR}" "${INPUT}"
      RESULT_VARIABLE status OUTPUT_FILE /dev/full ERROR_VARIABLE error TIMEOUT 10)
  endif()
  if(NOT status STREQUAL "1" OR NOT error MATCHES "Write HEIC summary:")
    message(FATAL_ERROR "Expected a stdout write failure, got ${status}: ${error}")
  endif()
  return()
endif()

execute_process(COMMAND "${INSPECTOR}" "${INPUT}"
  RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE error TIMEOUT 10)

if(MODE STREQUAL "summary")
  if(NOT status STREQUAL "0" OR NOT error STREQUAL "")
    message(FATAL_ERROR "Expected a successful summary, got ${status}: ${error}")
  endif()
  foreach(pattern IN ITEMS
      "Primary item: 1" "Top-level images: 2" "Dimensions: 65 x 64" "Pixel format: RGBA8"
      "Row stride: [0-9]+ bytes" "Source bit depth: 8" "Source alpha: no" "ICC profile: 588 bytes"
      "[ ]2: mime [(]application/rdf[+]xml[)] - 37 bytes")
    if(NOT output MATCHES "${pattern}")
      message(FATAL_ERROR "Missing '${pattern}' in summary:\n${output}")
    endif()
  endforeach()
  if(output MATCHES "x:xmpmeta")
    message(FATAL_ERROR "The summary printed a raw metadata payload")
  endif()
elseif(MODE STREQUAL "non-heic")
  if(NOT status STREQUAL "1" OR NOT output STREQUAL "" OR NOT error MATCHES "Read HEIC: primary image is not HEVC-coded")
    message(FATAL_ERROR "Expected AVIF to be rejected as non-HEIC without a summary, got ${status}: ${output}${error}")
  endif()
elseif(NOT status STREQUAL "1" OR NOT output STREQUAL "" OR NOT error MATCHES "Read HEIC:")
  message(FATAL_ERROR "Expected a read failure without a summary, got ${status}: ${output}${error}")
endif()
