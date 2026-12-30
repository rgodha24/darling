#import <Foundation/NSObject.h>

NS_ASSUME_NONNULL_BEGIN

@protocol NSValidatedUserInterfaceItem
@property (nonatomic, readonly) NSInteger tag;
@property (nonatomic, readonly, nullable) SEL action;
@end

@protocol NSUserInterfaceValidations

- (BOOL) validateUserInterfaceItem: (id<NSValidatedUserInterfaceItem>) item;

@end

NS_ASSUME_NONNULL_END
