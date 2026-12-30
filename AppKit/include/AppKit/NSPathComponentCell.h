#import <AppKit/NSTextFieldCell.h>

@interface NSPathComponentCell : NSTextFieldCell {
    NSURL *_URL;
    NS_LEGACY_IVAR_PAD(_NSPathComponentCellReserved, 24)
}

@property (nonatomic, copy, nullable) NSURL *URL;

@end
