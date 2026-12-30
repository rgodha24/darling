#!/usr/bin/env python3
"""Install the in-tree Darling SDK and build overlay into CommandLineTools/SDKs.

Preserves intra-SDK relative symlinks, dereferences external symlinks (so the
installed SDK stays self-contained), skips dangling external symlinks (such as
uninitialized submodules) with a summary warning, excludes requested relative
prefixes from the source tree, normalizes permissions to 0644/0755, and fails
with a non-zero exit status on any real I/O or destination error.
"""

import argparse
import os
import re
import shutil
import stat
import subprocess
import sys


def _is_within_lex(src_path, link_target, src_root):
    if os.path.isabs(link_target):
        return False
    norm_root = os.path.normpath(os.path.abspath(src_root))
    norm_target = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(src_path)), link_target))
    try:
        return os.path.commonpath([norm_target, norm_root]) == norm_root
    except ValueError:
        return False


def _is_excluded(rel_posix, excludes):
    for prefix in excludes:
        if rel_posix == prefix or rel_posix.startswith(prefix + "/"):
            return True
    return False


def _file_mode(src_path):
    st = os.stat(src_path)
    return 0o755 if (st.st_mode & 0o111) else 0o644


def _ensure_dir(dst_path):
    if os.path.islink(dst_path) or (os.path.exists(dst_path) and not os.path.isdir(dst_path)):
        os.unlink(dst_path)
    os.makedirs(dst_path, exist_ok=True)
    os.chmod(dst_path, 0o755)


def _remove_nondir_if_exists(dst_path):
    if os.path.islink(dst_path) or (os.path.exists(dst_path) and not os.path.isdir(dst_path)):
        os.unlink(dst_path)
    elif os.path.isdir(dst_path):
        raise IsADirectoryError(f"cannot replace directory with file or symlink: {dst_path}")


def _copy_file(src_path, dst_path):
    mode = _file_mode(src_path)
    _ensure_dir(os.path.dirname(dst_path))
    _remove_nondir_if_exists(dst_path)
    shutil.copyfile(src_path, dst_path)
    os.chmod(dst_path, mode)


def _place_symlink(link_target, dst_path):
    _ensure_dir(os.path.dirname(dst_path))
    _remove_nondir_if_exists(dst_path)
    os.symlink(link_target, dst_path)


def _record_dangling(rel_posix, link_target, stats):
    stats["dangling"] += 1
    if len(stats["samples"]) < 10:
        stats["samples"].append(f"{rel_posix} -> {link_target}")


def _copy_materialized_tree(src_dir, dst_dir, rel_posix, stats, active_dirs):
    real_dir = os.path.realpath(src_dir)
    st = os.stat(real_dir)
    key = (st.st_dev, st.st_ino)
    if key in active_dirs:
        return
    active_dirs.add(key)
    try:
        _ensure_dir(dst_dir)
        for entry in sorted(os.scandir(src_dir), key=lambda e: e.name):
            child_rel = f"{rel_posix}/{entry.name}" if rel_posix else entry.name
            child_dst = os.path.join(dst_dir, entry.name)
            if entry.is_symlink():
                target = os.readlink(entry.path)
                if not os.path.exists(entry.path):
                    _record_dangling(child_rel, target, stats)
                    continue
                if os.path.isdir(entry.path):
                    _copy_materialized_tree(entry.path, child_dst, child_rel, stats, active_dirs)
                else:
                    _copy_file(entry.path, child_dst)
            elif entry.is_dir(follow_symlinks=False):
                _copy_materialized_tree(entry.path, child_dst, child_rel, stats, active_dirs)
            elif entry.is_file(follow_symlinks=False):
                _copy_file(entry.path, child_dst)
    finally:
        active_dirs.remove(key)


