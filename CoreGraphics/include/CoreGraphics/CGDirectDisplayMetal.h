#import <CoreGraphics/CGDirectDisplay.h>

#ifdef __OBJC__
@protocol MTLDevice;

// The device that drives the display, or nil when there is no such display.
COREGRAPHICS_EXPORT id<MTLDevice>
CGDirectDisplayCopyCurrentMetalDevice(CGDirectDisplayID display)
        __attribute__((ns_returns_retained));
#endif
