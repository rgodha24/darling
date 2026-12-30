#import <Foundation/NSError.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSPropertyList.h>
#import <Foundation/NSSet.h>
#import <CoreFoundation/CFDictionary.h>
#import <CoreFoundation/CFNumber.h>
#import <CoreFoundation/CFSet.h>

#import <Foundation/NSArray.h>

NS_ASSUME_NONNULL_BEGIN

@class NSArray<ObjectType>, NSData, NSDictionary<KeyType, ObjectType>, NSSet<ObjectType>, NSString;

@class NSArray<ObjectType>, NSMutableArray<ObjectType>, NSMutableData, NSData, NSKeyedArchiver, NSKeyedUnarchiver;

@protocol NSKeyedArchiverDelegate <NSObject>
@optional

- (nullable id)archiver:(NSKeyedArchiver *)archiver willEncodeObject:(id)object;
- (void)archiver:(NSKeyedArchiver *)archiver didEncodeObject:(nullable id)object;
- (void)archiver:(NSKeyedArchiver *)archiver willReplaceObject:(nullable id)object withObject:(nullable id)newObject;
- (void)archiverWillFinish:(NSKeyedArchiver *)archiver;
- (void)archiverDidFinish:(NSKeyedArchiver *)archiver;

@end

@protocol NSKeyedUnarchiverDelegate <NSObject>
@optional

- (nullable Class)unarchiver:(NSKeyedUnarchiver *)unarchiver cannotDecodeObjectOfClassName:(NSString *)name originalClasses:(NSArray<NSString *> *)classNames;
- (nullable id)unarchiver:(NSKeyedUnarchiver *)unarchiver didDecodeObject:(nullable id) NS_RELEASES_ARGUMENT object NS_RETURNS_RETAINED;
- (void)unarchiver:(NSKeyedUnarchiver *)unarchiver willReplaceObject:(id)object withObject:(id)newObject;
- (void)unarchiverWillFinish:(NSKeyedUnarchiver *)unarchiver;
- (void)unarchiverDidFinish:(NSKeyedUnarchiver *)unarchiver;

@end

FOUNDATION_EXPORT NSString * const NSInvalidArchiveOperationException;
FOUNDATION_EXPORT NSString * const NSInvalidUnarchiveOperationException;
FOUNDATION_EXPORT NSString * const NSKeyedArchiveRootObjectKey;

typedef const struct __CFKeyedArchiverUID* CFKeyedArchiverUIDRef;

@interface NSKeyedArchiver : NSCoder
{
    CFTypeRef _stream;
    unsigned int _flags;
    id<NSKeyedArchiverDelegate> _delegate;
    NSMutableArray *_containers;
    NSMutableArray *_objects;
    CFMutableDictionaryRef _objRefMap;
    CFMutableDictionaryRef _replacementMap;
    id _classNameMap;
    CFMutableDictionaryRef _conditionals;
    id _classes;
    NSUInteger _genericKey;
    CFKeyedArchiverUIDRef *_cache;
    unsigned int _cacheSize;
    unsigned int _estimatedCount;
    CFMutableSetRef _visited;
}

+ (nullable NSData *)archivedDataWithRootObject:(id)object requiringSecureCoding:(BOOL)requiresSecureCoding error:(NSError **)error;
+ (NSData *)archivedDataWithRootObject:(id)rootObject;
+ (BOOL)archiveRootObject:(id)rootObject toFile:(NSString *)path;
+ (void)setClassName:(nullable NSString *)codedName forClass:(Class)cls;
+ (nullable NSString *)classNameForClass:(Class)cls;

- (id)init;
- (id)initForWritingWithMutableData:(NSMutableData *)data;
- (nonnull instancetype)initRequiringSecureCoding:(BOOL)requiresSecureCoding;
@property (nullable, assign) id <NSKeyedArchiverDelegate> delegate;
@property NSPropertyListFormat outputFormat;
- (void)finishEncoding;
@property(readonly, strong) NSData *encodedData;
- (void)setClassName:(nullable NSString *)codedName forClass:(Class)cls;
- (nullable NSString *)classNameForClass:(Class)cls;
- (void)encodeObject:(nullable id)objv forKey:(NSString *)key;
- (void)encodeConditionalObject:(nullable id)objv forKey:(NSString *)key;
- (void)encodeBool:(BOOL)boolv forKey:(NSString *)key;
- (void)encodeInt:(int)intv forKey:(NSString *)key;
- (void)encodeInt32:(int32_t)intv forKey:(NSString *)key;
- (void)encodeInt64:(int64_t)intv forKey:(NSString *)key;
- (void)encodeFloat:(float)realv forKey:(NSString *)key;
- (void)encodeDouble:(double)realv forKey:(NSString *)key;
- (void)encodeBytes:(nullable const uint8_t *)bytesp length:(NSUInteger)lenv forKey:(NSString *)key;

