add_executable(prefixplorer_tests
	test_app_layout.cpp
	test_main.cpp
	test_dialog.cpp
	test_command_prompt.cpp
	test_directory_model.cpp
	test_file_drop_controller.cpp
	test_file_operations.cpp
	test_input_map.cpp
	test_panel.cpp
	test_path_util.cpp
	test_platform.cpp
	test_process_job.cpp
	test_renderer_clip.cpp
	test_settings.cpp
	test_session_controller.cpp
	test_session_state.cpp
	test_single_line_input.cpp
	test_tab_drag_controller.cpp
	test_text_editor.cpp
	test_text_encoding.cpp
	test_touch_input.cpp
	test_utf8.cpp
)

target_link_libraries(prefixplorer_tests PRIVATE prefixplorer_core)

target_compile_definitions(prefixplorer_tests PRIVATE DOCTEST_CONFIG_USE_STD_HEADERS)

target_include_directories(prefixplorer_tests PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}
	${CMAKE_SOURCE_DIR}/external
)

prefixplorer_set_warnings(prefixplorer_tests)
prefixplorer_copy_sdl_runtime(prefixplorer_tests)

add_test(NAME prefixplorer_tests COMMAND prefixplorer_tests)

# CI などディスプレイが無い環境でも SDL を初期化できるようにする。
set_tests_properties(prefixplorer_tests PROPERTIES
	ENVIRONMENT "SDL_VIDEODRIVER=dummy"
)
