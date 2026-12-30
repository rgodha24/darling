#import <AppKit/NSActionCell.h>
#import <AppKit/NSSavePanel.h>
#import <AppKit/AppKitIvarLayout.h>

@protocol NSPathCellDelegate;

@class NSPathComponentCell, NSURL, NSColor;

typedef NS_ENUM(NSInteger, NSPathStyle) {
    NSPathStyleStandard,
    NSPathStyleNavigationBar,
    NSPathStylePopUp,
};

@interface NSPathCell : NSActionCell /* < NSOpenSavePanelDelegate > */ {
    NSURL *_URL;
    NSPathStyle _pathStyle;
    SEL _doubleAction;
    NSArray *_pathComponentCells;
    NSPathComponentCell *_clickPathComponentCell;
    id _delegate;
    NSColor *_backgroundColor;
    NSArray *_allowedTypes;
    id _placeholder;
    NS_LEGACY_IVAR_PAD(_NSPathCellReserved, 32)
}

- (void) mouseEntered: (nonnull NSEvent *) event
            withFrame: (NSRect) frame
               inView: (nonnull NSView *) view;
- (void) mouseExited: (nonnull NSEvent *) event
           withFrame: (NSRect) frame
              inView: (nonnull NSView *) view;

@property (nonatomic, copy, nullable) NSArray<NSString *> *allowedTypes;

@property (nonatomic) NSPathStyle pathStyle;

- (id) objectValue;
- (void) setObjectValue: (nullable id<NSCopying>) obj;

@property (nonatomic, copy, nullable) NSAttributedString *placeholderAttributedString;
@property (nonatomic, copy, nullable) NSString *placeholderString;
@property (nonatomic, retain, nullable) NSColor *backgroundColor;

@property (class, nonatomic, readonly, nonnull) Class pathComponentCellClass;
- (NSRect) rectOfPathComponentCell: (nonnull NSPathComponentCell *) cell
                         withFrame: (NSRect) frame
                            inView: (nonnull NSView *) view;
- (nullable NSPathComponentCell *) pathComponentCellAtPoint: (NSPoint) point
                                         withFrame: (NSRect) frame
                                            inView: (nonnull NSView *) view;
@property (nonatomic, readonly, retain, nullable) NSPathComponentCell *clickedPathComponentCell;
@property (nonatomic, copy, nonnull) NSArray<NSPathComponentCell *> *pathComponentCells;

@property (nonatomic, nullable) SEL doubleAction;

@property (nonatomic, copy, nullable) NSURL *URL;

@property (nonatomic, assign, nullable) id<NSPathCellDelegate> delegate;

@end

@protocol NSPathCellDelegate <NSObject>

// TODO

@end
