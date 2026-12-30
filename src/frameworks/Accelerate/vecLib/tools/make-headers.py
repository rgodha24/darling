#!/usr/bin/env python3
"""Writes the BLAS and LAPACK headers of vecLib from OpenBLAS and netlib LAPACK:

    make-headers.py <src/external/openblas> <src/frameworks/Accelerate/vecLib>

The types of a LAPACK routine come from its C source, and those of a BLAS routine from the documentation in the Fortran one. That
documentation says which arguments are input only, which the new interface declares const.
"""
import re
import sys
from pathlib import Path

openblas, veclib = Path(sys.argv[1]), Path(sys.argv[2])
netlib = openblas / "lapack-netlib"
out = veclib / "include" / "vecLib"
out.mkdir(parents=True, exist_ok=True)

LICENSE = (veclib / "BLAS/src/blas_classic_real.c").read_text().split("*/")[0] + "*/\n"
GENERATED = "/* Written by vecLib/tools/make-headers.py from the sources in src/external/openblas. */\n"


def names(path):
    return (veclib / path).read_text().split()


# ---- what the documentation in a Fortran source says about each argument ----

def documentation(path):
    """{argument: (is input only, the line with its type)}"""
    text = path.read_text(errors="replace")
    found = {}
    for match in re.finditer(r"\\param\[([a-z, ]+)\]\s+(\w+)\s*\n(.*?)\\endverbatim", text, re.S | re.I):
        intent, name, body = match.group(1), match.group(2).lower(), " ".join(re.sub(r"(?m)^[*!]>?", "", match.group(3)).split())
        is_type = re.search(r"\b" + name + r"\b\s*(?:\([^)]*\)\s*)?is\s+(?:an?\s+)?([A-Z].*)", body, re.I)
        found[name] = (intent.replace(" ", "") == "in", is_type.group(1) if is_type else "")
    return found


def fortran_arguments(path):
    text = re.sub(r"(?m)^[*!].*\n", "", path.read_text(errors="replace"))
    text = re.sub(r"\n     \S", " ", text)
    match = re.search(r"(?:SUBROUTINE|FUNCTION)\s+\w+\s*\(([^)]*)\)", text)
    return [a.strip().lower() for a in match.group(1).split(",")]


# ---- one neutral form: (result, [(type, name, is input)]) ----

C_TYPES = {"integer": "int", "logical": "bool", "real": "float", "doublereal": "double", "complex": "cfloat",
           "doublecomplex": "cdouble", "char": "char"}
FORTRAN_TYPES = [("DOUBLE PRECISION", "double"), ("DOUBLE COMPLEX", "cdouble"), ("COMPLEX*16", "cdouble"), ("COMPLEX", "cfloat"),
                 ("REAL", "float"), ("INTEGER", "int"), ("CHARACTER", "char"), ("LOGICAL", "bool")]


