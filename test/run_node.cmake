# node SCRIPT の標準出力を OUT へ書く（ctest の前処理）
execute_process(COMMAND ${NODE} ${SCRIPT} OUTPUT_FILE ${OUT} RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "node failed: ${SCRIPT}")
endif()
