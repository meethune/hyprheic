execute_process(
  COMMAND "${NM}" --dynamic --defined-only --format=posix "${PLUGIN}"
  RESULT_VARIABLE status
  OUTPUT_VARIABLE symbols
  ERROR_VARIABLE error)
if(NOT status STREQUAL "0")
  message(FATAL_ERROR "Could not inspect ${PLUGIN}: ${error}")
endif()

foreach(symbol IN ITEMS pluginAPIVersion pluginInit pluginExit)
  if(NOT symbols MATCHES "(^|\n)${symbol} T ")
    message(FATAL_ERROR "${PLUGIN} does not export ${symbol} as a function")
  endif()
endforeach()
