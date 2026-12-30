/*
 This file is part of Darling.

 Copyright (C) 2019 Lubos Dolezel

 Darling is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 Darling is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with Darling.  If not, see <http://www.gnu.org/licenses/>.
*/

#import <Foundation/NSClassDescription.h>
#include <MacTypes.h>

@class NSScriptCommandDescription;

@interface NSScriptClassDescription : NSClassDescription
{
    struct _NSScriptClassDescriptionState *_state;
}

- (nullable instancetype)initWithSuiteName:(nonnull NSString *)suiteName className:(nonnull NSString *)className dictionary:(nullable NSDictionary *)classDeclaration;
+ (nullable NSScriptClassDescription *)classDescriptionForClass:(nonnull Class)aClass;
- (BOOL)matchesAppleEventCode:(FourCharCode)appleEventCode;
- (nullable NSString *)typeForKey:(nonnull NSString *)key;
- (nullable NSScriptClassDescription *)classDescriptionForKey:(nonnull NSString *)key;
- (FourCharCode)appleEventCodeForKey:(nonnull NSString *)key;
- (nullable NSString *)keyWithAppleEventCode:(FourCharCode)appleEventCode;
- (BOOL)hasPropertyForKey:(nonnull NSString *)key;
- (BOOL)hasReadablePropertyForKey:(nonnull NSString *)key;
- (BOOL)hasWritablePropertyForKey:(nonnull NSString *)key;
- (BOOL)hasOrderedToManyRelationshipForKey:(nonnull NSString *)key;
- (BOOL)isReadOnlyKey:(NSString *)key;
- (BOOL)isLocationRequiredToCreateForKey:(nonnull NSString *)toManyRelationshipKey;
- (BOOL)supportsCommand:(nonnull NSScriptCommandDescription *)commandDescription;
- (nullable SEL)selectorForCommand:(nonnull NSScriptCommandDescription *)commandDescription;

@property (copy, readonly, nullable) NSString *suiteName;
@property (copy, readonly, nullable) NSString *className;
@property (copy, readonly, nullable) NSString *implementationClassName;
@property (readonly) FourCharCode appleEventCode;
@property (retain, readonly, nullable) NSScriptClassDescription *superclassDescription;
@property (copy, readonly, nullable) NSString *defaultSubcontainerAttributeKey;

@end

// Declared here for FourCharCode; the other NSObject scripting methods are in NSObjectScripting.h.
@interface NSObject (NSScriptClassCode)
@property (readonly) FourCharCode classCode;
@end
