#import <AppKit/AppKitExport.h>
#import <AppKit/AppKitIvarLayout.h>
#import <AppKit/NSControl.h>
#import <Foundation/NSString.h>

APPKIT_EXPORT NSNotificationName const NSRuleEditorRowsDidChangeNotification;

typedef NS_ENUM(NSUInteger, NSRuleEditorNestingMode) {
    NSRuleEditorNestingModeSingle,
    NSRuleEditorNestingModeList,
    NSRuleEditorNestingModeCompound,
    NSRuleEditorNestingModeSimple,
};

typedef NS_ENUM(NSUInteger, NSRuleEditorRowType) {
    NSRuleEditorRowTypeSimple,
    NSRuleEditorRowTypeCompound,
};

@protocol NSRuleEditorDelegate;
@class NSArray, NSIndexSet, NSMutableArray, NSPredicate;

@interface NSRuleEditor : NSControl <NSCoding> {
    NS_LEGACY_IVAR_PAD(_NSRuleEditorReserved, 108)
    NS_EXTRA_IVARS_BEGIN(NSRuleEditor)
    NSMutableArray *_rows;
    NSUInteger _nestingModePlusOne;
    CGFloat _rowHeight;
    BOOL _notEditable;
    BOOL _cannotRemoveAllRows;
    id _ruleEditorDelegate;
    NSIndexSet *_selectedRowIndexes;
    NS_EXTRA_IVARS_END(NSRuleEditor)
}

@property (nonatomic, assign, nullable) id<NSRuleEditorDelegate> delegate;
@property (nonatomic) NSRuleEditorNestingMode nestingMode;
@property (nonatomic) CGFloat rowHeight;
@property (nonatomic, getter=isEditable) BOOL editable;
@property (nonatomic) BOOL canRemoveAllRows;

@property (nonatomic, readonly) NSInteger numberOfRows;
- (void) addRow: (nullable id) sender;
- (void) insertRowAtIndex: (NSInteger) rowIndex
                 withType: (NSRuleEditorRowType) rowType
            asSubrowOfRow: (NSInteger) parentRow
                  animate: (BOOL) shouldAnimate;
- (void) removeRowAtIndex: (NSInteger) rowIndex;
- (void) removeRowsAtIndexes: (nonnull NSIndexSet *) rowIndexes includeSubrows: (BOOL) includeSubrows;
- (NSRuleEditorRowType) rowTypeForRow: (NSInteger) rowIndex;
- (NSInteger) parentRowForRow: (NSInteger) rowIndex;
- (nonnull NSIndexSet *) subrowIndexesForRow: (NSInteger) rowIndex;
@property (nonatomic, readonly, copy, nonnull) NSIndexSet *selectedRowIndexes;
- (void) selectRowIndexes: (nonnull NSIndexSet *) indexes byExtendingSelection: (BOOL) extend;
- (void) reloadPredicate;
- (void) reloadCriteria;
@property (nonatomic, readonly, retain, nullable) NSPredicate *predicate;

@end

@protocol NSRuleEditorDelegate <NSObject>

// TODO

@end
