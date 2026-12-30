#import <Foundation/NSObject.h>

NS_ASSUME_NONNULL_BEGIN


@class NSMethodSignature, NSMutableArray<ObjectType>;

@interface NSInvocation : NSObject
{
    void *_frame;
    void *_retdata;
    NSMethodSignature *_signature;
    NSMutableArray *_container;
    uint8_t _retainedArgs;
    uint8_t _reserved[15];
}

+ (NSInvocation *)invocationWithMethodSignature:(NSMethodSignature *)sig;
- (NSMethodSignature *)methodSignature;
- (void)retainArguments;
- (BOOL)argumentsRetained;
- (nullable id)target;
- (void)setTarget:(nullable id)target;
- (SEL)selector;
- (void)setSelector:(SEL)selector;
- (void)getReturnValue:(void *)retLoc;
- (void)setReturnValue:(void *)retLoc;
- (void)getArgument:(void *)argumentLocation atIndex:(NSInteger)idx;
- (void)setArgument:(void *)argumentLocation atIndex:(NSInteger)idx;
- (void)invoke;
- (void)invokeWithTarget:(id)target;

@end

@interface NSInvocation (NSInvocationDocumented)

- (void) invokeUsingIMP:(IMP)imp;

@end

NS_ASSUME_NONNULL_END
