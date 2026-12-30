#!/usr/bin/env python3
"""Generate include/OpenGL/gl3.h and gl3ext.h from the headers of the Khronos OpenGL Registry.

usage: generate-gl3.py <OpenGL-Registry>/api/GL include/OpenGL exported-names.txt

gl3.h is OpenGL up to 4.1, the newest version of macOS, without what the core profile removed. gl3ext.h has the
extensions that Apple's OpenGL Capabilities Tables (https://developer.apple.com/opengl/OpenGL-Capabilities-Tables.pdf)
list for the core profile and that 4.1 does not contain. An extension with a function that the framework does not
export (exported-names.txt, one name per line) is left out.
"""
import re
import sys

registry, target, exports = sys.argv[1:]
NEWEST = (4, 1)
CORE_PROFILE_EXTENSIONS = """
GL_APPLE_client_storage GL_APPLE_container_object_shareable GL_APPLE_flush_render GL_APPLE_object_purgeable
GL_APPLE_rgb_422 GL_APPLE_row_bytes GL_APPLE_texture_range GL_ARB_ES2_compatibility GL_ARB_blend_func_extended
GL_ARB_draw_buffers_blend GL_ARB_draw_indirect GL_ARB_explicit_attrib_location GL_ARB_gpu_shader5
GL_ARB_gpu_shader_fp64 GL_ARB_instanced_arrays GL_ARB_internalformat_query GL_ARB_occlusion_query2
GL_ARB_sample_shading GL_ARB_sampler_objects GL_ARB_separate_shader_objects GL_ARB_shader_bit_encoding
GL_ARB_shader_subroutine GL_ARB_shading_language_include GL_ARB_tessellation_shader
GL_ARB_texture_buffer_object_rgb32 GL_ARB_texture_cube_map_array GL_ARB_texture_gather
GL_ARB_texture_query_lod GL_ARB_texture_rgb10_a2ui GL_ARB_texture_storage GL_ARB_texture_swizzle
GL_ARB_timer_query GL_ARB_transform_feedback2 GL_ARB_transform_feedback3 GL_ARB_vertex_type_2_10_10_10_rev
GL_ARB_viewport_array GL_ATI_texture_mirror_once GL_EXT_debug_label GL_EXT_debug_marker
GL_EXT_depth_bounds_test GL_EXT_framebuffer_multisample_blit_scaled GL_EXT_texture_compression_s3tc
GL_EXT_texture_filter_anisotropic GL_EXT_texture_mirror_clamp GL_EXT_texture_sRGB_decode GL_NV_texture_barrier
""".split()

core = open(f'{registry}/glcorearb.h').read()
extensions = open(f'{registry}/glext.h').read()
exported = set(open(exports).read().split())
notice = re.search(r'/\*\n\*\* Copyright.*?\*/\n', core, re.S).group(0)


def block(text, name):
    found = re.search(rf'^#ifndef {name}\n.*?^#endif /\* {name} \*/\n', text, re.S | re.M)
    return found and found.group(0)


def finish(text):
    return text.replace('#include <KHR/khrplatform.h>', '#include <OpenGL/internal/khrplatform.h>')


HEAD = """#ifndef {guard}
#define {guard} 1

{notice}
/* Written by gen/generate-gl3.py; {what} */

"""
TAIL = """
#ifdef __cplusplus
}
#endif

#endif /* {guard} */
"""
PROTOTYPES = """#ifdef __cplusplus
extern "C" {
#endif

#ifndef APIENTRY
#define APIENTRY
#endif
#ifndef APIENTRYP
#define APIENTRYP APIENTRY *
#endif
#ifndef GLAPI
#define GLAPI extern
#endif

/* The functions are declared, unless the program asks for the types of pointers to them only. */
#if !defined(GL_GLEXT_FUNCTION_POINTERS) && !defined(GL_GLEXT_PROTOTYPES)
#define GL_GLEXT_PROTOTYPES 1
#endif

"""

versions = [m for m in re.findall(r'^#ifndef (GL_VERSION_(\d)_(\d))$', core, re.M) if (int(m[1]), int(m[2])) <= NEWEST]
body = ''.join(block(core, name) + '\n' for name, _, _ in versions)
# the basic types are those of gltypes.h, so that both gl.h and gl3.h can follow OpenGL.h
basic = {'GLvoid', 'GLenum', 'GLfloat', 'GLint', 'GLsizei', 'GLbitfield', 'GLdouble', 'GLuint', 'GLboolean', 'GLubyte',
         'GLbyte', 'GLshort', 'GLushort'}
body = re.sub(r'^typedef [\w ]+ (\w+);\n', lambda m: '' if m.group(1) in basic else m.group(0), body, flags=re.M)
with open(f'{target}/gl3.h', 'w') as f:
    f.write(HEAD.format(guard='__gl3_h_', notice=notice, what='OpenGL up to %d.%d, core profile' % NEWEST)
            + '#include <OpenGL/gltypes.h>\n\n' + PROTOTYPES + finish(body).rstrip('\n') + '\n' + TAIL.replace('{guard}', '__gl3_h_'))

in_core = body
out = ''
for name in CORE_PROFILE_EXTENSIONS:
    text = block(core, name) or block(extensions, name)
    if not text:
        print('not in the registry:', name)
        continue
    missing = [x for x in re.findall(r'APIENTRY (gl\w+) \(', text) if x not in exported]
    if missing:
        print('not exported:', name, *missing)
        continue
    out += text + '\n'
with open(f'{target}/gl3ext.h', 'w') as f:
    f.write(HEAD.format(guard='__gl3ext_h_', notice=notice, what='extensions of the core profile')
            + '#include <OpenGL/gl3.h>\n\n' + PROTOTYPES + out.rstrip('\n') + '\n' + TAIL.replace('{guard}', '__gl3ext_h_'))