def _install_tree(src_root, dst_root, excludes, stats):
    _ensure_dir(dst_root)

    for dirpath, dirnames, filenames in os.walk(src_root, followlinks=False):
        rel_dir = os.path.relpath(dirpath, src_root)
        rel_dir_posix = "" if rel_dir == "." else rel_dir.replace(os.sep, "/")

        kept_dirs = []
        for dname in sorted(dirnames):
            child_rel = f"{rel_dir_posix}/{dname}" if rel_dir_posix else dname
            if _is_excluded(child_rel, excludes):
                continue
            src_child = os.path.join(dirpath, dname)
            dst_child = os.path.join(dst_root, child_rel)
            if os.path.islink(src_child):
                target = os.readlink(src_child)
                if not os.path.exists(src_child):
                    _record_dangling(child_rel, target, stats)
                elif _is_within_lex(src_child, target, src_root):
                    _place_symlink(target, dst_child)
                else:
                    _copy_materialized_tree(src_child, dst_child, child_rel, stats, set())
                continue
            _ensure_dir(dst_child)
            kept_dirs.append(dname)
        dirnames[:] = kept_dirs

        for fname in sorted(filenames):
            child_rel = f"{rel_dir_posix}/{fname}" if rel_dir_posix else fname
            if _is_excluded(child_rel, excludes):
                continue
            src_child = os.path.join(dirpath, fname)
            dst_child = os.path.join(dst_root, child_rel)
            if os.path.islink(src_child):
                target = os.readlink(src_child)
                if not os.path.exists(src_child):
                    _record_dangling(child_rel, target, stats)
                elif _is_within_lex(src_child, target, src_root):
                    _place_symlink(target, dst_child)
                elif os.path.isdir(src_child):
                    _copy_materialized_tree(src_child, dst_child, child_rel, stats, set())
                else:
                    _copy_file(src_child, dst_child)
            else:
                st = os.lstat(src_child)
                if stat.S_ISREG(st.st_mode):
                    _copy_file(src_child, dst_child)


# The linker names of libSystem, from create_dylib_symlinks.sh in Apple's Libsystem project. Since macOS 11 they are in
# the SDK but not in /usr/lib of the running system (dyld has them as aliases, SystemLibraryAliases.h).
LIBSYSTEM = "libSystem.B.dylib"
LIBSYSTEM_NAMES = ("System", "c", "dbm", "dl", "info", "m", "mx.A", "mx", "poll", "proc", "pthread")


def _link_runtime(dst_root, runtime_root):
    """Give the linker the libraries: relative links into the runtime at the paths the linker looks for."""

    def link(relative, target=None):
        dst = os.path.join(dst_root, relative)
        if not os.path.lexists(dst):
            _ensure_dir(os.path.dirname(dst))
            os.symlink(os.path.relpath(os.path.join(runtime_root, target or relative), os.path.dirname(dst)), dst)

    def link_libraries(directory):
        if not os.path.isdir(os.path.join(runtime_root, directory)):
            return
        for name in sorted(os.listdir(os.path.join(runtime_root, directory))):
            # The SDK has Swift interfaces and linker stubs of its own in these directories.
            if name in ("swift", "system"):
                link_libraries(f"{directory}/{name}")
            else:
                link(f"{directory}/{name}")

    def link_frameworks(directory, names):
        for framework in sorted(names):
            path = f"{directory}/{framework}"
            name = framework[: -len(".framework")]
            link(f"{path}/{name}")
            versions = os.path.join(runtime_root, path, "Versions")
            for version in sorted(os.listdir(versions)) if os.path.isdir(versions) else ():
                if version == "Current":
                    continue
                # ld looks up a library that another one re-exports by its install name.
                if os.path.exists(os.path.join(versions, version, name)):
                    link(f"{path}/Versions/{version}/{name}")
                nested = f"{path}/Versions/{version}/Frameworks"
                if os.path.isdir(os.path.join(runtime_root, nested)):
                    link_frameworks(nested, _frameworks(os.path.join(runtime_root, nested)))
                    if os.path.isdir(os.path.join(dst_root, nested)):
                        link(f"{path}/Frameworks", os.path.join(dst_root, nested))

    _ensure_dir(os.path.join(dst_root, "usr/lib"))
    link_libraries("usr/lib")
    if os.path.lexists(os.path.join(runtime_root, "usr/lib", LIBSYSTEM)):
        for name in LIBSYSTEM_NAMES:
            link(f"usr/lib/lib{name}.dylib", f"usr/lib/{LIBSYSTEM}")
    frameworks = "System/Library/Frameworks"
    link_frameworks(
        frameworks,
        set(_frameworks(os.path.join(dst_root, frameworks)))
        | set(_frameworks(os.path.join(runtime_root, frameworks))),
    )


