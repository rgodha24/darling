project(BLAS)

set(DYLIB_INSTALL_NAME "/System/Library/Frameworks/Accelerate.framework/Versions/A/Frameworks/vecLib.framework/Versions/A/libBLAS.dylib")
set(DYLIB_COMPAT_VERSION "1.0.0")
set(DYLIB_CURRENT_VERSION "1.0.0")

include(openblas.cmake)

darling_archs(blas_archs)
darling_archs(blas_archs_64bit 64BIT_ONLY)
veclib_openblas(openblas_lp64 LP64 ${blas_archs})
set(blas_objects "${CMAKE_CURRENT_BINARY_DIR}/openblas_lp64.o")
if (blas_archs_64bit)
	veclib_openblas(openblas_ilp64 ILP64 ${blas_archs_64bit})
	list(APPEND blas_objects "${CMAKE_CURRENT_BINARY_DIR}/openblas_ilp64.o")
endif ()

add_darling_library(BLAS SHARED
    src/BLAS.c
    src/blas_classic_real.c
    src/blas_extensions.c
    ${blas_objects}
)
make_fat(BLAS)
target_link_libraries(BLAS system)

set(blas_real_names sasum scasum scnrm2 sdot sdsdot snrm2)
set(blas_fortran_names ${VECLIB_BLAS_NAMES})
list(REMOVE_ITEM blas_fortran_names ${blas_real_names})
veclib_classic_aliases("${CMAKE_CURRENT_BINARY_DIR}/classic.alias"
	FORTRAN ${blas_fortran_names} REAL ${blas_real_names} C ${VECLIB_CBLAS_NAMES})
set_property(TARGET BLAS APPEND_STRING PROPERTY LINK_FLAGS " -Wl,-alias_list,\"${CMAKE_CURRENT_BINARY_DIR}/classic.alias\"")
set_property(TARGET BLAS APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/classic.alias")
veclib_unexport(BLAS ${VECLIB_CLASSIC_ONLY_NAMES})

install(TARGETS BLAS DESTINATION libexec/darling/usr/lib)

set_property(TARGET BLAS PROPERTY DYLIB_INSTALL_NAME ${DYLIB_INSTALL_NAME})
set_property(TARGET BLAS PROPERTY DYLIB_BUILD_NAME libBLAS.dylib)
install(TARGETS BLAS DESTINATION libexec/darling/System/Library/Frameworks/Accelerate.framework/Versions/A/Frameworks/vecLib.framework/Versions/A)
InstallSymlink(
	Versions/A/libBLAS.dylib
	${CMAKE_INSTALL_PREFIX}/libexec/darling/System/Library/Frameworks/Accelerate.framework/Versions/A/Frameworks/vecLib.framework/libBLAS.dylib
)

# The ppc slice has the functions that were written for it and stubs of the others.
accelerate_ppc_dylib(BLAS
	SOURCES src/BLAS.c src/ppc/BLASStubs.c src/ppc/cblas_ops.c)
