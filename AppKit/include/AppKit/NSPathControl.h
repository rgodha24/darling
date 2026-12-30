#import <AppKit/NSControl.h>
#import <AppKit/NSDragging.h>
#import <AppKit/AppKitIvarLayout.h>
#import <AppKit/NSPathCell.h>

@class NSPathControlItem;
@class NSPathComponentCell;
@class NSPathControl;
@class NSOpenPanel;

@protocol NSPathControlDelegate <NSObject>

@optional

- (BOOL) pathControl: (nonnull NSPathControl *) pathControl
          acceptDrop: (nonnull id<NSDraggingInfo>) info;
- (BOOL) pathControl: (nonnull NSPathControl *) pathControl
        shouldDragPathComponentCell: (nonnull NSPathComponentCell *) pathComponentCell
                     withPasteboard: (nonnull NSPasteboard *) pasteboard;
- (BOOL) pathControl: (nonnull NSPathControl *) pathControl
        shouldDragItem: (nonnull NSPathControlItem *) pathItem
        withPasteboard: (nonnull NSPasteboard *) pasteboard;
- (NSDragOperation) pathControl: (nonnull NSPathControl *) pathControl
                   validateDrop: (nonnull id<NSDraggingInfo>) info;

- (void) pathControl: (nonnull NSPathControl *) pathControl
        willDisplayOpenPanel: (nonnull NSOpenPanel *) openPanel;
- (void) pathControl: (nonnull NSPathControl *) pathControl
        willPopUpMenu: (nonnull NSMenu *) menu;

@end

#define _NS_SIDE_NSPathControl 0, 1,
@interface NSPathControl : NSControl {
    NS_LEGACY_IVAR_PAD(_NSPathControlReserved, 20)
    NS_EXTRA_IVARS_BEGIN(NSPathControl)
        id _delegate;
    NS_SIDE_IVARS_END(NSPathControl)
}

@property (nonatomic) NSPathStyle pathStyle;

@property (nonatomic, retain, nullable) NSColor *backgroundColor;

- (nullable NSPathComponentCell *) clickedPathComponentCell;
- (nonnull NSArray<NSPathComponentCell *> *) pathComponentCells;
- (void) setPathComponentCells: (nonnull NSArray<NSPathComponentCell *> *) cells;

@property (nonatomic, nullable) SEL doubleAction;

@property (nonatomic, copy, nullable) NSURL *URL;

@property (nonatomic, assign, nullable) id<NSPathControlDelegate> delegate;

- (void) setDraggingSourceOperationMask: (NSDragOperation) mask
                               forLocal: (BOOL) isLocal;

@property (nonatomic, retain, nullable) NSMenu *menu;

@end