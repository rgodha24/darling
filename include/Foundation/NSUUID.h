#import <Foundation/NSObject.h>
#import <CoreFoundation/CFUUID.h>
#import <uuid/uuid.h>

NS_ASSUME_NONNULL_BEGIN


#define FOUNDATION_INSTANCETYPE instancetype

NS_SWIFT_SENDABLE
@interface NSUUID : NSObject <NSCopying, NSSecureCoding>

+ (FOUNDATION_INSTANCETYPE)UUID;
- (FOUNDATION_INSTANCETYPE)init;
- (nullable FOUNDATION_INSTANCETYPE)initWithUUIDString:(NSString *)string;
- (FOUNDATION_INSTANCETYPE)initWithUUIDBytes:(const uuid_t)bytes;
- (void)getUUIDBytes:(uuid_t)uuid;
@property (readonly, copy) NSString *UUIDString;

@end

@interface NSUUID (NSUUIDComparison)
- (NSComparisonResult)compare:(NSUUID *)otherUUID;
@end

NS_ASSUME_NONNULL_END
