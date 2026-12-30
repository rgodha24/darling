#!/usr/bin/env python3
"""Exercise tools/install-sdk.py and the CMake install(CODE) flow without a Darling build."""
import os
from pathlib import Path
import stat
import subprocess
import sys
import tempfile
import unittest

REPO = Path(__file__).resolve().parents[1]
SCRIPT = REPO / 'tools/install-sdk.py'
SYMLINK_MODULE = REPO / 'cmake/InstallSymlink.cmake'


class InstallSDKTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix='darling-sdk-')
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.ext = self.root / 'external'
        self.src = self.root / 'src_sdk'
        self.overlay = self.root / 'build_sdk'
        self.dst = self.root / 'dst_sdk'
        self.ext.mkdir()
        self.src.mkdir()
        self.overlay.mkdir()

        # Internal framework layout with relative symlinks
        ver_a = self.src / 'System/Library/Frameworks/Foo.framework/Versions/A/Headers'
        ver_a.mkdir(parents=True)
        (ver_a / 'Foo.h').write_text('// in-tree\n')
        os.symlink('A', self.src / 'System/Library/Frameworks/Foo.framework/Versions/Current')
        os.symlink('Versions/Current/Headers', self.src / 'System/Library/Frameworks/Foo.framework/Headers')

        # External file and directory symlinks
        (self.ext / 'ext.h').write_text('// external file\n')
        ext_dir = self.ext / 'ext_dir'
        ext_dir.mkdir()
        (ext_dir / 'sub.h').write_text('// external dir file\n')
        (ext_dir / 'tool').write_text('#!/bin/sh\n')
        os.chmod(ext_dir / 'tool', 0o755)

        inc = self.src / 'usr/include'
        inc.mkdir(parents=True)
        os.symlink(os.path.relpath(self.ext / 'ext.h', inc), inc / 'ext.h')
        os.symlink(os.path.relpath(ext_dir, inc), inc / 'ext_dir')
        os.symlink('../../../missing_submodule/missing.h', inc / 'missing.h')

        # Excluded usr/lib with stale dylib and broken build symlink
        usr_lib = self.src / 'usr/lib'
        usr_lib.mkdir(parents=True)
        (usr_lib / 'stale.dylib').write_text('stale')
        os.symlink('../../../build/src/libSystem.dylib', usr_lib / 'libSystem.dylib')

        # Build overlay overrides an existing header and adds a generated one
        ov_inc = self.overlay / 'usr/include'
        ov_inc.mkdir(parents=True)
        (ov_inc / 'ext.h').write_text('// generated overlay\n')
        (ov_inc / 'gen.h').write_text('// brand new\n')

    def run_script(self, *args, umask_val=None):
        def preexec():
            if umask_val is not None:
                os.umask(umask_val)
        return subprocess.run(
            [sys.executable, str(SCRIPT), *args],
            text=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            preexec_fn=preexec if umask_val is not None else None,
        )

    def test_preserves_internal_symlinks_and_dereferences_external(self):
        res = self.run_script(
            str(self.dst), str(self.src),
            '--exclude-prefix', 'usr/lib',
            '--overlay', str(self.overlay),
            umask_val=0o077,
        )
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertIn('skipped 1 dangling external symlink', res.stderr)

        fw = self.dst / 'System/Library/Frameworks/Foo.framework'
        self.assertTrue((fw / 'Versions/Current').is_symlink())
        self.assertEqual(os.readlink(fw / 'Versions/Current'), 'A')
        self.assertTrue((fw / 'Headers').is_symlink())
        self.assertEqual(os.readlink(fw / 'Headers'), 'Versions/Current/Headers')

        ext_h = self.dst / 'usr/include/ext.h'
        self.assertFalse(ext_h.is_symlink())
        self.assertEqual(ext_h.read_text(), '// generated overlay\n')
        self.assertEqual((self.dst / 'usr/include/gen.h').read_text(), '// brand new\n')

        sub_h = self.dst / 'usr/include/ext_dir/sub.h'
        tool = self.dst / 'usr/include/ext_dir/tool'
        self.assertFalse((self.dst / 'usr/include/ext_dir').is_symlink())
        self.assertEqual(sub_h.read_text(), '// external dir file\n')
        self.assertEqual(stat.S_IMODE(sub_h.stat().st_mode), 0o644)
        self.assertEqual(stat.S_IMODE(tool.stat().st_mode), 0o755)
        self.assertEqual(stat.S_IMODE((self.dst / 'usr/include').stat().st_mode), 0o755)

        self.assertFalse((self.dst / 'usr/lib').exists())
        self.assertFalse(os.path.lexists(self.dst / 'usr/include/missing.h'))

    def test_reinstall_replaces_existing_symlink_without_write_through(self):
        victim = self.root / 'victim.h'
        victim.write_text('keep intact\n')
        (self.dst / 'usr/include').mkdir(parents=True)
        os.symlink(str(victim), self.dst / 'usr/include/ext.h')

        res = self.run_script(
            str(self.dst), str(self.src),
            '--exclude-prefix', 'usr/lib',
            '--overlay', str(self.overlay),
        )
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertFalse((self.dst / 'usr/include/ext.h').is_symlink())
        self.assertEqual((self.dst / 'usr/include/ext.h').read_text(), '// generated overlay\n')
        self.assertEqual(victim.read_text(), 'keep intact\n')

    def test_missing_source_fails_fatally(self):
        res = self.run_script(str(self.dst), str(self.root / 'does_not_exist'))
        self.assertNotEqual(res.returncode, 0)

    def test_file_colliding_with_directory_fails_fatally(self):
        (self.dst / 'usr/include/ext.h').mkdir(parents=True)
        res = self.run_script(str(self.dst), str(self.src), '--exclude-prefix', 'usr/lib')
        self.assertNotEqual(res.returncode, 0)

    def test_cmake_install_with_spaces_in_destdir(self):
        stage = self.root / 'stage with spaces'
        prefix = self.root / 'prefix with spaces'
        proj = self.root / 'cmake_proj'
        build = self.root / 'cmake_build'
        proj.mkdir()
        sdks = f"{prefix}/libexec/darling/Library/Developer/CommandLineTools/SDKs"
        (proj / 'CMakeLists.txt').write_text(f'''cmake_minimum_required(VERSION 3.13)
project(sdk_fixture NONE)
include("{SYMLINK_MODULE}")
set(_sdk_code [=[
    set(_sdk_dst "$ENV{{DESTDIR}}{sdks}/MacOSX.sdk")
    execute_process(
        COMMAND "{sys.executable}" "{SCRIPT}"
            "${{_sdk_dst}}" "{self.src}"
            --exclude-prefix usr/lib
            --overlay "{self.overlay}"
        RESULT_VARIABLE _sdk_rc)
    if(NOT _sdk_rc STREQUAL "0")
        message(FATAL_ERROR "sdk install failed: ${{_sdk_rc}}")
    endif()
]=])
string(CONFIGURE "${{_sdk_code}}" _sdk_code @ONLY)
install(CODE "${{_sdk_code}}")
InstallSymlink("MacOSX.sdk" "{sdks}/MacOSX13.5.sdk")
''')
        cfg = subprocess.run(
            ['cmake', '-S', str(proj), '-B', str(build), f'-DCMAKE_INSTALL_PREFIX={prefix}'],
            text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        )
        self.assertEqual(cfg.returncode, 0, cfg.stdout)
        env = dict(os.environ, DESTDIR=str(stage))
        inst = subprocess.run(
            ['cmake', '-P', str(build / 'cmake_install.cmake')],
            env=env, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        )
        self.assertEqual(inst.returncode, 0, inst.stdout)
        dest_sdks = stage / sdks.lstrip('/')
        self.assertEqual(os.readlink(dest_sdks / 'MacOSX13.5.sdk'), 'MacOSX.sdk')
        self.assertEqual((dest_sdks / 'MacOSX.sdk/usr/include/ext.h').read_text(), '// generated overlay\n')
        self.assertFalse((dest_sdks / 'MacOSX.sdk/usr/lib').exists())

    def test_links_to_the_runtime_libraries(self):
        runtime = self.root / 'prefix'
        dst = runtime / 'Library/SDKs/MacOSX.sdk'
        binary = runtime / 'System/Library/Frameworks/Foo.framework/Foo'
        binary.parent.mkdir(parents=True)
        binary.write_text('foo')
        (runtime / 'usr/lib').mkdir(parents=True)
        (runtime / 'usr/lib/libSystem.B.dylib').write_text('system')
        (runtime / 'usr/lib/libz.dylib').write_text('z')
        command = [sys.executable, str(SCRIPT), str(dst), str(self.src), '--exclude-prefix', 'usr/lib',
                   '--runtime-root', str(runtime)]
        for _ in range(2):  # installing again keeps them
            subprocess.run(command, check=True, stderr=subprocess.DEVNULL)
            self.assertEqual(os.readlink(dst / 'usr/lib/libz.dylib'), '../../../../../usr/lib/libz.dylib')
            for name in ('libSystem.B', 'libSystem', 'libc', 'libm', 'libpthread'):
                self.assertEqual((dst / f'usr/lib/{name}.dylib').read_text(), 'system')
            self.assertFalse((runtime / 'usr/lib/libSystem.dylib').exists())
            self.assertEqual((dst / 'System/Library/Frameworks/Foo.framework/Foo').read_text(), 'foo')
            self.assertTrue((dst / 'System/Library/Frameworks/Foo.framework/Headers/Foo.h').is_file())

    def test_tbd_replaces_the_links(self):
        runtime = Path(self.tmp.name) / 'runtime'
        (runtime / 'usr/lib/system').mkdir(parents=True)
        (runtime / 'usr/lib/libz.1.dylib').write_text('z')
        (runtime / 'usr/lib/libz.dylib').symlink_to('libz.1.dylib')
        (runtime / 'usr/lib/libSystem.B.dylib').write_text('system')
        (runtime / 'usr/lib/system/libsystem_c.dylib').write_text('c')
        tool = Path(self.tmp.name) / 'readtapi'
        tool.write_text('#!/bin/sh\ncp "$2" "$5"\n')
        tool.chmod(0o755)
        os.environ['LLVM_READTAPI'] = str(tool)
        self.addCleanup(os.environ.pop, 'LLVM_READTAPI')
        result = self.run_script(str(self.dst), str(self.src), '--exclude-prefix', 'usr/lib', '--runtime-root', str(runtime), '--tbd')
        self.assertEqual(result.returncode, 0, result.stderr)
        lib = self.dst / 'usr/lib'
        self.assertEqual({name: (lib / name).read_text() for name in ('libz.tbd', 'libz.1.tbd', 'libSystem.tbd', 'libc.tbd', 'system/libsystem_c.tbd')},
                         {'libz.tbd': 'z', 'libz.1.tbd': 'z', 'libSystem.tbd': 'system', 'libc.tbd': 'system', 'system/libsystem_c.tbd': 'c'})
        self.assertEqual(list(lib.rglob('*.dylib')), [])

    def test_module_maps_for_frameworks_without_one(self):
        frameworks = self.src / 'System/Library/Frameworks'
        inner = frameworks / 'Foo.framework/Frameworks/Inner.framework/Headers'
        inner.mkdir(parents=True)
        (inner / 'Inner.h').write_text('')
        own = frameworks / 'Own.framework'
        (own / 'Headers').mkdir(parents=True)
        (own / 'Headers/Own.h').write_text('')
        (own / 'Modules').mkdir()
        (own / 'Modules/module.modulemap').write_text('own')
        (frameworks / 'NoMain.framework/Headers').mkdir(parents=True)
        self.assertEqual(self.run_script(str(self.dst), str(self.src)).returncode, 0)
        frameworks = self.dst / 'System/Library/Frameworks'
        text = (frameworks / 'Foo.framework/Modules/module.modulemap').read_text()
        self.assertIn('framework module Foo ', text)
        self.assertIn('  framework module Inner ', text)
        self.assertEqual((frameworks / 'Own.framework/Modules/module.modulemap').read_text(), 'own')
        self.assertFalse((frameworks / 'NoMain.framework/Modules').exists())

    def test_hides_instance_variables(self):
        header = 'System/Library/Frameworks/Foo.framework/Headers/Foo.h'
        (self.src / header).write_text('''@interface Foo<__covariant T> : NSObject <A, B> /* { */
{
    @public id _x; // }
#if X
    struct { int a; } _s;
#endif
}
@property int x;
- (void) run: (void (^)(void)) block;
@end
@interface Bar : Foo
typedef enum { One } Two;
- (int) one;
@end
static inline int two(void) { return 2; }
@interface Bar () { int _y; }
@end
@interface Half {
#if X
}
#else
}
#endif
@end
''')
        self.assertEqual(self.run_script(str(self.dst), str(self.src)).returncode, 0)
        self.assertEqual((self.dst / header).read_text(), '''@interface Foo<__covariant T> : NSObject <A, B> /* { */






@property int x;
- (void) run: (void (^)(void)) block;
@end
@interface Bar : Foo
typedef enum { One } Two;
- (int) one;
@end
static inline int two(void) { return 2; }
@interface Bar () 
@end
@interface Half {
#if X
}
#else
}
#endif
@end
''')


if __name__ == '__main__':
    unittest.main()
