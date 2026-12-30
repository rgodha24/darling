/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
the Software, and to permit persons to whom the Software is furnished to do so,
subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/AppKitExport.h>
#import <AppKit/AppKitIvarLayout.h>
#import <Foundation/NSGeometry.h>
#import <Foundation/NSMapTable.h>
#import <Foundation/NSObject.h>

@class NSString, NSAttributedString;

APPKIT_EXPORT NSNotificationName const NSContextHelpModeDidActivateNotification;
APPKIT_EXPORT NSNotificationName const NSContextHelpModeDidDeactivateNotification;

APPKIT_EXPORT NSString *const NSHelpManagerSystemBook;

@interface NSHelpManager : NSObject {
    NSMapTable *_objectToText;
    NS_LEGACY_IVAR_PAD(_NSHelpManagerReserved, 24)
}

@property(class, readonly, retain, nonnull) NSHelpManager *sharedHelpManager;

@property (class, getter=isContextHelpModeActive) BOOL contextHelpModeActive;

- (NSAttributedString *) contextHelpForObject: object;
- (void) setContextHelp: (NSAttributedString *) text forObject: object;
- (void) removeContextHelpForObject: object;

- (void) showContextHelpForObject: object locationHint: (NSPoint) hintPoint;

- (void) findString: (nonnull NSString *) string inBook: (nullable NSString *) bookName;
- (void) openHelpAnchor: (nonnull NSString *) anchor inBook: (nullable NSString *) bookName;

@end
