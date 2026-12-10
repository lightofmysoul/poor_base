option(POOR_BASE_TEST_SANITIZERS "Run tests with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
set(POOR_BASE_TEST_ARRAY_CHECK STATIC_CHECK CACHE STRING "POOR_ARRAY_CHECK for the tests that don't set their own")
set_property(CACHE POOR_BASE_TEST_ARRAY_CHECK PROPERTY STRINGS NO_CHECK STATIC_CHECK RUNTIME_CHECK)
if(NOT POOR_BASE_TEST_ARRAY_CHECK MATCHES "^(NO_CHECK|STATIC_CHECK|RUNTIME_CHECK)$")
    message(FATAL_ERROR "POOR_BASE_TEST_ARRAY_CHECK must be NO_CHECK, STATIC_CHECK or RUNTIME_CHECK")
endif()

if(POOR_BASE_TEST_SANITIZERS)
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

add_executable(poor_map_test poor_map_test.c )
target_link_libraries(poor_map_test poor_base)
target_compile_options(poor_map_test PRIVATE -Wall -Werror -UNDEBUG)

add_test(poor_map_test poor_map_test)

add_executable(poor_list_tests poor_list_tests.c)
target_link_libraries(poor_list_tests poor_base)
target_compile_options(poor_list_tests PRIVATE -Wall -Wextra -Wshadow -Werror -pedantic-errors -UNDEBUG)

foreach(test IN ITEMS
        list_init_test list_insert_test list_remove_test list_node_remove_test list_first_last_test
        list_foreach_test list_foreach_safe_test list_foreach_macro_name_test list_single_eval_test list_member_test list_overaligned_test
        list_declare_test list_shadow_test)
    add_test(NAME ${test} COMMAND poor_list_tests ${test})
endforeach()

add_executable(container_of_tests container_of_tests.c)
target_link_libraries(container_of_tests poor_base)
# Compilers track objects through container_of() only when optimizing
target_compile_options(container_of_tests PRIVATE -O2 -Wall -Wextra -Wshadow -Wcast-align -Wcast-qual -Werror -pedantic-errors -UNDEBUG)

foreach(test IN ITEMS container_of_test container_of_qualifiers_test container_of_single_eval_test container_of_object_size_test)
    add_test(NAME ${test} COMMAND container_of_tests ${test})
endforeach()

if(POOR_BASE_TEST_SANITIZERS)
    add_test(NAME container_of_ubsan_test COMMAND container_of_tests container_of_ubsan_test)
    set_tests_properties(container_of_ubsan_test PROPERTIES PASS_REGULAR_EXPRESSION "insufficient space for an object")
endif()

add_subdirectory(meta_link)
add_subdirectory(meta_number)
add_subdirectory(vector)
add_subdirectory(asan)
add_subdirectory(fan)
add_subdirectory(bitpool)

add_executable(printf_format printf_format.c )
target_link_libraries(printf_format poor_base)
target_compile_options(printf_format PRIVATE -Wall -Wextra -Werror -UNDEBUG)

add_executable(printf_format_struct printf_format.c )
target_link_libraries(printf_format_struct poor_base)
target_compile_definitions(printf_format_struct PRIVATE POOR_STDIO_CONSTEXPR_FORMAT=0)
target_compile_options(printf_format_struct PRIVATE -Wall -Werror -UNDEBUG)

foreach(test IN ITEMS
        printf_fmt_char printf_fmt_short printf_fmt_int printf_fmt_long_int printf_fmt_llong_int
        printf_fmt_str printf_fmt_nullptr printf_fmt_real printf_fmt_nested
        printf_fmt_hex_char printf_fmt_hex_short printf_fmt_hex_int printf_fmt_hex_long printf_fmt_hex_llong
        concat_single_eval_test concat_vla_test concat_vla_full_test concat_test
        fmt_p_test fmt_w_test fmt_wp_test fmt_zw_test fmt_zwp_test fmt_hex_fmt_test
        fprint_test)
    add_test(NAME ${test} COMMAND printf_format ${test})
    add_test(NAME ${test}_struct COMMAND printf_format_struct ${test})
endforeach()


add_executable(poor_array_tests poor_array_tests.c )
target_link_libraries(poor_array_tests poor_base)
target_compile_options(poor_array_tests PRIVATE -Wall -Werror -UNDEBUG)

add_executable(foreach_array_vla_tests foreach_array_vla_tests.c)
target_link_libraries(foreach_array_vla_tests poor_base)
target_compile_options(foreach_array_vla_tests PRIVATE -Wall -Werror -UNDEBUG)

add_executable(array_vla_function_tests array_vla_function_tests.c array_vla_function.c)
target_link_libraries(array_vla_function_tests poor_base)
target_compile_options(array_vla_function_tests PRIVATE -Wall -Werror -UNDEBUG)
# Keep the caller's values unavailable when compiling the function under test.
set_target_properties(array_vla_function_tests PROPERTIES INTERPROCEDURAL_OPTIMIZATION FALSE)

add_executable(poor_posix_tests poor_posix_tests.c)
target_link_libraries(poor_posix_tests poor_base)
target_compile_options(poor_posix_tests PRIVATE -Wall -Wextra -Werror -pedantic-errors -UNDEBUG)

foreach(test IN ITEMS
        read_write_array_test pread_pwrite_array_test send_recv_array_test sendto_recvfrom_array_test
        readv_writev_array_test readv_writev_arrays_test poll_array_test ppoll_array_test getcwd_array_test readlink_array_test
        gethostname_array_test getentropy_array_test getlogin_r_array_test ttyname_r_array_test confstr_array_test
        getgroups_array_test mmap_munmap_array_test mmap_msync_array_test mprotect_madvise_array_test
        mlock_munlock_array_test)
    add_test(NAME ${test} COMMAND poor_posix_tests ${test})
endforeach()

foreach(target IN ITEMS poor_array_tests foreach_array_vla_tests array_vla_function_tests poor_posix_tests)
    target_compile_definitions(${target} PRIVATE POOR_ARRAY_CHECK=${POOR_BASE_TEST_ARRAY_CHECK})
endforeach()

add_executable(arrview_runtime_check_tests arrview_runtime_check_tests.c)
target_link_libraries(arrview_runtime_check_tests poor_base)
target_compile_options(arrview_runtime_check_tests PRIVATE -Wall -Werror -UNDEBUG)

add_executable(array_insert_no_check_test array_insert_no_check_test.c)
target_link_libraries(array_insert_no_check_test poor_base)
target_compile_definitions(array_insert_no_check_test PRIVATE POOR_ARRAY_CHECK=NO_CHECK)
target_compile_options(array_insert_no_check_test PRIVATE -Wall -Werror -UNDEBUG)

add_executable(arrview_null_zero_length_test arrview_null_zero_length_test.c)
target_link_libraries(arrview_null_zero_length_test poor_base)
target_compile_definitions(arrview_null_zero_length_test PRIVATE POOR_ARRAY_CHECK=NO_CHECK)
target_compile_options(arrview_null_zero_length_test PRIVATE -Wall -Werror -UNDEBUG)

foreach(mode IN ITEMS NO_CHECK STATIC_CHECK RUNTIME_CHECK)
    string(TOLOWER "arr_errmsg_${mode}_test" target)
    add_executable(${target} arr_errmsg_default_test.c)
    target_link_libraries(${target} poor_base)
    target_compile_definitions(${target} PRIVATE POOR_ARRAY_CHECK=${mode})
    target_compile_options(${target} PRIVATE -Wall -Wextra -Werror -pedantic-errors -UNDEBUG)
    foreach(case IN ITEMS view format)
        add_test(NAME ${target}_${case}
            COMMAND ${CMAKE_COMMAND} -DPROGRAM=$<TARGET_FILE:${target}> -DCASE=${case}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/arr_errmsg_default_test.cmake)
    endforeach()
endforeach()

if(POOR_BASE_TEST_SANITIZERS)
    # Accept GCC/Clang runtime-zero array bounds while checking actual iteration
    # with ASan and all the remaining UBSan checks.
    target_compile_options(foreach_array_vla_tests PRIVATE -fno-sanitize=vla-bound)
    target_compile_options(array_vla_function_tests PRIVATE -fno-sanitize=vla-bound)
    # Rejected views reach zero or negative VLA bounds before arr_errmsg()
    target_compile_options(arrview_runtime_check_tests PRIVATE -fno-sanitize=vla-bound)
endif()

add_test(NAME auto_arr_test COMMAND poor_array_tests auto_arr_test)
add_test(NAME array_size COMMAND poor_array_tests array_size)
add_test(NAME arrays_size COMMAND poor_array_tests arrays_size)
add_test(NAME fill_array_test COMMAND poor_array_tests fill_array_test)
add_test(NAME memset_array_test COMMAND poor_array_tests memset_array_test)
add_test(NAME foreach_array_ref_test COMMAND poor_array_tests foreach_array_ref_test)
add_test(NAME foreach_array_index_test COMMAND poor_array_tests foreach_array_index_test)
add_test(NAME foreach_array_index_bw_test COMMAND poor_array_tests foreach_array_index_bw_test)
foreach(iterator IN ITEMS foreach_array_ref foreach_array_const_ref foreach_array_ref_bw foreach_array_const_ref_bw foreach_array_index foreach_array_index_bw)
    add_test(NAME ${iterator}_zero_length_test COMMAND poor_array_tests ${iterator}_zero_length_test)
    add_test(NAME ${iterator}_null_zero_length_test COMMAND poor_array_tests ${iterator}_null_zero_length_test)
    foreach(length IN ITEMS 0 1 3)
        add_test(NAME ${iterator}_vla_${length}_test COMMAND foreach_array_vla_tests ${iterator} ${length} 0)
    endforeach()
    add_test(NAME ${iterator}_null_zero_vla_test COMMAND foreach_array_vla_tests ${iterator} 0 1)
endforeach()
foreach(length IN ITEMS 0 1 3 17)
    add_test(NAME array_vla_function_${length}_test COMMAND array_vla_function_tests ${length} 0 11 3)
endforeach()
add_test(NAME array_vla_function_null_zero_test COMMAND array_vla_function_tests 0 1 -7 5)
add_test(NAME array_vla_function_negative_step_test COMMAND array_vla_function_tests 7 0 11 -2)
add_test(NAME array_vla_matrix_empty_test COMMAND array_vla_function_tests 0 3 0 11 3)
add_test(NAME array_vla_matrix_null_empty_test COMMAND array_vla_function_tests 0 3 1 -7 5)
add_test(NAME array_vla_matrix_single_test COMMAND array_vla_function_tests 1 1 0 11 3)
add_test(NAME array_vla_matrix_2x3_test COMMAND array_vla_function_tests 2 3 0 11 3)
add_test(NAME array_vla_matrix_3x2_test COMMAND array_vla_function_tests 3 2 0 -7 5)
add_test(NAME array_vla_matrix_negative_step_test COMMAND array_vla_function_tests 3 5 0 11 -2)
add_test(NAME array_vla_cube_empty_test COMMAND array_vla_function_tests 0 2 3 0 11 3)
add_test(NAME array_vla_cube_null_empty_test COMMAND array_vla_function_tests 0 2 3 1 -7 5)
add_test(NAME array_vla_cube_single_test COMMAND array_vla_function_tests 1 1 1 0 11 3)
add_test(NAME array_vla_cube_2x3x4_test COMMAND array_vla_function_tests 2 3 4 0 11 3)
add_test(NAME array_vla_cube_negative_step_test COMMAND array_vla_function_tests 3 2 1 0 11 -2)
add_test(NAME array_accessors COMMAND poor_array_tests array_accessors)
add_test(NAME copy_array_single COMMAND poor_array_tests copy_array_single)
add_test(NAME copy_array_multiple COMMAND poor_array_tests copy_array_multiple)
add_test(NAME same_type_arrays COMMAND poor_array_tests same_type_arrays)
add_test(NAME merged_array_test COMMAND poor_array_tests merged_array_test)
add_test(NAME arrview_simple COMMAND poor_array_tests arrview_simple)
add_test(NAME arrview_first_test COMMAND poor_array_tests arrview_first_test)
add_test(NAME arrview_last_test COMMAND poor_array_tests arrview_last_test)
add_test(NAME arrview_shrink_test COMMAND poor_array_tests arrview_shrink_test)
add_test(NAME array_dim_flat_test COMMAND poor_array_tests array_dim_flat_test)
add_test(NAME string_literal_test COMMAND poor_array_tests string_literal_test)
add_test(NAME array_ptr_test COMMAND poor_array_tests array_ptr_test)
add_test(NAME arrview_auto_test COMMAND poor_array_tests arrview_auto_test)
add_test(NAME array_insert_test COMMAND poor_array_tests array_insert_test)
add_test(NAME sprint_array_test COMMAND poor_array_tests sprint_array_test)
add_test(NAME fwrite_fread_array_test COMMAND poor_array_tests fwrite_fread_array_test)
add_test(NAME fgets_array_test COMMAND poor_array_tests fgets_array_test)
add_test(NAME vsnprintf_array_test COMMAND poor_array_tests vsnprintf_array_test)
add_test(NAME snprintf_array_test COMMAND poor_array_tests snprintf_array_test)
add_test(NAME setvbuf_array_test COMMAND poor_array_tests setvbuf_array_test)
add_test(NAME fmemopen_array_test COMMAND poor_array_tests fmemopen_array_test)
add_test(NAME print_array_test COMMAND poor_array_tests print_array_test)
set_tests_properties(print_array_test PROPERTIES PASS_REGULAR_EXPRESSION "^\\[\\]\n\\[\\]\n\\[\\]\n\\[7\\]\n\\[1,2,3\\]\n\\[0xab,0x01\\]\n\\[\\[1,2\\]\n,\\[3,4\\]\n\\]\n\\[\\[5,6\\]\n,\\[7,8\\]\n\\]\ndone\n$")
add_test(NAME array_bit_test COMMAND poor_array_tests array_bit_test)
add_test(NAME arrview_runtime_check_test COMMAND arrview_runtime_check_tests)
add_test(NAME array_insert_no_check_test COMMAND array_insert_no_check_test)
add_test(NAME arrview_null_zero_length_test COMMAND arrview_null_zero_length_test)

add_library(concat_malloc_array_compile_pedantic OBJECT EXCLUDE_FROM_ALL concat_malloc_array_compile_pedantic.c)
target_link_libraries(concat_malloc_array_compile_pedantic poor_base)
target_compile_options(concat_malloc_array_compile_pedantic PRIVATE -pedantic-errors)
add_test(NAME concat_malloc_array_compile_pedantic COMMAND ${CMAKE_COMMAND} --build . --target concat_malloc_array_compile_pedantic WORKING_DIRECTORY ${CMAKE_BINARY_DIR})

add_library(unsigned_index_compile_type_limits OBJECT EXCLUDE_FROM_ALL unsigned_index_compile_type_limits.c)
target_link_libraries(unsigned_index_compile_type_limits poor_base)
target_compile_options(unsigned_index_compile_type_limits PRIVATE -Wall -Wextra -Werror)
add_test(NAME unsigned_index_compile_type_limits COMMAND ${CMAKE_COMMAND} --build . --target unsigned_index_compile_type_limits WORKING_DIRECTORY ${CMAKE_BINARY_DIR})

add_library(signed_index_compile_sign_compare OBJECT EXCLUDE_FROM_ALL signed_index_compile_sign_compare.c)
target_link_libraries(signed_index_compile_sign_compare poor_base)
target_compile_options(signed_index_compile_sign_compare PRIVATE -Wall -Wextra -Werror)
add_test(NAME signed_index_compile_sign_compare COMMAND ${CMAKE_COMMAND} --build . --target signed_index_compile_sign_compare WORKING_DIRECTORY ${CMAKE_BINARY_DIR})

add_library(index_compile_sign_conversion OBJECT EXCLUDE_FROM_ALL index_compile_sign_conversion.c)
target_link_libraries(index_compile_sign_conversion poor_base)
target_compile_options(index_compile_sign_conversion PRIVATE -Wall -Wextra -Wsign-conversion -Werror)
add_test(NAME index_compile_sign_conversion COMMAND ${CMAKE_COMMAND} --build . --target index_compile_sign_conversion WORKING_DIRECTORY ${CMAKE_BINARY_DIR})

add_library(arrview_compile_file_scope OBJECT EXCLUDE_FROM_ALL arrview_compile_file_scope.c)
target_link_libraries(arrview_compile_file_scope poor_base)
target_compile_options(arrview_compile_file_scope PRIVATE -Wall -Wextra -Werror)
add_test(NAME arrview_compile_file_scope COMMAND ${CMAKE_COMMAND} --build . --target arrview_compile_file_scope WORKING_DIRECTORY ${CMAKE_BINARY_DIR})

add_library(array_check_compile_define OBJECT EXCLUDE_FROM_ALL array_check_compile_define.c)
target_link_libraries(array_check_compile_define poor_base)
target_compile_definitions(array_check_compile_define PRIVATE POOR_ARRAY_CHECK=RUNTIME_CHECK)
target_compile_options(array_check_compile_define PRIVATE -Werror)
add_test(NAME array_check_compile_define COMMAND ${CMAKE_COMMAND} --build . --target array_check_compile_define WORKING_DIRECTORY ${CMAKE_BINARY_DIR})

#These tests should fail
add_library(container_of_compile_wrong_type OBJECT EXCLUDE_FROM_ALL container_of_compile_wrong_type.c)
target_link_libraries(container_of_compile_wrong_type poor_base)
add_test(NAME container_of_compile_wrong_type COMMAND ${CMAKE_COMMAND} --build . --target container_of_compile_wrong_type WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
set_tests_properties(container_of_compile_wrong_type PROPERTIES WILL_FAIL TRUE)

add_library(container_of_compile_integer OBJECT EXCLUDE_FROM_ALL container_of_compile_integer.c)
target_link_libraries(container_of_compile_integer poor_base)
add_test(NAME container_of_compile_integer COMMAND ${CMAKE_COMMAND} --build . --target container_of_compile_integer WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
set_tests_properties(container_of_compile_integer PROPERTIES WILL_FAIL TRUE)

add_library(array_ptr_compile_three_args OBJECT EXCLUDE_FROM_ALL array_ptr_compile_three_args.c)
target_link_libraries(array_ptr_compile_three_args poor_base)
add_test(NAME array_ptr_compile_three_args COMMAND ${CMAKE_COMMAND} --build . --target array_ptr_compile_three_args WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
set_tests_properties(array_ptr_compile_three_args PROPERTIES WILL_FAIL TRUE)

add_library(array_ptr_compile_four_args OBJECT EXCLUDE_FROM_ALL array_ptr_compile_four_args.c)
target_link_libraries(array_ptr_compile_four_args poor_base)
add_test(NAME array_ptr_compile_four_args COMMAND ${CMAKE_COMMAND} --build . --target array_ptr_compile_four_args WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
set_tests_properties(array_ptr_compile_four_args PROPERTIES WILL_FAIL TRUE)

# These must fail with an error from the checks, not with any error
set(check_error "out_of_bounds[^ ]* is negative|out_of_bounds[^ ]* declared as an array with a negative size|array is too large")

foreach(name IN ITEMS arrview_compile_wrap_idx arrview_compile_mixed_idx arrview_compile_mixed_size arrview_compile_first_size
        arrview_shrink_compile_wrap_start arrview_shrink_compile_wrap_end)
    foreach(target IN ITEMS ${name} ${name}_runtime)
        add_library(${target} OBJECT EXCLUDE_FROM_ALL ${name}.c)
        target_link_libraries(${target} poor_base)
        add_test(NAME ${target} COMMAND ${CMAKE_COMMAND} --build . --target ${target} WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
        set_tests_properties(${target} PROPERTIES PASS_REGULAR_EXPRESSION "${check_error}")
    endforeach()
    target_compile_definitions(${name}_runtime PRIVATE RUNTIME_MODE)
endforeach()

foreach(case IN ITEMS "" 0 1 2 3 4 5 6)
    set(name array_check_compile_vla${case})
    foreach(target IN ITEMS ${name} ${name}_runtime)
        add_library(${target} OBJECT EXCLUDE_FROM_ALL array_check_compile_vla.c)
        target_link_libraries(${target} poor_base)
        add_test(NAME ${target} COMMAND ${CMAKE_COMMAND} --build . --target ${target} WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
        if(case STREQUAL "")
            target_compile_options(${target} PRIVATE -Wall -Wextra -Werror)
        else()
            target_compile_definitions(${target} PRIVATE VLA_CASE=${case})
            set_tests_properties(${target} PROPERTIES PASS_REGULAR_EXPRESSION "${check_error}")
        endif()
    endforeach()
    target_compile_definitions(${name}_runtime PRIVATE RUNTIME_MODE)
endforeach()

add_library(auto_arr_compile_ptr OBJECT EXCLUDE_FROM_ALL auto_arr_compile_ptr.c)
target_link_libraries(auto_arr_compile_ptr poor_base)
add_test(NAME auto_arr_compile_ptr COMMAND ${CMAKE_COMMAND} --build . --target auto_arr_compile_ptr WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
set_tests_properties(auto_arr_compile_ptr PROPERTIES WILL_FAIL TRUE)

add_library(auto_arr_compile_ptr2 OBJECT EXCLUDE_FROM_ALL auto_arr_compile_ptr2.c)
target_link_libraries(auto_arr_compile_ptr2 poor_base)
add_test(NAME auto_arr_compile_ptr2 COMMAND ${CMAKE_COMMAND} --build . --target auto_arr_compile_ptr2 WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
set_tests_properties(auto_arr_compile_ptr2 PROPERTIES WILL_FAIL TRUE)

add_library(string_literal_compile_nonchar OBJECT EXCLUDE_FROM_ALL string_literal_compile_nonchar.c)
target_link_libraries(string_literal_compile_nonchar poor_base)
add_test(NAME string_literal_compile_nonchar COMMAND ${CMAKE_COMMAND} --build . --target string_literal_compile_nonchar WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
set_tests_properties(string_literal_compile_nonchar PROPERTIES WILL_FAIL TRUE)

add_library(string_literal_compile_assign OBJECT EXCLUDE_FROM_ALL string_literal_compile_assign.c)
target_link_libraries(string_literal_compile_assign poor_base)
add_test(NAME string_literal_compile_assign COMMAND ${CMAKE_COMMAND} --build . --target string_literal_compile_assign WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
set_tests_properties(string_literal_compile_assign PROPERTIES WILL_FAIL TRUE)

add_library(string_literal_compile_write OBJECT EXCLUDE_FROM_ALL string_literal_compile_write.c)
target_link_libraries(string_literal_compile_write poor_base)
add_test(NAME string_literal_compile_write COMMAND ${CMAKE_COMMAND} --build . --target string_literal_compile_write WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
set_tests_properties(string_literal_compile_write PROPERTIES WILL_FAIL TRUE)

add_library(copy_array_compile_const_dst OBJECT EXCLUDE_FROM_ALL copy_array_compile_const_dst.c)
target_link_libraries(copy_array_compile_const_dst poor_base)
add_test(NAME copy_array_compile_const_dst COMMAND ${CMAKE_COMMAND} --build . --target copy_array_compile_const_dst WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
set_tests_properties(copy_array_compile_const_dst PROPERTIES WILL_FAIL TRUE)

add_library(copy_arrays_compile_const_dst OBJECT EXCLUDE_FROM_ALL copy_arrays_compile_const_dst.c)
target_link_libraries(copy_arrays_compile_const_dst poor_base)
add_test(NAME copy_arrays_compile_const_dst COMMAND ${CMAKE_COMMAND} --build . --target copy_arrays_compile_const_dst WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
set_tests_properties(copy_arrays_compile_const_dst PROPERTIES WILL_FAIL TRUE)

add_library(memset_array_compile_const_dst OBJECT EXCLUDE_FROM_ALL memset_array_compile_const_dst.c)
target_link_libraries(memset_array_compile_const_dst poor_base)
add_test(NAME memset_array_compile_const_dst COMMAND ${CMAKE_COMMAND} --build . --target memset_array_compile_const_dst WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
set_tests_properties(memset_array_compile_const_dst PROPERTIES WILL_FAIL TRUE)

add_library(array_remove_view_compile_const_dst OBJECT EXCLUDE_FROM_ALL array_remove_view_compile_const_dst.c)
target_link_libraries(array_remove_view_compile_const_dst poor_base)
add_test(NAME array_remove_view_compile_const_dst COMMAND ${CMAKE_COMMAND} --build . --target array_remove_view_compile_const_dst WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
set_tests_properties(array_remove_view_compile_const_dst PROPERTIES WILL_FAIL TRUE)

add_library(auto_arr_compile_scalar OBJECT EXCLUDE_FROM_ALL auto_arr_compile_scalar.c)
target_link_libraries(auto_arr_compile_scalar poor_base)
add_test(NAME auto_arr_compile_scalar COMMAND ${CMAKE_COMMAND} --build . --target auto_arr_compile_scalar WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
set_tests_properties(auto_arr_compile_scalar PROPERTIES WILL_FAIL TRUE)

add_library(auto_arr_compile_struct OBJECT EXCLUDE_FROM_ALL auto_arr_compile_struct.c)
target_link_libraries(auto_arr_compile_struct poor_base)
add_test(NAME auto_arr_compile_struct COMMAND ${CMAKE_COMMAND} --build . --target auto_arr_compile_struct WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
set_tests_properties(auto_arr_compile_struct PROPERTIES WILL_FAIL TRUE)

add_library(auto_arr_compile_void_ptr OBJECT EXCLUDE_FROM_ALL auto_arr_compile_void_ptr.c)
target_link_libraries(auto_arr_compile_void_ptr poor_base)
add_test(NAME auto_arr_compile_void_ptr COMMAND ${CMAKE_COMMAND} --build . --target auto_arr_compile_void_ptr WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
set_tests_properties(auto_arr_compile_void_ptr PROPERTIES WILL_FAIL TRUE)

add_library(auto_arr_compile_fn_ptr OBJECT EXCLUDE_FROM_ALL auto_arr_compile_fn_ptr.c)
target_link_libraries(auto_arr_compile_fn_ptr poor_base)
add_test(NAME auto_arr_compile_fn_ptr COMMAND ${CMAKE_COMMAND} --build . --target auto_arr_compile_fn_ptr WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
set_tests_properties(auto_arr_compile_fn_ptr PROPERTIES WILL_FAIL TRUE)

foreach(name IN ITEMS
        poor_list_define_compile_wrong_member poor_list_define_compile_const_member poor_list_append_compile_wrong_type
        poor_list_init_compile_const_list poor_list_append_compile_const_list poor_list_prepend_compile_const_entry
        poor_list_insert_before_compile_const_entry poor_list_insert_after_compile_const_list poor_list_remove_compile_const_entry
        poor_list_node_remove_compile_const_node poor_list_node_remove_compile_wrong_type
        poor_list_define_compile_conflicting_type poor_list_define_compile_conflicting_member poor_list_declare_compile_no_define)
    add_library(${name} OBJECT EXCLUDE_FROM_ALL ${name}.c)
    target_link_libraries(${name} poor_base)
    add_test(NAME ${name} COMMAND ${CMAKE_COMMAND} --build . --target ${name} WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
    set_tests_properties(${name} PROPERTIES WILL_FAIL TRUE)
endforeach()
