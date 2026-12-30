#import <Foundation/NSObject.h>

#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>

NS_ASSUME_NONNULL_BEGIN

@class NSArray<ObjectType>, NSString;

@class NSString, NSArray<ObjectType>, NSDictionary<KeyType, ObjectType>;

NS_SWIFT_SENDABLE
@interface NSOrthography : NSObject <NSCopying, NSSecureCoding>

@property (readonly) NSString *dominantScript;
@property (readonly) NSDictionary<NSString *, NSArray<NSString *> *> *languageMap;

@end

@interface NSOrthography (NSOrthographyExtended)

- (nullable NSArray<NSString *> *)languagesForScript:(NSString *)script;
- (nullable NSString *)dominantLanguageForScript:(NSString *)script;

@property (readonly) NSString *dominantLanguage;
@property (readonly) NSArray<NSString *> *allScripts;
@property (readonly) NSArray<NSString *> *allLanguages;

@end

@interface NSOrthography (NSOrthographyCreation)

+ (id)orthographyWithDominantScript:(NSString *)script languageMap:(NSDictionary *)map;
- (id)initWithDominantScript:(NSString *)script languageMap:(NSDictionary<NSString *, NSArray<NSString *> *> *)map;

@end

@interface NSOrthography (NSOrthographyDefaults)
+ (instancetype)defaultOrthographyForLanguage:(NSString *)language;
@end

NS_ASSUME_NONNULL_END
