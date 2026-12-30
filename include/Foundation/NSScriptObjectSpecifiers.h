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
#import <Foundation/NSLegacyIvarLayout.h>

#import <Foundation/NSArray.h>

@class NSArray, NSScriptClassDescription, NSScriptWhoseTest, NSString;

CF_ENUM(NSInteger) {
    NSNoSpecifierError = 0,
    NSNoTopLevelContainersSpecifierError,
    NSContainerSpecifierError,
    NSUnknownKeySpecifierError,
    NSInvalidIndexSpecifierError,
    NSInternalSpecifierError,
    NSOperationNotSupportedForKeySpecifierError
};

// The numbers follow the declaration in Apple's archived class reference.
typedef NS_ENUM(NSUInteger, NSRelativePosition) {
    NSRelativeAfter = 0,
    NSRelativeBefore
};

// The order, and so the numbers, follow the declaration in Apple's archived class reference.
typedef NS_ENUM(NSUInteger, NSInsertionPosition) {
    NSPositionAfter,
    NSPositionBefore,
    NSPositionBeginning,
    NSPositionEnd,
    NSPositionReplace
};

// The numbers follow the declaration in Apple's archived class reference.
typedef NS_ENUM(NSUInteger, NSWhoseSubelementIdentifier) {
    NSIndexSubelement = 0,
    NSEverySubelement,
    NSMiddleSubelement,
    NSRandomSubelement,
    NSNoSubelement
};

@interface NSScriptObjectSpecifier : NSObject <NSSecureCoding>
{
    struct _NSScriptObjectSpecifierState *_state;
}

- (nonnull instancetype)initWithContainerClassDescription:(nonnull NSScriptClassDescription *)classDesc
                               containerSpecifier:(nullable NSScriptObjectSpecifier *)container
                                              key:(nonnull NSString *)property;
- (nonnull instancetype)initWithContainerSpecifier:(nonnull NSScriptObjectSpecifier *)container key:(nonnull NSString *)property;

- (nullable id)objectsByEvaluatingWithContainers:(nonnull id)containers;
- (NSInteger *)indicesOfObjectsByEvaluatingWithContainer:(nonnull id)container count:(NSInteger *)count;

@property (assign, nullable) NSScriptObjectSpecifier *childSpecifier;
@property (retain, nullable) NSScriptObjectSpecifier *containerSpecifier;
@property (retain, nullable) NSScriptClassDescription *containerClassDescription;
@property (copy, nonnull) NSString *key;
@property (retain, readonly, nullable) NSScriptClassDescription *keyClassDescription;
@property BOOL containerIsObjectBeingTested;
@property BOOL containerIsRangeContainerObject;
@property (retain, readonly, nullable) id objectsByEvaluatingSpecifier;
@property NSInteger evaluationErrorNumber;
@property (retain, readonly, nullable) NSScriptObjectSpecifier *evaluationErrorSpecifier;

@end

@interface NSObject (NSScriptObjectSpecifiers)
@property (nonatomic, readonly, retain, nullable) NSScriptObjectSpecifier *objectSpecifier;
- (nullable NSArray<NSNumber *> *)indicesOfObjectsByEvaluatingObjectSpecifier:(nonnull NSScriptObjectSpecifier *)specifier;
@end

@interface NSIndexSpecifier : NSScriptObjectSpecifier

- (nonnull instancetype)initWithContainerClassDescription:(nonnull NSScriptClassDescription *)classDesc
                               containerSpecifier:(nullable NSScriptObjectSpecifier *)container
                                              key:(nonnull NSString *)property
                                            index:(NSInteger)index;

@property NSInteger index;

@end

@interface NSMiddleSpecifier : NSScriptObjectSpecifier
@end

@interface NSNameSpecifier : NSScriptObjectSpecifier

- (nonnull instancetype)initWithContainerClassDescription:(nonnull NSScriptClassDescription *)classDesc
                               containerSpecifier:(nullable NSScriptObjectSpecifier *)container
                                              key:(nonnull NSString *)property
                                             name:(nonnull NSString *)name;

