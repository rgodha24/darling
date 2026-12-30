#import <Foundation/NSObject.h>
#include <MacTypes.h>

#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>

@class NSArray, NSBundle, NSDictionary, NSString, NSScriptClassDescription, NSScriptCommandDescription;

@interface NSScriptSuiteRegistry : NSObject
{
    struct _NSScriptSuiteRegistryState *_state;
}

+ (void)setSharedScriptSuiteRegistry:(nonnull NSScriptSuiteRegistry *)registry;
+ (nonnull NSScriptSuiteRegistry *)sharedScriptSuiteRegistry;

- (void)loadSuitesFromBundle:(nonnull NSBundle *)bundle;
- (void)loadSuiteWithDictionary:(nonnull NSDictionary *)suiteDeclaration fromBundle:(nonnull NSBundle *)bundle;
- (void)registerClassDescription:(nonnull NSScriptClassDescription *)classDescription;
- (nullable NSDictionary<NSString *, NSScriptClassDescription *> *)classDescriptionsInSuite:(nonnull NSString *)suiteName;
- (nullable NSScriptClassDescription *)classDescriptionWithAppleEventCode:(FourCharCode)appleEventCode;
- (FourCharCode)appleEventCodeForSuite:(nonnull NSString *)suiteName;
- (nullable NSBundle *)bundleForSuite:(nonnull NSString *)suiteName;
- (nullable NSString *)suiteForAppleEventCode:(FourCharCode)appleEventCode;
- (void)registerCommandDescription:(nonnull NSScriptCommandDescription *)commandDescription;
- (nullable NSDictionary<NSString *, NSScriptCommandDescription *> *)commandDescriptionsInSuite:(nonnull NSString *)suiteName;
- (nullable NSScriptCommandDescription *)commandDescriptionWithAppleEventClass:(FourCharCode)appleEventClassCode
                                                    andAppleEventCode:(FourCharCode)appleEventIDCode;

@property (copy, readonly, nonnull) NSArray<NSString *> *suiteNames;

@end