def lapack_signature(name):
    for directory in ("SRC", "SRC/DEPRECATED", "INSTALL"):
        source = netlib / directory / (name + ".c")
        if source.exists():
            break
    text = re.sub(r"logical\s*\(\*?(\w+)\)\([^)]*\)", r"L_fp \1", source.read_text())
    match = re.search(r"(?m)^(?:/\*[^*]*\*/\s*)?(\w+)\s+" + name + r"_\(([^)]*)\)\s*\{", text)
    if not match:
        return None
    result = {"int": None, "void": None, "VOID": "hidden", "integer": "int", "logical": "bool", "real": "float", "doublereal": "double"}[
        match.group(1)]
    fortran = next((p for p in (source.with_suffix(".f"), source.with_suffix(".f90"), source.with_suffix(".F")) if p.exists()), None)
    documented = documentation(fortran) if fortran else {}
    arguments = []
    for argument in match.group(2).split(","):
        argument = " ".join(argument.split())
        if not argument:
            continue
        select = re.fullmatch(r"L_fp (\w+)", argument)
        pointer = re.fullmatch(r"(\w+) \*\s*(\w+)", argument)
        if select:
            description = documented[select.group(1).rstrip("_")][1]
            count = {"one": 1, "two": 2, "three": 3}[re.search(r"of (one|two|three)", description, re.I).group(1).lower()]
            element = {"s": "float", "d": "double", "c": "cfloat", "z": "cdouble"}[name[0]]
            arguments.append((("select", element, count), select.group(1).rstrip("_"), True))
        elif pointer:
            argument_name = pointer.group(2).rstrip("_")
            kind = C_TYPES[pointer.group(1)]
            is_input, described = documented.get(argument_name.replace("__", "_"), (False, ""))
            expected = next((t for f, t in FORTRAN_TYPES if described.upper().startswith(f)), None)
            if expected and expected != kind:
                print(f"{name}: {argument_name} is {kind} in C and {expected} in the documentation", file=sys.stderr)
            arguments.append((kind, argument_name, is_input))
        else:
            return None  # a string result or a hidden length: not part of the C interface
    if result == "hidden":
        arguments[0] = (arguments[0][0], arguments[0][1], False)
        result = None
    return result, arguments


def blas_signature(name):
    source = next((netlib / "BLAS/SRC" / (name + suffix) for suffix in (".f", ".f90") if (netlib / "BLAS/SRC" / (name + suffix)).exists()))
    documented = documentation(source)
    arguments = []
    for argument in fortran_arguments(source):
        is_input, described = documented[argument]
        kind = next((t for f, t in FORTRAN_TYPES if described.upper().startswith(f)), None)
        if kind is None:
            raise SystemExit(f"{name}: no type for {argument}: {described[:60]}")
        arguments.append((kind, argument, is_input))
    letter = name[0]
    if name in ("cdotc", "cdotu", "zdotc", "zdotu"):
        arguments.insert(0, ({"c": "cfloat", "z": "cdouble"}[letter], "result", False))
        return None, arguments
    if name.startswith("i") and name.endswith("amax"):
        return "int", arguments
    if name == "dsdot":
        return "double", arguments
    if re.fullmatch(r"(s|d|sc|dz)(asum|nrm2)|[sd]dot|sdsdot", name):
        return "float" if letter == "s" else "double", arguments
    return None, arguments


# ---- the two interfaces ----

RESERVED = {"complex", "real", "float", "double", "int", "char", "long", "short", "auto", "register", "signed", "static", "void",
            "I", "lambda", "new", "delete", "this", "and", "or", "not", "union"}


def parameter(name):
    return name + "_" if name in RESERVED else name


def declare_new(name, signature):
    types = {"int": "__LAPACK_int", "bool": "__LAPACK_bool", "float": "float", "double": "double", "char": "char",
             "cfloat": "__LAPACK_float_complex", "cdouble": "__LAPACK_double_complex"}
    result, arguments = signature
    parameters = []
    for kind, argument, is_input in arguments:
        if isinstance(kind, tuple):
            each = ", ".join([f"const {types[kind[1]]} *"] * kind[2])
            parameters.append(f"__LAPACK_bool (*{parameter(argument)})({each})")
        else:
            parameters.append(f"{'const ' if is_input else ''}{types[kind]} *{parameter(argument)}")
    return f"{types.get(result, 'void')} {name}_({', '.join(parameters) or 'void'}) __LAPACK_ALIAS({name});\n"


def declare_classic(name, signature):
    types = {"int": "__CLPK_integer", "bool": "__CLPK_logical", "float": "__CLPK_real", "double": "__CLPK_doublereal", "char": "char",
             "cfloat": "__CLPK_complex", "cdouble": "__CLPK_doublecomplex"}
    result, arguments = signature
    parameters = [f"__CLPK_L_fp {parameter(a)}" if isinstance(k, tuple) else f"{types[k]} *{parameter(a)}" for k, a, _ in arguments]
    # f2c: a REAL function returns a double, a subroutine an int without a meaning
    result = "__CLPK_doublereal" if result == "float" else types.get(result, "int")
    return f"{result} {name}_({', '.join(parameters) or 'void'});\n"


