project(jq)

cmake_minimum_required(VERSION 3.13)

include(darling_exe)

# jq 1.7.1 with its own copy of oniguruma 6.9.8 (https://github.com/jqlang/jq/releases/tag/jq-1.7.1), less the character sets
# that jq does not use. macOS has it as /usr/bin/jq since version 15.
# What jq's configure finds on macOS:
add_definitions(
	-DHAVE_ACOS=1
	-DHAVE_ACOSH=1
	-DHAVE_ALLOCA=1
	-DHAVE_ALLOCA_H=1
	-DHAVE_ASIN=1
	-DHAVE_ASINH=1
	-DHAVE_ATAN2=1
	-DHAVE_ATAN=1
	-DHAVE_ATANH=1
	-DHAVE_ATEXIT=1
	-DHAVE_CBRT=1
	-DHAVE_CEIL=1
	-DHAVE_COPYSIGN=1
	-DHAVE_COS=1
	-DHAVE_COSH=1
	-DHAVE_DREM=1
	-DHAVE_ERF=1
	-DHAVE_ERFC=1
	-DHAVE_EXP2=1
	-DHAVE_EXP=1
	-DHAVE_EXPM1=1
	-DHAVE_FABS=1
	-DHAVE_FDIM=1
	-DHAVE_FLOOR=1
	-DHAVE_FMA=1
	-DHAVE_FMAX=1
	-DHAVE_FMIN=1
	-DHAVE_FMOD=1
	-DHAVE_FREXP=1
	-DHAVE_GAMMA=1
	-DHAVE_GETTIMEOFDAY=1
	-DHAVE_GMTIME=1
	-DHAVE_GMTIME_R=1
	-DHAVE_HYPOT=1
	-DHAVE_ILOGB=1
	-DHAVE_ISATTY=1
	-DHAVE_J0=1
	-DHAVE_J1=1
	-DHAVE_JN=1
	-DHAVE_LDEXP=1
	-DHAVE_LGAMMA=1
	-DHAVE_LGAMMA_R=1
	-DHAVE_CONFIG_H=1
	-DHAVE_LIBONIG=1
	-DHAVE_LOCALTIME=1
	-DHAVE_LOCALTIME_R=1
	-DHAVE_LOG10=1
	-DHAVE_LOG1P=1
	-DHAVE_LOG2=1
	-DHAVE_LOG=1
	-DHAVE_LOGB=1
	-DHAVE_MEMMEM=1
	-DHAVE_MODF=1
	-DHAVE_NEARBYINT=1
	-DHAVE_NEXTAFTER=1
	-DHAVE_NEXTTOWARD=1
	-DHAVE_POW=1
	-DHAVE_PTHREAD=1
	-DHAVE_PTHREAD_KEY_CREATE=1
	-DHAVE_PTHREAD_ONCE=1
	-DHAVE_PTHREAD_PRIO_INHERIT=1
	-DHAVE_REMAINDER=1
	-DHAVE_RINT=1
	-DHAVE_ROUND=1
	-DHAVE_SCALB=1
	-DHAVE_SCALBLN=1
	-DHAVE_SCALBN=1
	-DHAVE_SETENV=1
	-DHAVE_SETLOCALE=1
	-DHAVE_SIGNIFICAND=1
	-DHAVE_SIN=1
	-DHAVE_SINH=1
	-DHAVE_SQRT=1
	-DHAVE_STRFTIME=1
	-DHAVE_STRPTIME=1
	-DHAVE_TAN=1
	-DHAVE_TANH=1
	-DHAVE_TGAMMA=1
	-DHAVE_TIMEGM=1
	-DHAVE_TM_TM_GMT_OFF=1
	-DHAVE_TRUNC=1
	-DHAVE_Y0=1
	-DHAVE_Y1=1
	-DHAVE_YN=1
	-DHAVE___EXP10=1
	-DHAVE___THREAD=1
	-DHAVE_CONFIG_H=1
	-DHAVE_LIBONIG=1
	-DIEEE_8087=1
	-DUSE_DECNUM=1
	-D_GNU_SOURCE=1
	-D_DARWIN_C_SOURCE=1
)

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -nostdinc -Wno-deprecated-declarations")

file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/src/version.h "#define JQ_VERSION \"1.7.1\"\n")
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/src/config_opts.inc "#define JQ_CONFIG \"--with-oniguruma=builtin\"\n")

add_custom_command(
	OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/src/builtin.inc
	COMMAND sed -e "s/\\\\/\\\\\\\\/g" -e "s/\"/\\\\\"/g" -e "s/^/\"/" -e "s/$/\\\\n\"/" ${CMAKE_CURRENT_SOURCE_DIR}/jq/src/builtin.jq > ${CMAKE_CURRENT_BINARY_DIR}/src/builtin.inc
	DEPENDS jq/src/builtin.jq
	VERBATIM
)

include_directories(
	${CMAKE_CURRENT_BINARY_DIR}
	${CMAKE_CURRENT_SOURCE_DIR}/jq
	${CMAKE_CURRENT_SOURCE_DIR}/jq/src
	${CMAKE_CURRENT_SOURCE_DIR}/oniguruma/src
)

add_darling_executable(jq
	jq/src/builtin.c
	jq/src/bytecode.c
	jq/src/compile.c
	jq/src/execute.c
	jq/src/jq_test.c
	jq/src/jv.c
	jq/src/jv_alloc.c
	jq/src/jv_aux.c
	jq/src/jv_dtoa.c
	jq/src/jv_dtoa_tsd.c
	jq/src/jv_file.c
	jq/src/jv_parse.c
	jq/src/jv_print.c
	jq/src/jv_unicode.c
	jq/src/lexer.c
	jq/src/linker.c
	jq/src/locfile.c
	jq/src/main.c
	jq/src/parser.c
	jq/src/util.c
	jq/src/decNumber/decContext.c
	jq/src/decNumber/decNumber.c
	oniguruma/src/regparse.c
	oniguruma/src/regcomp.c
	oniguruma/src/regexec.c
	oniguruma/src/regenc.c
	oniguruma/src/regerror.c
	oniguruma/src/regext.c
	oniguruma/src/regsyntax.c
	oniguruma/src/regtrav.c
	oniguruma/src/regversion.c
	oniguruma/src/st.c
	oniguruma/src/unicode.c
	oniguruma/src/unicode_unfold_key.c
	oniguruma/src/unicode_fold1_key.c
	oniguruma/src/unicode_fold2_key.c
	oniguruma/src/unicode_fold3_key.c
	oniguruma/src/ascii.c
	oniguruma/src/utf8.c
	oniguruma/src/utf16_be.c
	oniguruma/src/utf16_le.c
	oniguruma/src/utf32_be.c
	oniguruma/src/utf32_le.c
	oniguruma/src/onig_init.c
	${CMAKE_CURRENT_BINARY_DIR}/src/builtin.inc
)

install(TARGETS jq DESTINATION libexec/darling/usr/bin)
install(FILES jq/jq.1.prebuilt RENAME jq.1 DESTINATION libexec/darling/usr/share/man/man1)
