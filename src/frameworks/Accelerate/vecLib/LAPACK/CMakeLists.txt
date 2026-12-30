project(LAPACK)

set(DYLIB_INSTALL_NAME "/System/Library/Frameworks/Accelerate.framework/Versions/A/Frameworks/vecLib.framework/Versions/A/libLAPACK.dylib")
set(DYLIB_COMPAT_VERSION "1.0.0")
set(DYLIB_CURRENT_VERSION "1.0.0")

# netlib LAPACK, in the C translation that OpenBLAS has.
set(netlib_dir "${VECLIB_OPENBLAS_DIR}/lapack-netlib")
set(lapack_sources src/lamch.c "${netlib_dir}/INSTALL/lsame.c")
foreach (name IN LISTS VECLIB_LAPACK_NAMES)
	if (name MATCHES "^[sd]lam(ch|c3)$")
		continue()
	endif ()
	set(source "${netlib_dir}/SRC/${name}.c")
	foreach (dir IN ITEMS SRC/DEPRECATED INSTALL)
		if (NOT EXISTS "${source}")
			set(source "${netlib_dir}/${dir}/${name}.c")
		endif ()
	endforeach ()
	list(APPEND lapack_sources "${source}")
endforeach ()
foreach (type IN ITEMS c d s z)
	list(APPEND lapack_sources "${netlib_dir}/SRC/${type}larft_lvl2.c")
endforeach ()

add_darling_object_library(lapack_lp64 SOURCES ${lapack_sources})
target_compile_options(lapack_lp64 PRIVATE -w "SHELL:-include \"${VECLIB_LP64_HEADER}\"")
set(lapack_objects $<TARGET_OBJECTS:lapack_lp64>)
darling_archs(lapack_archs_64bit 64BIT_ONLY)
if (lapack_archs_64bit)
	add_darling_object_library(lapack_ilp64 64BIT_ONLY SOURCES ${lapack_sources})
	target_compile_options(lapack_ilp64 PRIVATE -w "SHELL:-include \"${VECLIB_ILP64_HEADER}\"")
	target_compile_definitions(lapack_ilp64 PRIVATE LAPACK_ILP64)
	list(APPEND lapack_objects $<TARGET_OBJECTS:lapack_ilp64>)
endif ()

add_darling_library(LAPACK SHARED
    src/LAPACK.c
    src/lapack_classic_real.c
    ${lapack_objects}
)
make_fat(LAPACK)
target_link_libraries(LAPACK system BLAS)

file(STRINGS src/lapack_classic_real.c lapack_real_names REGEX "^double [a-z0-9_]+_\\(")
list(TRANSFORM lapack_real_names REPLACE "^double ([a-z0-9_]+)_\\(.*" "\\1")
set(lapack_fortran_names ${VECLIB_LAPACK_NAMES})
list(REMOVE_ITEM lapack_fortran_names ${lapack_real_names})
veclib_classic_aliases("${CMAKE_CURRENT_BINARY_DIR}/classic.alias"
	FORTRAN ${lapack_fortran_names} REAL ${lapack_real_names})
set_property(TARGET LAPACK APPEND_STRING PROPERTY LINK_FLAGS " -Wl,-alias_list,\"${CMAKE_CURRENT_BINARY_DIR}/classic.alias\"")
set_property(TARGET LAPACK APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/classic.alias")
veclib_unexport(LAPACK ${VECLIB_LAPACK_INTERNAL_NAMES} ${VECLIB_CLASSIC_ONLY_NAMES})

install(TARGETS LAPACK DESTINATION libexec/darling/usr/lib)

set_property(TARGET LAPACK PROPERTY DYLIB_INSTALL_NAME ${DYLIB_INSTALL_NAME})
set_property(TARGET LAPACK PROPERTY DYLIB_BUILD_NAME libLAPACK.dylib)
install(TARGETS LAPACK DESTINATION libexec/darling/System/Library/Frameworks/Accelerate.framework/Versions/A/Frameworks/vecLib.framework/Versions/A)
InstallSymlink(
	Versions/A/libLAPACK.dylib
	${CMAKE_INSTALL_PREFIX}/libexec/darling/System/Library/Frameworks/Accelerate.framework/Versions/A/Frameworks/vecLib.framework/libLAPACK.dylib
)

# The ppc slice has the functions that were written for it and stubs of the others.
accelerate_ppc_dylib(LAPACK
	SOURCES src/LAPACK.c src/ppc/LAPACKStubs.c src/ppc/lapack_posv_syev.c src/ppc/lapack_sysv_gesvd.c
		src/ppc/lapack_double_solvers.c)