CXX = "#ifdef __cplusplus\nextern \"C\" {\n#endif\n"
CXX_END = "#ifdef __cplusplus\n}\n#endif\n"

lapack = {}
for name in names("LAPACK/src/lapack.names"):
    if name in ("slamch", "dlamch"):
        lapack[name] = ("float" if name[0] == "s" else "double", [("char", "cmach", True)])
    elif name in ("slamc3", "dlamc3"):
        kind = "float" if name[0] == "s" else "double"
        lapack[name] = (kind, [(kind, "a", True), (kind, "b", True)])
    else:
        lapack[name] = lapack_signature(name)
        if lapack[name] is None:
            print(f"{name}: not declared", file=sys.stderr)
            del lapack[name]
classic_only = {"dcabs1", "lsame", "xerbla_array"}
blas = {name: blas_signature(name) for name in names("BLAS/src/blas.names") if name not in classic_only | {"xerbla"}}

TYPES = """
/*
 * With ACCELERATE_NEW_LAPACK the names of BLAS and LAPACK stand for the interface of macOS 13.3, and with ACCELERATE_LAPACK_ILP64 as
 * well for its form with 64-bit integers.
 */
#ifndef __LAPACK_types_defined
#define __LAPACK_types_defined

#if defined(ACCELERATE_LAPACK_ILP64) && !defined(__LP64__)
#error "ACCELERATE_LAPACK_ILP64 needs a 64-bit target"
#endif

#ifdef ACCELERATE_LAPACK_ILP64
typedef long __LAPACK_int;
#define __LAPACK_ALIAS(name) __asm__("_" #name "$NEWLAPACK$ILP64")
#else
typedef int __LAPACK_int;
#define __LAPACK_ALIAS(name) __asm__("_" #name "$NEWLAPACK")
#endif
typedef __LAPACK_int __LAPACK_bool;

#ifdef __cplusplus
#include <complex>
typedef std::complex<float> __LAPACK_float_complex;
typedef std::complex<double> __LAPACK_double_complex;
#else
typedef _Complex float __LAPACK_float_complex;
typedef _Complex double __LAPACK_double_complex;
#endif

#endif
"""

(out / "lapack_types.h").write_text(LICENSE + "\n#ifndef _VECLIB_LAPACK_TYPES_H_\n#define _VECLIB_LAPACK_TYPES_H_\n" + TYPES + "\n#endif\n")


def new_header(file, guard, declarations):
    (out / file).write_text(LICENSE + "\n" + GENERATED + f"""
#ifndef {guard}
#define {guard}

#include "lapack_types.h"

{CXX}
{"".join(declarations)}
{CXX_END}
#endif
""")


new_header("blas_new.h", "_VECLIB_BLAS_NEW_H_", [declare_new(n, s) for n, s in blas.items()])
new_header("lapack_new.h", "_VECLIB_LAPACK_NEW_H_", [declare_new(n, s) for n, s in lapack.items() if n not in classic_only])

(out / "clapack.h").write_text(LICENSE + "\n" + GENERATED + f"""
/*
 * The classic interface to LAPACK, with the calling convention of f2c. ACCELERATE_NEW_LAPACK replaces it with lapack_new.h.
 */
#ifndef __CLAPACK_H
#define __CLAPACK_H

#ifdef ACCELERATE_NEW_LAPACK
#include "lapack_new.h"
#else

{CXX}
typedef int __CLPK_integer;
typedef int __CLPK_logical;
typedef float __CLPK_real;
typedef double __CLPK_doublereal;
typedef struct {{ __CLPK_real r, i; }} __CLPK_complex;
typedef struct {{ __CLPK_doublereal r, i; }} __CLPK_doublecomplex;
typedef __CLPK_logical (*__CLPK_L_fp)();
typedef int __CLPK_ftnlen;

{"".join(declare_classic(n, s) for n, s in lapack.items())}
{CXX_END}
#endif

#endif
""")

