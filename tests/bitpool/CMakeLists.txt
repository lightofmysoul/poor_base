add_executable(poor_bitpool_tests poor_bitpool_tests.c)
target_link_libraries(poor_bitpool_tests poor_base)
target_compile_options(poor_bitpool_tests PRIVATE -Wall -Wextra -Wshadow -Wconversion -Wsign-conversion -Wundef -Werror -pedantic-errors -UNDEBUG)

foreach(test IN ITEMS bitpool_level_test bitpool_zeroed_test bitpool_small_test bitpool_word_test bitpool_wide_test
        bitpool_full_test bitpool_deep_test bitpool_edge_test bitpool_max_test bitpool_random_small_test
        bitpool_random_wide_test bitpool_random_deep_test bitpool_index_test bitpool_const_test bitpool_copy_test
        bitpool_place_test bitpool_expression_test bitpool_single_eval_test bitpool_shadow_test)
    add_test(NAME ${test} COMMAND poor_bitpool_tests ${test})
endforeach()

function(bitpool_compile_test case regex)
    add_library(poor_bitpool_compile_${case} OBJECT EXCLUDE_FROM_ALL poor_bitpool_compile_${case}.c)
    target_link_libraries(poor_bitpool_compile_${case} poor_base)
    add_test(NAME poor_bitpool_compile_${case} COMMAND ${CMAKE_COMMAND} --build . --target poor_bitpool_compile_${case} WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
    set_tests_properties(poor_bitpool_compile_${case} PROPERTIES PASS_REGULAR_EXPRESSION "${regex}")
endfunction()

bitpool_compile_test(count_zero "bitpool count \\(0\\) must be an integer constant from 1 to POOR_BITPOOL_MAX_BITS")
bitpool_compile_test(count_negative "bitpool count \\(-1\\) must be an integer constant from 1 to POOR_BITPOOL_MAX_BITS")
bitpool_compile_test(count_too_big "bitpool count \\(POOR_BITPOOL_MAX_BITS \\+ 1\\) must be an integer constant from 1 to POOR_BITPOOL_MAX_BITS")
bitpool_compile_test(count_not_constant "bitpool count \\(jobs\\) must be an integer constant from 1 to POOR_BITPOOL_MAX_BITS")
bitpool_compile_test(count_float "bitpool count \\(4\\.0\\) must be an integer constant from 1 to POOR_BITPOOL_MAX_BITS")
