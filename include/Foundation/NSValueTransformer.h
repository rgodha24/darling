#import <Foundation/NSObject.h>

#import <Foundation/NSArray.h>

NS_ASSUME_NONNULL_BEGIN


@class NSArray<ObjectType>, NSString;

typedef NSString *NSValueTransformerName NS_TYPED_EXTENSIBLE_ENUM;

FOUNDATION_EXPORT NSValueTransformerName const NSNegateBooleanTransformerName;
FOUNDATION_EXPORT NSValueTransformerName const NSIsNilTransformerName;
FOUNDATION_EXPORT NSValueTransformerName const NSIsNotNilTransformerName;
FOUNDATION_EXPORT NSValueTransformerName const NSUnarchiveFromDataTransformerName;
FOUNDATION_EXPORT NSValueTransformerName const NSKeyedUnarchiveFromDataTransformerName;
FOUNDATION_EXPORT NSValueTransformerName const NSSecureUnarchiveFromDataTransformerName;

@interface NSValueTransformer : NSObject

+ (void)setValueTransformer:(nullable NSValueTransformer *)transformer forName:(NSValueTransformerName)name;
+ (nullable NSValueTransformer *)valueTransformerForName:(NSValueTransformerName)name;
+ (NSArray<NSValueTransformerName> *)valueTransformerNames;
+ (Class)transformedValueClass;
+ (BOOL)allowsReverseTransformation;
- (nullable id)transformedValue:(nullable id)value;
- (nullable id)reverseTransformedValue:(nullable id)value;

@end

// Reads and writes keyed archives with secure coding. The top-level object has to be a kind of one of
// +allowedTopLevelClasses; override that method to allow other NSSecureCoding classes.
// Both directions raise an exception for a value they refuse. Decoding also applies the list to nested objects
// that are archived with a class name. Plain strings and numbers are read whatever the list says, also at the top.
@interface NSSecureUnarchiveFromDataTransformer : NSValueTransformer

@property (class, nonatomic, readonly, copy) NSArray<Class> *allowedTopLevelClasses;

@end

NS_ASSUME_NONNULL_END
