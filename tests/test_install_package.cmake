function(run)
	execute_process(COMMAND ${ARGV} RESULT_VARIABLE result)
	if(NOT result EQUAL 0)
		message(FATAL_ERROR "Command failed (${result}): ${ARGV}")
	endif()
endfunction()

unset(ENV{LD_LIBRARY_PATH})
unset(ENV{DYLD_LIBRARY_PATH})
unset(ENV{DYLD_FALLBACK_LIBRARY_PATH})
file(REMOVE_RECURSE "${TEST_ROOT}")
set(prefix "${TEST_ROOT}/prefix")
foreach(component freeDiameter-common freeDiameter-dev)
	run("${CMAKE_COMMAND}" "-DCMAKE_INSTALL_PREFIX=${prefix}"
		"-DCMAKE_INSTALL_CONFIG_NAME=${CONFIG}" "-DCOMPONENT=${component}"
		-P "${BUILD_DIR}/cmake_install.cmake")
endforeach()
file(RENAME "${prefix}" "${TEST_ROOT}/relocated")
set(prefix "${TEST_ROOT}/relocated")
run("${CMAKE_COMMAND}" "-H${SOURCE_DIR}" "-B${TEST_ROOT}/consumer"
	"-DCMAKE_C_COMPILER=${C_COMPILER}"
	"-DCMAKE_C_FLAGS=${C_FLAGS}"
	"-DCMAKE_EXE_LINKER_FLAGS=${EXE_LINKER_FLAGS}"
	"-DCMAKE_BUILD_TYPE=${CONFIG}"
	"-DfreeDiameter_DIR=${prefix}/${LIB_DIR}/cmake/freeDiameter")
run("${CMAKE_COMMAND}" --build "${TEST_ROOT}/consumer" --config "${CONFIG}")
run("${CMAKE_COMMAND}" -E chdir "${TEST_ROOT}/consumer"
	"${CTEST_COMMAND}" -C "${CONFIG}" --output-on-failure)
