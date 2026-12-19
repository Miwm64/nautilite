find_package(cmocka REQUIRED)

add_executable(check_args component/check_args.c)
add_executable(test_process component/test_process.c)
target_link_libraries(test_process PRIVATE nautilite::core cmocka::cmocka)
add_dependencies(test_process check_args)

set(fixtures "${CMAKE_CURRENT_BINARY_DIR}/fixtures")
file(MAKE_DIRECTORY "${fixtures}")
file(WRITE "${fixtures}/non_executable" "#!/bin/sh\nexit 0\n")
file(CHMOD "${fixtures}/non_executable" PERMISSIONS OWNER_READ OWNER_WRITE)
file(WRITE "${fixtures}/invalid_format" "exit 0\n")
file(CHMOD "${fixtures}/invalid_format" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)

foreach(case IN ITEMS
        exit_zero exit_one exit_42 exit_126 exit_127 exit_255 sigterm sigkill
        missing non_executable directory invalid_format
        multiple_args spaced_arg empty_arg)
    add_test(NAME process.${case} COMMAND test_process ${case} $<TARGET_FILE:check_args>
             WORKING_DIRECTORY "${fixtures}")
    set_tests_properties(process.${case} PROPERTIES TIMEOUT 5)
endforeach()

set_tests_properties(process.exit_zero process.exit_one process.sigterm process.missing
                     PROPERTIES LABELS smoke)

add_executable(test_config component/test_config.c)
target_link_libraries(test_config PRIVATE nautilite_config cmocka::cmocka)
add_test(NAME config.load COMMAND test_config WORKING_DIRECTORY "${fixtures}")
set_tests_properties(config.load PROPERTIES TIMEOUT 5)

add_executable(test_setup component/test_setup.c)
target_link_libraries(test_setup PRIVATE nautilite::core)
target_link_options(test_setup PRIVATE -Wl,--wrap=create_process -Wl,--wrap=mount)
add_test(NAME process.setup_failure COMMAND test_setup)
set_tests_properties(process.setup_failure PROPERTIES TIMEOUT 5)

add_executable(test_cgroup component/test_cgroup.c)
target_include_directories(test_cgroup PRIVATE ../src/core)
target_link_libraries(test_cgroup PRIVATE nautilite::core cmocka::cmocka)
target_link_options(test_cgroup PRIVATE -Wl,--wrap=syscall)
add_test(NAME cgroup.limits COMMAND test_cgroup WORKING_DIRECTORY "${fixtures}")
set_tests_properties(cgroup.limits PROPERTIES TIMEOUT 5)

add_test(NAME filesystem.isolation COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/filesystem.sh"
         $<TARGET_FILE:nautilite>)
set_tests_properties(filesystem.isolation PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 15)

add_executable(check_security component/check_security.c)
foreach(case IN ITEMS ordinary namespace denied identity)
    add_test(NAME security.${case} COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/security.sh"
             $<TARGET_FILE:nautilite> $<TARGET_FILE:check_security> ${case})
    set_tests_properties(security.${case} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 10)
endforeach()

add_test(NAME environment.exec COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/environment.sh"
         $<TARGET_FILE:nautilite>)
set_tests_properties(environment.exec PROPERTIES TIMEOUT 5)
