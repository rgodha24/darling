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

#import <Foundation/NSObject.h>
#include <MacTypes.h>

#import <Foundation/NSArray.h>

@class NSArray, NSDictionary, NSScriptCommand, NSString;

@interface NSScriptCommandDescription : NSObject <NSCoding>
{
    struct _NSScriptCommandDescriptionState *_state;
}

- (nullable instancetype)initWithSuiteName:(nonnull NSString *)suiteName commandName:(nonnull NSString *)commandName dictionary:(nullable NSDictionary *)commandDeclaration;
- (nullable NSString *)typeForArgumentWithName:(nonnull NSString *)argumentName;
- (FourCharCode)appleEventCodeForArgumentWithName:(nonnull NSString *)argumentName;
- (BOOL)isOptionalArgumentWithName:(nonnull NSString *)argumentName;
- (nonnull NSScriptCommand *)createCommandInstance;
- (nonnull NSScriptCommand *)createCommandInstanceWithZone:(NSZone *)zone;

@property (copy, readonly, nonnull) NSString *suiteName;
@property (copy, readonly, nonnull) NSString *commandName;
@property (copy, readonly, nonnull) NSString *commandClassName;
@property (readonly) FourCharCode appleEventClassCode;
@property (readonly) FourCharCode appleEventCode;
@property (copy, readonly, nullable) NSString *returnType;
@property (readonly) FourCharCode appleEventCodeForReturnType;
@property (copy, readonly, nonnull) NSArray<NSString *> *argumentNames;

@end
