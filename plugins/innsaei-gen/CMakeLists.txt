# InnsaeiGen - Resolume FFGL source plugin.
#
# Windows (Visual Studio 2022, x64):
#   cmake -S . -B build -A x64
#   cmake --build build --config Release
#   -> build/Release/InnsaeiGen.dll
#
# Linux/macOS: builds and runs the tests only (cmake -S . -B build && cmake --build build && ctest --test-dir build).
cmake_minimum_required( VERSION 3.20 )
project( InnsaeiGen LANGUAGES C CXX )
set( CMAKE_CXX_STANDARD 17 )
set( CMAKE_CXX_STANDARD_REQUIRED ON )

set( CORE_SOURCES
	src/Models.cpp src/Util.cpp src/Config.cpp src/Conform.cpp src/HapCache.cpp src/Job.cpp )

if( WIN32 )
	include( FetchContent )
	# SOURCE_SUBDIR points nowhere so only the files are fetched; we compile the SDK ourselves.
	FetchContent_Declare( ffgl
		GIT_REPOSITORY https://github.com/resolume/ffgl.git
		GIT_TAG 5b6e07840277df9ec35a228b9eb067636316350f
		SOURCE_SUBDIR do-not-configure )
	FetchContent_MakeAvailable( ffgl )

	add_library( InnsaeiGen SHARED
		${CORE_SOURCES} src/PlatformWin.cpp src/InnsaeiGen.cpp
		${ffgl_SOURCE_DIR}/source/lib/FFGLSDK.cpp )
	target_include_directories( InnsaeiGen PRIVATE
		${ffgl_SOURCE_DIR}/source/lib
		${ffgl_SOURCE_DIR}/deps/glew-2.1.0/include )
	target_compile_definitions( InnsaeiGen PRIVATE GLEW_STATIC NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS )
	if( MSVC )
		# Static runtime: the DLL needs no Visual C++ redistributable.
		set_property( TARGET InnsaeiGen PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" )
		target_compile_options( InnsaeiGen PRIVATE /utf-8 /W3 )
		target_link_libraries( InnsaeiGen PRIVATE ${ffgl_SOURCE_DIR}/deps/glew-2.1.0/lib/Release/x64/glew32s.lib )
	else()
		# MinGW: build GLEW from source (see build-mingw.sh).
		if( NOT GLEW_SOURCE_DIR )
			message( FATAL_ERROR "MinGW build: pass -DGLEW_SOURCE_DIR=<glew-2.1.0 source folder>" )
		endif()
		target_sources( InnsaeiGen PRIVATE ${GLEW_SOURCE_DIR}/src/glew.c )
		target_include_directories( InnsaeiGen BEFORE PRIVATE ${GLEW_SOURCE_DIR}/include )
		target_link_options( InnsaeiGen PRIVATE -static -static-libgcc -static-libstdc++ )
	endif()
	target_link_libraries( InnsaeiGen PRIVATE opengl32 winhttp crypt32 ole32 shell32 uuid )
	set_target_properties( InnsaeiGen PROPERTIES PREFIX "" )
else()
	enable_testing()
	find_package( Threads REQUIRED )
	add_executable( innsaei_tests tests/tests.cpp ${CORE_SOURCES} src/PlatformPosix.cpp )
	target_link_libraries( innsaei_tests PRIVATE Threads::Threads )
	add_test( NAME innsaei_tests COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_tests.sh )
endif()
