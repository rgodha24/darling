project(GLUT)

set(DYLIB_COMPAT_VERSION "1.0.0")
set(DYLIB_CURRENT_VERSION "1.0.0")
set(FRAMEWORK_VERSION "A")

set(GLUT_SOURCE ${CMAKE_SOURCE_DIR}/src/external/glut)

remove_sdk_framework(GLUT
)

generate_sdk_framework(GLUT
    VERSION ${FRAMEWORK_VERSION}
    HEADER "include/GLUT"
)

include_directories(
    private-include
    ${GLUT_SOURCE}
    ${GLUT_SOURCE}/glsmap
    ${GLUT_SOURCE}/gle
)

add_framework(GLUT
    FAT
    CURRENT_VERSION
    VERSION ${FRAMEWORK_VERSION}

    SOURCES
        ${GLUT_SOURCE}/glut_8x13.c
        ${GLUT_SOURCE}/glut_9x15.c
        ${GLUT_SOURCE}/glut_bitmap.c
        ${GLUT_SOURCE}/glut_bwidth.c
        ${GLUT_SOURCE}/glut_cindex.c
        ${GLUT_SOURCE}/glut_ext.c
        ${GLUT_SOURCE}/glut_hel10.c
        ${GLUT_SOURCE}/glut_hel12.c
        ${GLUT_SOURCE}/glut_hel18.c
        ${GLUT_SOURCE}/glut_mroman.c
        ${GLUT_SOURCE}/glut_roman.c
        ${GLUT_SOURCE}/glut_shapes.c
        ${GLUT_SOURCE}/glut_stroke.c
        ${GLUT_SOURCE}/glut_swidth.c
        ${GLUT_SOURCE}/glut_teapot.c
        ${GLUT_SOURCE}/glut_tr10.c
        ${GLUT_SOURCE}/glut_tr24.c
        ${GLUT_SOURCE}/glut_vidresize.c
        ${GLUT_SOURCE}/HID_Config_Utilities.c
        ${GLUT_SOURCE}/HID_Error_Handler.c
        ${GLUT_SOURCE}/HID_Name_Lookup.c
        ${GLUT_SOURCE}/HID_Queue_Utilities.c
        ${GLUT_SOURCE}/HID_Utilities.c
        ${GLUT_SOURCE}/stub.c
        ${GLUT_SOURCE}/GLUTApplication.m
        ${GLUT_SOURCE}/GLUTClipboardController.m
        ${GLUT_SOURCE}/GLUTMenuItem.m
        ${GLUT_SOURCE}/GLUTMenu.m
        ${GLUT_SOURCE}/GLUTPreferencesController.m
        ${GLUT_SOURCE}/GLUTView.m
        ${GLUT_SOURCE}/GLUTWindow.m
        ${GLUT_SOURCE}/macx_cursor.m
        ${GLUT_SOURCE}/macx_dials.m
        ${GLUT_SOURCE}/macx_dstr.m
        ${GLUT_SOURCE}/macx_event.m
        ${GLUT_SOURCE}/macx_fortran.m
        ${GLUT_SOURCE}/macx_gamemode.m
        ${GLUT_SOURCE}/macx_get.m
        ${GLUT_SOURCE}/macx_init.m
        ${GLUT_SOURCE}/macx_input.m
        ${GLUT_SOURCE}/macx_joy.m
        ${GLUT_SOURCE}/macx_key.m
        ${GLUT_SOURCE}/macx_menu.m
        ${GLUT_SOURCE}/macx_modifier.m
        ${GLUT_SOURCE}/macx_overlay.m
        ${GLUT_SOURCE}/macx_space.m
        ${GLUT_SOURCE}/macx_swap.m
        ${GLUT_SOURCE}/macx_tablet.m
        ${GLUT_SOURCE}/macx_util.m
        ${GLUT_SOURCE}/macx_warp.m
        ${GLUT_SOURCE}/macx_win.m
        ${GLUT_SOURCE}/glsmap/smap_buildsmap.c
        ${GLUT_SOURCE}/glsmap/smap_context.c
        ${GLUT_SOURCE}/glsmap/smap_create.c
        ${GLUT_SOURCE}/glsmap/smap_destroy.c
        ${GLUT_SOURCE}/glsmap/smap_drawmesh.c
        ${GLUT_SOURCE}/glsmap/smap_flag.c
        ${GLUT_SOURCE}/glsmap/smap_get.c
        ${GLUT_SOURCE}/glsmap/smap_getfunc.c
        ${GLUT_SOURCE}/glsmap/smap_gettexdim.c
        ${GLUT_SOURCE}/glsmap/smap_gettexobj.c
        ${GLUT_SOURCE}/glsmap/smap_getvec.c
        ${GLUT_SOURCE}/glsmap/smap_makemesh.c
        ${GLUT_SOURCE}/glsmap/smap_nearfar.c
        ${GLUT_SOURCE}/glsmap/smap_origin.c
        ${GLUT_SOURCE}/glsmap/smap_render.c
        ${GLUT_SOURCE}/glsmap/smap_rvec2st.c
        ${GLUT_SOURCE}/glsmap/smap_set.c
        ${GLUT_SOURCE}/glsmap/smap_setfunc.c
        ${GLUT_SOURCE}/glsmap/smap_setvec.c
        ${GLUT_SOURCE}/glsmap/smap_texdim.c
        ${GLUT_SOURCE}/glsmap/smap_texobj.c
        ${GLUT_SOURCE}/gle/ex_angle.c
        ${GLUT_SOURCE}/gle/ex_cut_round.c
        ${GLUT_SOURCE}/gle/ex_raw.c
        ${GLUT_SOURCE}/gle/extrude.c
        ${GLUT_SOURCE}/gle/intersect.c
        ${GLUT_SOURCE}/gle/rotate.c
        ${GLUT_SOURCE}/gle/rot_prince.c
        ${GLUT_SOURCE}/gle/round_cap.c
        ${GLUT_SOURCE}/gle/segment.c
        ${GLUT_SOURCE}/gle/texgen.c
        ${GLUT_SOURCE}/gle/urotate.c
        ${GLUT_SOURCE}/gle/view.c

    DEPENDENCIES
        system
        objc
        Foundation
        OpenGL
        AppKit
        CoreGraphics
        IOKit
        QTKit
)
