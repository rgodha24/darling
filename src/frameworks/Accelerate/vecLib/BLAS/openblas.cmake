# The BLAS of OpenBLAS (src/external/openblas), built with its own CMake project for each slice and integer size.

# The kernels of each slice. Every Mac with the architecture runs them: there is no run-time choice between processors.
set(VECLIB_OPENBLAS_TARGET_arm64 ARMV8)
set(VECLIB_OPENBLAS_TARGET_x86_64 CORE2)
set(VECLIB_OPENBLAS_TARGET_i386 CORE2)

# veclib_openblas(<target> <LP64|ILP64> <arch>...): makes the object file <target>.o with the slices <arch>. It defines the routines
# of blas.names and cblas.names under the names of the rename header of that integer size. The kernels stay private, so two of these
# object files link into one library.
function(veclib_openblas target int)
	set(ld "${CMAKE_BINARY_DIR}/src/external/cctools-port/cctools/ld64/src/${APPLE_TARGET_TRIPLET_PRIMARY}-ld")
	set(suffix "$NEWLAPACK")
	set(rename_header "${VECLIB_LP64_HEADER}")
	set(interface64 0)
	# COMPLEX functions return through a hidden first argument, which is not what OpenBLAS picks for arm64 (scipy's
	# scipy/_build_utils/src/wrap_g77_abi.c has the same declarations of Accelerate's).
	set(openblas_defines -DRETURN_BY_STACK)
	if (int STREQUAL "ILP64")
		string(APPEND suffix "$ILP64")
		set(rename_header "${VECLIB_ILP64_HEADER}")
		set(interface64 1)
		# INTERFACE64 alone does not reach the compiler in a cross build with OpenBLAS's CMake project.
		string(APPEND openblas_defines " -DUSE64BITINT")
	endif ()

	set(exports "")
	foreach (name IN LISTS VECLIB_BLAS_NAMES VECLIB_CBLAS_NAMES)
		string(APPEND exports "_${name}${suffix}\n")
	endforeach ()
	set(exports_file "${CMAKE_CURRENT_BINARY_DIR}/${target}.exp")
	darling_write_if_different("${exports_file}" "${exports}")

	set(slices "")
	foreach (arch IN LISTS ARGN)
		darling_arch_triple(${arch} triple)
		set(build_dir "${CMAKE_CURRENT_BINARY_DIR}/${target}-${arch}")
		set(toolchain "${build_dir}.cmake")
		set(processor ${arch})
		if (arch STREQUAL "i386")
			set(processor x86)
		endif ()

		# OpenBLAS sees the compiler, flags and headers that every other target of Darling is built with.
		set(includes "$<TARGET_PROPERTY:BLAS,INCLUDE_DIRECTORIES>")
		set(defines "$<TARGET_PROPERTY:BLAS,COMPILE_DEFINITIONS>")
		file(GENERATE OUTPUT "${toolchain}" CONTENT "set(CMAKE_SYSTEM_NAME Darwin)
set(CMAKE_SYSTEM_PROCESSOR ${processor})
set(CMAKE_C_COMPILER [[${CMAKE_C_COMPILER}]])
set(CMAKE_ASM_COMPILER [[${CMAKE_C_COMPILER}]])
set(CMAKE_C_COMPILER_LAUNCHER [[${CCACHE_PROGRAM}]])
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
set(CMAKE_C_FLAGS_INIT [[${CMAKE_C_FLAGS} -target ${triple} -arch ${arch} -w ${openblas_defines} -include \"${rename_header}\" $<$<BOOL:${defines}>:-D$<JOIN:${defines}, -D>> -I\"$<JOIN:${includes},\" -I\">\"]])
set(CMAKE_ASM_FLAGS_INIT \"\${CMAKE_C_FLAGS_INIT}\")
")
		set(slice "${CMAKE_CURRENT_BINARY_DIR}/${target}-${arch}.o")
		# USE_LOCKING: callers may be on any thread. OpenBLAS starts threads of its own when it is loaded if USE_THREAD is on.
		add_custom_command(OUTPUT "${slice}"
			COMMAND ${CMAKE_COMMAND} -E rm -rf "${build_dir}"
			COMMAND ${CMAKE_COMMAND} -G "${CMAKE_GENERATOR}" -S "${VECLIB_OPENBLAS_DIR}" -B "${build_dir}"
				"-DCMAKE_TOOLCHAIN_FILE=${toolchain}" "-DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}" -DCMAKE_BUILD_TYPE=Release
				-DTARGET=${VECLIB_OPENBLAS_TARGET_${arch}} -DINTERFACE64=${interface64} -DNOFORTRAN=1 -DBUILD_WITHOUT_LAPACK=ON
				-DBUILD_SHARED_LIBS=OFF -DBUILD_STATIC_LIBS=ON -DBUILD_TESTING=OFF -DBUILD_WITHOUT_CBLAS=OFF
				-DUSE_THREAD=OFF -DUSE_LOCKING=ON -DNUM_THREADS=64 > "${build_dir}.log"
			COMMAND ${CMAKE_COMMAND} --build "${build_dir}" --target interface kernel driver_level2 driver_level3 driver_others --parallel
				>> "${build_dir}.log"
			COMMAND find "${build_dir}" -path "*.dir/*.o" > "${build_dir}.objects"
			COMMAND "${ld}" -r -arch ${arch} -macosx_version_min ${CMAKE_OSX_DEPLOYMENT_TARGET}
				-filelist "${build_dir}.objects" -exported_symbols_list "${exports_file}" -o "${slice}"
			DEPENDS "${toolchain}" "${exports_file}" "${rename_header}"
				"${VECLIB_OPENBLAS_DIR}/CMakeLists.txt"
				${APPLE_TARGET_TRIPLET_PRIMARY}-ld
			COMMENT "Building OpenBLAS (${arch}, ${int})"
			VERBATIM)
		list(APPEND slices "${slice}")
	endforeach ()

	set(object "${CMAKE_CURRENT_BINARY_DIR}/${target}.o")
	add_custom_command(OUTPUT "${object}"
		COMMAND "${CMAKE_BINARY_DIR}/src/external/cctools-port/cctools/misc/lipo" -create ${slices} -output "${object}"
		DEPENDS ${slices} lipo
		VERBATIM)
	set_source_files_properties("${object}" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
endfunction()