# ---- CBLAS ----

prototypes = {}
source = re.sub(r"/\*.*?\*/", "", (openblas / "cblas.h").read_text(), flags=re.S)
for match in re.finditer(r"(?m)^\s*([\w ]+?)\s*\b(cblas_\w+)\s*\(([^)]*)\)\s*;", source):
    text = " ".join(match.group(3).replace("OPENBLAS_CONST", "const").split())
    text = re.sub(r"\s*\*\s*", " *", text).replace("blasint", "__CBLAS_INT")
    prototypes[match.group(2)] = (match.group(1), text)
declarations = ""
for name in names("BLAS/src/cblas.names"):
    result, parameters = prototypes[name]
    declarations += f"{result} {name}({parameters}) __CBLAS_ALIAS({name});\n"

extensions = ""
for letter, scalar, pointer in (("s", "const float alpha", "float"), ("d", "const double alpha", "double"),
                                ("c", "const void *alpha", "void"), ("z", "const void *alpha", "void")):
    extensions += (f"void catlas_{letter}axpby(const int N, {scalar}, const {pointer} *X, const int incX, {scalar.replace('alpha', 'beta')}, "
                   f"{pointer} *Y, const int incY);\n"
                   f"void catlas_{letter}set(const int N, {scalar}, {pointer} *X, const int incX);\n")
for letter, kind in (("s", "float"), ("d", "double")):
    extensions += (f"void appleblas_{letter}geadd(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA, "
                   f"const enum CBLAS_TRANSPOSE TransB, const int M, const int N, const {kind} alpha, const {kind} *A, const int lda, "
                   f"const {kind} beta, const {kind} *B, const int ldb, {kind} *C, const int ldc);\n")

(out / "cblas.h").write_text(LICENSE + "\n" + GENERATED + f"""
/*
 * The C interface to BLAS. ACCELERATE_NEW_LAPACK selects that of macOS 13.3 (see lapack_types.h).
 */
#ifndef CBLAS_H
#define CBLAS_H

#ifdef ACCELERATE_NEW_LAPACK
#include "blas_new.h"
#define __CBLAS_INT __LAPACK_int
#define __CBLAS_ALIAS(name) __LAPACK_ALIAS(name)
#else
#define __CBLAS_INT int
#define __CBLAS_ALIAS(name)
#endif

{CXX}
#ifndef CBLAS_ENUM_DEFINED_H
#define CBLAS_ENUM_DEFINED_H
typedef enum CBLAS_ORDER {{ CblasRowMajor = 101, CblasColMajor = 102 }} CBLAS_ORDER;
typedef enum CBLAS_TRANSPOSE {{ CblasNoTrans = 111, CblasTrans = 112, CblasConjTrans = 113, AtlasConj = 114 }} CBLAS_TRANSPOSE;
typedef enum CBLAS_UPLO {{ CblasUpper = 121, CblasLower = 122 }} CBLAS_UPLO;
typedef enum CBLAS_DIAG {{ CblasNonUnit = 131, CblasUnit = 132 }} CBLAS_DIAG;
typedef enum CBLAS_SIDE {{ CblasLeft = 141, CblasRight = 142 }} CBLAS_SIDE;
#endif

#ifndef CBLAS_INDEX
#ifdef ACCELERATE_NEW_LAPACK
#define CBLAS_INDEX __LAPACK_int
#else
#define CBLAS_INDEX int
#endif
#endif

{declarations}
{extensions}
#undef __CBLAS_ALIAS
#undef __CBLAS_INT

{CXX_END}
#endif
""")
print(f"{len(blas)} BLAS, {len(lapack)} LAPACK, {declarations.count(chr(10))} CBLAS")
