find_package(Threads REQUIRED)

add_executable(poor_tribuf_tests poor_tribuf_tests.c)
target_link_libraries(poor_tribuf_tests poor_base Threads::Threads)
target_compile_definitions(poor_tribuf_tests PRIVATE POOR_ARRAY_CHECK=${POOR_BASE_TEST_ARRAY_CHECK})
target_compile_options(poor_tribuf_tests PRIVATE -Wall -Wextra -Wshadow -Wconversion -Wsign-conversion -Wundef -Werror -pedantic-errors -UNDEBUG)

foreach(test IN ITEMS tribuf_init_test tribuf_example_test tribuf_histories_test tribuf_slots_test tribuf_payload_test
        tribuf_array_payload_test tribuf_layout_test tribuf_place_test tribuf_expression_test tribuf_single_eval_test
        tribuf_shadow_test tribuf_held_test tribuf_resource_test tribuf_threads_test tribuf_threads_every_test)
    add_test(NAME ${test} COMMAND poor_tribuf_tests ${test})
endforeach()

function(tribuf_compile_test case regex)
    add_library(poor_tribuf_compile_${case} OBJECT EXCLUDE_FROM_ALL poor_tribuf_compile_${case}.c)
    target_link_libraries(poor_tribuf_compile_${case} poor_base)
    add_test(NAME poor_tribuf_compile_${case} COMMAND ${CMAKE_COMMAND} --build . --target poor_tribuf_compile_${case} WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
    set_tests_properties(poor_tribuf_compile_${case} PROPERTIES PASS_REGULAR_EXPRESSION "${regex}")
endfunction()

tribuf_compile_test(writable_wrong_type "incompatible[- ]pointer[- ]type")
