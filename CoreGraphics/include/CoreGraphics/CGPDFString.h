#ifndef COREGRAPHICS_CGPDFSTRING_H
#define COREGRAPHICS_CGPDFSTRING_H

#include <CoreFoundation/CFDate.h>
#include <CoreFoundation/CFString.h>
#include <CoreGraphics/CoreGraphicsExport.h>
#include <stddef.h>

CF_IMPLICIT_BRIDGING_ENABLED

typedef struct CGPDFString *CGPDFStringRef;

COREGRAPHICS_EXPORT CFStringRef CGPDFStringCopyTextString(CGPDFStringRef string) CF_RETURNS_RETAINED;
COREGRAPHICS_EXPORT CFDateRef CGPDFStringCopyDate(CGPDFStringRef string) CF_RETURNS_RETAINED;
COREGRAPHICS_EXPORT size_t CGPDFStringGetLength(CGPDFStringRef string);
COREGRAPHICS_EXPORT const unsigned char *CGPDFStringGetBytePtr(CGPDFStringRef string);

CF_IMPLICIT_BRIDGING_DISABLED

#endif