@property (readwrite) BOOL requiresSecureCoding;
@end

typedef struct offsetDataStruct offsetDataStruct;
@class _NSKeyedUnarchiverHelper;

@interface NSKeyedUnarchiver : NSCoder
{
    id<NSKeyedUnarchiverDelegate> _delegate;
    unsigned int _flags;
    CFMutableDictionaryRef _objRefMap;
    id _replacementMap;
    CFMutableDictionaryRef _nameClassMap;
    CFMutableDictionaryRef _tmpRefObjMap;
    CFMutableDictionaryRef _refObjMap;
    int _genericKey;
    CFDataRef _data;
    offsetDataStruct *_offsetData;  // trailer info
    CFMutableArrayRef _containers;  // for xml unarchives
    CFArrayRef _objects;            // for xml unarchives
    const char *_bytes;
    unsigned long long _len;
    _NSKeyedUnarchiverHelper *_helper;
    CFMutableDictionaryRef _reservedDictionary;
}

+ (nullable id)unarchivedObjectOfClass:(Class)cls fromData:(NSData *)data error:(NSError **)error
    NS_SWIFT_NAME(__unarchivedObject(ofClass:fromData:)) NS_REFINED_FOR_SWIFT;
+ (nullable id)unarchivedObjectOfClasses:(NSSet<Class> *)classes fromData:(NSData *)data error:(NSError **)error
    NS_SWIFT_NAME(__unarchivedObject(ofClasses:fromData:)) NS_REFINED_FOR_SWIFT;
+ (nullable id)unarchiveObjectWithData:(NSData *)data;
+ (nullable id)unarchiveObjectWithFile:(NSString *)path;
- (id)initForReadingWithData:(NSData *)data;
- (nullable id)initForReadingFromData:(NSData *)data error:(NSError **)error;
@property (readwrite) BOOL requiresSecureCoding;
@property NSDecodingFailurePolicy decodingFailurePolicy API_AVAILABLE(macos(10.11), ios(9.0), watchos(2.0), tvos(9.0));
@property (nullable, readonly, copy) NSError *error;
- (void)failWithError:(NSError *)error;
@property (nullable, assign) id <NSKeyedUnarchiverDelegate> delegate;
- (void)finishDecoding;
+ (void)setClass:(nullable Class)cls forClassName:(NSString *)codedName;
- (void)setClass:(nullable Class)cls forClassName:(NSString *)codedName;
+ (nullable Class)classForClassName:(NSString *)codedName;
- (nullable Class)classForClassName:(NSString *)codedName;
- (BOOL)containsValueForKey:(NSString *)key;
- (nullable id)decodeObjectForKey:(NSString *)key;
- (BOOL)decodeBoolForKey:(NSString *)key;
- (int)decodeIntForKey:(NSString *)key;
- (int32_t)decodeInt32ForKey:(NSString *)key;
- (int64_t)decodeInt64ForKey:(NSString *)key;
- (float)decodeFloatForKey:(NSString *)key;
- (double)decodeDoubleForKey:(NSString *)key;
- (nullable const uint8_t *)decodeBytesForKey:(NSString *)key returnedLength:(nullable NSUInteger *)lengthp NS_RETURNS_INNER_POINTER;

@end

@interface NSObject (NSKeyedArchiverObjectSubstitution)

+ (NSArray<NSString *> *)classFallbacksForKeyedArchiver;
@property (readonly) Class classForKeyedArchiver;
- (nullable id)replacementObjectForKeyedArchiver:(NSKeyedArchiver *)archiver;

@end

@interface NSObject (NSKeyedUnarchiverObjectSubstitution)

+ (Class)classForKeyedUnarchiver;

@end

@interface NSKeyedUnarchiver (NSUnarchivingOfCollections)
+ (nullable id)unarchiveTopLevelObjectWithData:(NSData *)data error:(NSError **)error;
+ (nullable NSArray *)unarchivedArrayOfObjectsOfClass:(Class)cls fromData:(NSData *)data error:(NSError **)error;
+ (nullable NSArray *)unarchivedArrayOfObjectsOfClasses:(NSSet<Class> *)classes fromData:(NSData *)data error:(NSError **)error;
+ (nullable NSDictionary *)unarchivedDictionaryWithKeysOfClass:(Class)keyCls objectsOfClass:(Class)valueCls fromData:(NSData *)data error:(NSError **)error;
+ (nullable NSDictionary *)unarchivedDictionaryWithKeysOfClasses:(NSSet<Class> *)keyClasses objectsOfClasses:(NSSet<Class> *)valueClasses fromData:(NSData *)data error:(NSError **)error;
@end

NS_ASSUME_NONNULL_END
