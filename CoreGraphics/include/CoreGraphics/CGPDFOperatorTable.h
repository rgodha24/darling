#ifndef COREGRAPHICS_CGPDFOPERATORTABLE_H
#define COREGRAPHICS_CGPDFOPERATORTABLE_H

typedef struct CGPDFOperatorTable *CGPDFOperatorTableRef;

// Each header declares its own reference type before including the other, so the two
// headers can be included in any order.
#include <CoreGraphics/CGPDFScanner.h>
#include <CoreGraphics/CoreGraphicsExport.h>

CF_IMPLICIT_BRIDGING_ENABLED

// Called by a scanner when it reaches an operator the table has a callback for. The callback
// reads the operator's operands from the scanner and gets the info pointer given to
// CGPDFScannerCreate.
typedef void (*CGPDFOperatorCallback)(CGPDFScannerRef scanner, void *info);

COREGRAPHICS_EXPORT CGPDFOperatorTableRef CGPDFOperatorTableCreate(void);
COREGRAPHICS_EXPORT CGPDFOperatorTableRef CGPDFOperatorTableRetain(CGPDFOperatorTableRef table);
COREGRAPHICS_EXPORT void CGPDFOperatorTableRelease(CGPDFOperatorTableRef table);
COREGRAPHICS_EXPORT void CGPDFOperatorTableSetCallback(CGPDFOperatorTableRef table, const char *name, CGPDFOperatorCallback callback);

CF_IMPLICIT_BRIDGING_DISABLED

#endif // COREGRAPHICS_CGPDFOPERATORTABLE_H