def _frameworks(directory):
    if not os.path.isdir(directory):
        return []
    return [name for name in os.listdir(directory) if name.endswith(".framework")]


def _module_maps(dst_root):
    """Give each framework that has a main header and no module map the usual one (clang's Modules documentation).

    Swift can import a C framework only as a module. The frameworks inside of a framework are its submodules, as in
    `import Carbon.HIToolbox`.
    """

    def module(folder, name, indent, inner=""):
        return (
            f"{indent}framework module {name} [extern_c] [system] {{\n"
            f'{indent}  umbrella header "{name}.h"\n{indent}  export *\n{indent}  module * {{ export * }}\n{inner}{indent}}}\n'
        )

    def submodules(folder):
        inside = os.path.join(folder, "Frameworks")
        text = ""
        for framework in sorted(_frameworks(inside)):
            name = framework[: -len(".framework")]
            path = os.path.join(inside, framework)
            headers = os.path.join(path, "Headers")
            if os.path.isdir(os.path.join(path, "Modules")):
                continue
            if os.path.isfile(os.path.join(headers, f"{name}.h")):
                text += module(path, name, "  ")
            elif os.path.isdir(headers) and any(header.endswith(".h") for header in os.listdir(headers)):
                text += (
                    f"  framework module {name} [extern_c] [system] {{\n"
                    f'    umbrella "."\n'
                    f"    export *\n"
                    f"    module * {{ export * }}\n"
                    f"  }}\n"
                )
        return text

    frameworks = os.path.join(dst_root, "System/Library/Frameworks")
    for framework in sorted(_frameworks(frameworks)):
        folder = os.path.join(frameworks, framework)
        name = framework[: -len(".framework")]
        path = os.path.join(folder, "Modules/module.modulemap")
        if os.path.isfile(os.path.join(folder, "Headers", f"{name}.h")) and not os.path.lexists(path):
            _ensure_dir(os.path.dirname(path))
            with open(path, "w") as output:
                output.write(module(folder, name, "", submodules(folder)))


# What matters in a header to find the instance variables of a class. Comments and strings may hold braces of their own.
TOKEN = re.compile(r"/\*.*?\*/|//[^\n]*|\"(?:[^\"\\\n]|\\.)*\"|'(?:[^'\\\n]|\\.)*'|@interface\b|\b(?:typedef|enum|struct|static)\b|[-+@;{}]", re.S)
CONDITION = re.compile(r"^[ \t]*#[ \t]*(if|endif)", re.M)


def _hide_instance_variables(text):
    """The header without the instance variables of its classes.

    They are Darling's own, and with the non-fragile ABI no client needs them. In the header they get in the way: a
    subclass may not have a variable of the same name, and cgo loads the types of all of them.
    """
    result, position = "", 0
    depth, start = 0, None  # the open braces of the block, and where it starts (0: after @interface and its names)
    for token in TOKEN.finditer(text):
        kind = token[0]
        if kind[0] in "/\"'":
            continue
        if not depth:
            if kind == "@interface":
                start = 0
            elif kind == "{" and start is not None:
                depth, start = 1, token.start()
            else:
                start = None
            continue
        depth += {"{": 1, "}": -1}.get(kind, 0)
        if not depth:
            block = text[start : token.end()]
            conditions = [match[1] for match in CONDITION.finditer(block)]
            if conditions.count("if") == conditions.count("endif"):
                result += text[position:start] + "\n" * block.count("\n")
                position = token.end()
            start = None
    return result + text[position:]


def _hide_framework_internals(dst_root):
    for folder, _, names in os.walk(os.path.join(dst_root, "System/Library/Frameworks")):
        for name in names:
            path = os.path.join(folder, name)
            if not name.endswith(".h") or os.path.islink(path):
                continue
            with open(path, encoding="utf-8", errors="surrogateescape") as source:
                text = source.read()
            public = _hide_instance_variables(text)
            if public != text:
                with open(path, "w", encoding="utf-8", errors="surrogateescape") as output:
                    output.write(public)


