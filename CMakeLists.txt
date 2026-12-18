cmake_minimum_required(VERSION 3.20)

project(prefixplorer LANGUAGES CXX)

if(POLICY CMP0135)
	cmake_policy(SET CMP0135 NEW)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# clangd などがビルドディレクトリ内の compile_commands.json を参照できるようにする。
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

option(PREFIXPLORER_USE_STATIC_SDL "Build SDL3 and SDL3_ttf from deps/ and link them statically" OFF)
option(PREFIXPLORER_DOWNLOAD_UDEV_GOTHIC "Download UDEV Gothic and bundle it next to the executable" ON)

if(PREFIXPLORER_USE_STATIC_SDL)
	if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/deps/SDL/CMakeLists.txt")
		message(FATAL_ERROR "SDL source was not found in deps/SDL")
	endif()
	if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/deps/SDL_ttf/CMakeLists.txt")
		message(FATAL_ERROR "SDL_ttf source was not found in deps/SDL_ttf")
	endif()

	set(SDL_SHARED OFF CACHE BOOL "Build SDL shared library" FORCE)
	set(SDL_STATIC ON CACHE BOOL "Build SDL static library" FORCE)
	set(SDL_TESTS OFF CACHE BOOL "Build SDL tests" FORCE)
	set(SDL_EXAMPLES OFF CACHE BOOL "Build SDL examples" FORCE)
	set(SDL_TEST_LIBRARY OFF CACHE BOOL "Build SDL test library" FORCE)
	add_subdirectory(deps/SDL deps/SDL-build EXCLUDE_FROM_ALL)

	set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build dependencies as static libraries" FORCE)
	set(SDLTTF_VENDORED ON CACHE BOOL "Use vendored SDL_ttf dependencies" FORCE)
	set(SDLTTF_SAMPLES OFF CACHE BOOL "Build SDL_ttf samples" FORCE)
	add_subdirectory(deps/SDL_ttf deps/SDL_ttf-build EXCLUDE_FROM_ALL)
else()
	find_package(SDL3 CONFIG REQUIRED)
	find_package(SDL3_ttf CONFIG REQUIRED)
endif()

if(PREFIXPLORER_DOWNLOAD_UDEV_GOTHIC)
	include(FetchContent)

	FetchContent_Declare(udev_gothic
		URL https://github.com/yuru7/udev-gothic/releases/download/v2.2.0/UDEVGothic_NF_v2.2.0.zip
		URL_HASH SHA256=45faeef7b5d8bc591bcc5887a2ca0c5fb9028066f18a5a52cd6f10b7d655ba37
	)
	FetchContent_MakeAvailable(udev_gothic)

	set(UDEV_GOTHIC_FONT
		${udev_gothic_SOURCE_DIR}/UDEVGothicNFLG-Bold.ttf
	)
	if(NOT EXISTS "${UDEV_GOTHIC_FONT}")
		message(FATAL_ERROR "UDEVGothicNFLG-Bold.ttf was not found in the downloaded archive")
	endif()
endif()

# アプリ本体とテストの両方からリンクできるように、main.cpp 以外を静的ライブラリにする。
set(PREFIXPLORER_CORE_SOURCES
	src/app.cpp
	src/app_actions.cpp
	src/app_layout.cpp
	src/app_menu.cpp
	src/command_prompt.cpp
	src/context_menu.cpp
	src/dialog.cpp
	src/directory_model.cpp
	src/file_drop_controller.cpp
	src/file_operations.cpp
	src/filer.cpp
	src/image_preview.cpp
	src/panel.cpp
	src/process_job.cpp
	src/settings.cpp
	src/session_controller.cpp
	src/session_state.cpp
	src/single_line_input.cpp
	src/tab.cpp
	src/text_editor.cpp
	src/text_encoding.cpp
	src/text_renderer.cpp
	src/touch_input.cpp
	src/tab_drag_controller.cpp
	src/transfer_controller.cpp
)

# OS 固有コードは platform_windows.cpp / platform_posix.cpp に分け、
# ビルド対象のプラットフォームだけをコンパイルする。
if(WIN32)
	list(APPEND PREFIXPLORER_CORE_SOURCES src/platform_windows.cpp)
elseif(UNIX)
	list(APPEND PREFIXPLORER_CORE_SOURCES src/platform_posix.cpp)
else()
	message(FATAL_ERROR "Unsupported platform for platform layer")
endif()

add_library(prefixplorer_core STATIC ${PREFIXPLORER_CORE_SOURCES})

# 外部依存と SDL3 の C++ ラッパーは external/ にまとめている。
target_include_directories(prefixplorer_core PUBLIC
	${CMAKE_CURRENT_SOURCE_DIR}/include
	${CMAKE_CURRENT_SOURCE_DIR}/external
)

target_link_libraries(prefixplorer_core PUBLIC
	SDL3::SDL3
	SDL3_ttf::SDL3_ttf
)

add_executable(prefixplorer src/main.cpp)
target_link_libraries(prefixplorer PRIVATE prefixplorer_core)

if(WIN32)
	set_property(TARGET prefixplorer PROPERTY WIN32_EXECUTABLE "$<CONFIG:Release>")
endif()

if(PREFIXPLORER_DOWNLOAD_UDEV_GOTHIC)
	add_custom_command(TARGET prefixplorer POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different
			"${UDEV_GOTHIC_FONT}"
			"$<TARGET_FILE_DIR:prefixplorer>/UDEVGothicNFLG-Bold.ttf"
	)
endif()

function(prefixplorer_set_warnings target)
	if(MSVC)
		target_compile_options(${target} PRIVATE /W4 /utf-8)
	else()
		target_compile_options(${target} PRIVATE -Wall -Wextra -Wconversion -Wshadow)
	endif()
endfunction()

prefixplorer_set_warnings(prefixplorer_core)
prefixplorer_set_warnings(prefixplorer)

function(prefixplorer_copy_sdl_runtime target)
	if(WIN32 AND NOT PREFIXPLORER_USE_STATIC_SDL)
		add_custom_command(TARGET ${target} POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E copy_if_different
				"$<TARGET_FILE:SDL3::SDL3>"
				"$<TARGET_FILE:SDL3_ttf::SDL3_ttf>"
				"$<TARGET_FILE_DIR:${target}>"
			COMMAND_EXPAND_LISTS
		)
	endif()
endfunction()

prefixplorer_copy_sdl_runtime(prefixplorer)

include(CTest)
if(BUILD_TESTING)
	add_subdirectory(tests)
endif()
