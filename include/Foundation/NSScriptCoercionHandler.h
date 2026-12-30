#import <Foundation/NSObject.h>

@class NSMutableDictionary;

@interface NSScriptCoercionHandler : NSObject
{
    NSMutableDictionary *_coercers;
}
+ (nonnull NSScriptCoercionHandler *)sharedCoercionHandler;
- (nullable id)coerceValue:(nonnull id)value toClass:(nonnull Class)toClass;
- (void)registerCoercer:(nonnull id)coercer selector:(nonnull SEL)selector toConvertFromClass:(nonnull Class)fromClass toClass:(nonnull Class)toClass;
@end
