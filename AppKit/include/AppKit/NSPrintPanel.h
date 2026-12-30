#import <AppKit/AppKitExport.h>
#import <Foundation/NSObject.h>
#import <AppKit/AppKitIvarLayout.h>

#import <Foundation/NSArray.h>

@class NSArray, NSMutableArray, NSMutableDictionary, NSViewController, NSPrintInfo, NSWindow;

typedef NS_OPTIONS(NSInteger, NSPrintPanelOptions) {

    NSPrintPanelShowsCopies = 1 << 0,
    NSPrintPanelShowsPageRange = 1 << 1,
    NSPrintPanelShowsPaperSize = 1 << 2,
    NSPrintPanelShowsOrientation = 1 << 3,
    NSPrintPanelShowsScaling = 1 << 4,
    NSPrintPanelShowsPrintSelection = 1 << 5,
    NSPrintPanelShowsPageSetupAccessory = 1 << 8,
    NSPrintPanelShowsPreview = 1 << 17
};

typedef NS_ENUM(NSInteger, NSPrintPanelResult) {
    NSPrintPanelResultCancelled = 0,
    NSPrintPanelResultPrinted,
};

typedef NSString *NSPrintPanelJobStyleHint NS_TYPED_ENUM;

APPKIT_EXPORT NSPrintPanelJobStyleHint const NSPrintPhotoJobStyleHint;
APPKIT_EXPORT NSPrintPanelJobStyleHint const NSPrintAllPresetsJobStyleHint;
APPKIT_EXPORT NSPrintPanelJobStyleHint const NSPrintNoPresetsJobStyleHint;

@interface NSPrintPanel : NSObject {
    NSMutableDictionary *_attributes;
    NSInteger _options;
    NSMutableArray *_accessoryControllers;
    NS_LEGACY_IVAR_PAD(_NSPrintPanelReserved, 232)
}

+ (NSPrintPanel *) printPanel;

@property (nonatomic) NSPrintPanelOptions options;

- (int) runModal;
- (int) runModalWithPrintInfo: (nonnull NSPrintInfo *) printInfo;
- (void) beginSheetWithPrintInfo: (nonnull NSPrintInfo *) printInfo
                  modalForWindow: (nonnull NSWindow *) docWindow
                        delegate: (nullable id) delegate
                  didEndSelector: (nullable SEL) didEndSelector
                     contextInfo: (void *) contextInfo;

- (void) updateFromPrintInfo;
- (void) finalWritePrintInfo;

// Stored only: the print panel doesn't show accessory views.
@property (nonatomic, readonly, copy, nonnull) NSArray<NSViewController *> *accessoryControllers;
- (void) addAccessoryController: (nonnull NSViewController *) controller;
- (void) removeAccessoryController: (nonnull NSViewController *) controller;

@end

@protocol NSPrintPanelAccessorizing

// TODO

@end

typedef NSString *NSPrintPanelAccessorySummaryKey NS_TYPED_ENUM;
APPKIT_EXPORT NSPrintPanelAccessorySummaryKey const NSPrintPanelAccessorySummaryItemNameKey;
APPKIT_EXPORT NSPrintPanelAccessorySummaryKey const NSPrintPanelAccessorySummaryItemDescriptionKey;