def _find_readtapi():
    override = os.environ.get("LLVM_READTAPI")
    names = [override] if override else []
    names += ["llvm-readtapi", "llvm-readtapi-21", "llvm-readtapi-20", "tapi"]
    for name in names:
        if name and os.path.isabs(name):
            if os.access(name, os.X_OK):
                return name
        elif name:
            path = shutil.which(name)
            if path:
                return path
    return None


def _install_tbd(dst_root):
    """Replace the links to libraries in usr/lib by text stubs, as in Apple's SDK.

    Zig reads only .tbd files, and ld64 warns about each library that has both.
    """

    readtapi = _find_readtapi()
    if readtapi is None:
        print("install-sdk: llvm-readtapi is needed to make the SDK's .tbd stubs (set LLVM_READTAPI)", file=sys.stderr)
        return False

    count = 0
    for relative in ("usr/lib", "usr/lib/system"):
        directory = os.path.join(dst_root, relative)
        for name in sorted(os.listdir(directory)) if os.path.isdir(directory) else ():
            library = os.path.join(directory, name)
            if not name.endswith(".dylib") or not os.path.islink(library) or not os.path.isfile(library):
                continue
            stub = library[: -len(".dylib")] + ".tbd"
            result = subprocess.run([readtapi, "-stubify", os.path.realpath(library), "--filetype=tbd-v4", "-o", stub],
                                    stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
            if result.returncode != 0:
                print(f"install-sdk: llvm-readtapi failed for {library}: {result.stderr.strip()}", file=sys.stderr)
                return False
            os.unlink(library)
            count += 1
    print(f"install-sdk: wrote {count} .tbd files", file=sys.stderr)
    return True


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dst", help="Destination MacOSX.sdk directory")
    parser.add_argument("src", help="Source MacOSX.sdk directory")
    parser.add_argument(
        "--exclude-prefix",
        action="append",
        default=[],
        help="Relative POSIX path prefix to exclude from src (repeatable)",
    )
    parser.add_argument(
        "--overlay",
        action="append",
        default=[],
        help="Overlay SDK directory (e.g. build output) laid over dst if it exists",
    )
    parser.add_argument(
        "--runtime-root",
        help="Root of the runtime whose libraries the SDK links to (relative links)",
    )
    parser.add_argument(
        "--cxx-headers",
        action="append",
        default=[],
        help="Directory with headers of the C++ library, for usr/include/c++/v1 (repeatable)",
    )
    parser.add_argument(
        "--tbd",
        action="store_true",
        help="Write .tbd linker stubs for the runtime's dylibs into the SDK",
    )
    args = parser.parse_args(argv)

    excludes = [p.strip("/") for p in args.exclude_prefix if p.strip("/")]
    stats = {"dangling": 0, "samples": []}

    if not os.path.isdir(args.src):
        print(f"error: source SDK directory does not exist: {args.src}", file=sys.stderr)
        return 1

    _install_tree(args.src, args.dst, excludes, stats)
    for overlay in args.overlay:
        if os.path.isdir(overlay):
            _install_tree(overlay, args.dst, [], stats)

    for headers in args.cxx_headers:
        _install_tree(headers, os.path.join(args.dst, "usr/include/c++/v1"), ["CMakeLists.txt"], stats)

    _module_maps(args.dst)
    _hide_framework_internals(args.dst)

    if args.runtime_root:
        dst_root = os.path.abspath(args.dst)
        _link_runtime(dst_root, os.path.abspath(args.runtime_root))
        if args.tbd and not _install_tbd(dst_root):
            return 1

    if stats["dangling"] > 0:
        samples = ", ".join(stats["samples"])
        print(
            f"install-sdk: skipped {stats['dangling']} dangling external symlink(s)"
            f" (sample: {samples})",
            file=sys.stderr,
        )
    return 0


if __name__ == "__main__":
    sys.exit(main())