@property (copy, nonnull) NSString *name;

@end

@interface NSPositionalSpecifier : NSObject
{
    NS_EXTRA_IVARS_BEGIN(NSPositionalSpecifier)
    NSInsertionPosition _position;
    NSScriptObjectSpecifier *_objectSpecifier;
    NSScriptClassDescription *_insertionClassDescription;
    id _insertionContainer;
    NSString *_insertionKey;
    NSInteger _insertionIndex;
    BOOL _insertionReplaces;
    BOOL _evaluated;
    NS_EXTRA_IVARS_END(NSPositionalSpecifier)
    NS_LEGACY_IVAR_PAD(_NSPositionalSpecifierReserved, 16)
}

- (nonnull instancetype)initWithPosition:(NSInsertionPosition)position objectSpecifier:(nonnull NSScriptObjectSpecifier *)specifier;

- (void)evaluate;
- (void)setInsertionClassDescription:(nonnull NSScriptClassDescription *)classDescription;

@property (readonly) NSInsertionPosition position;
@property (retain, readonly, nonnull) NSScriptObjectSpecifier *objectSpecifier;
@property (retain, readonly, nullable) id insertionContainer;
@property (copy, readonly, nullable) NSString *insertionKey;
@property (readonly) NSInteger insertionIndex;
@property (readonly) BOOL insertionReplaces;

@end

@interface NSPropertySpecifier : NSScriptObjectSpecifier
@end

@interface NSRandomSpecifier : NSScriptObjectSpecifier
@end

@interface NSRangeSpecifier : NSScriptObjectSpecifier

- (nonnull instancetype)initWithContainerClassDescription:(nonnull NSScriptClassDescription *)classDesc
                               containerSpecifier:(nullable NSScriptObjectSpecifier *)container
                                              key:(nonnull NSString *)property
                                   startSpecifier:(nullable NSScriptObjectSpecifier *)startSpec
                                     endSpecifier:(nullable NSScriptObjectSpecifier *)endSpec;

@property (retain, nullable) NSScriptObjectSpecifier *startSpecifier;
@property (retain, nullable) NSScriptObjectSpecifier *endSpecifier;

@end

@interface NSRelativeSpecifier : NSScriptObjectSpecifier

- (nonnull instancetype)initWithContainerClassDescription:(nonnull NSScriptClassDescription *)classDesc
                               containerSpecifier:(nullable NSScriptObjectSpecifier *)container
                                              key:(nonnull NSString *)property
                                 relativePosition:(NSRelativePosition)relPos
                                    baseSpecifier:(nullable NSScriptObjectSpecifier *)baseSpecifier;

@property NSRelativePosition relativePosition;
@property (retain, nullable) NSScriptObjectSpecifier *baseSpecifier;

@end

@interface NSUniqueIDSpecifier : NSScriptObjectSpecifier

- (nonnull instancetype)initWithContainerClassDescription:(nonnull NSScriptClassDescription *)classDesc
                               containerSpecifier:(nullable NSScriptObjectSpecifier *)container
                                              key:(nonnull NSString *)property
                                             uniqueID:(nonnull id)uniqueID;

@property (copy, nonnull) id uniqueID;

@end

@interface NSWhoseSpecifier : NSScriptObjectSpecifier

- (nonnull instancetype)initWithContainerClassDescription:(nonnull NSScriptClassDescription *)classDesc
                               containerSpecifier:(nullable NSScriptObjectSpecifier *)container
                                              key:(nonnull NSString *)property
                                             test:(nonnull NSScriptWhoseTest *)test;

@property (retain, nonnull) NSScriptWhoseTest *test;
@property NSWhoseSubelementIdentifier startSubelementIdentifier;
@property NSInteger startSubelementIndex;
@property NSWhoseSubelementIdentifier endSubelementIdentifier;
@property NSInteger endSubelementIndex;

@end
