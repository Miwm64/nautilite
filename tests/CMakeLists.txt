find_package(cmocka REQUIRED)

add_executable(test_process component/test_process.c)
target_link_libraries(test_process PRIVATE nautilite::core cmocka::cmocka)

foreach(case IN ITEMS exit_zero exit_one exit_42 exit_255 sigterm sigkill)
    add_test(NAME process.${case} COMMAND test_process ${case})
    set_tests_properties(process.${case} PROPERTIES TIMEOUT 5)
endforeach()

set_tests_properties(process.exit_zero process.exit_one process.sigterm PROPERTIES LABELS smoke)
