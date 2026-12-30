// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Darling Developers

#import <HealthKit/HKQuantity.h>
#import "HKUnitInternal.h"

@implementation HKQuantity

+ (instancetype)quantityWithUnit:(HKUnit *)unit doubleValue:(double)value
{
    return [[self alloc] initWithUnit:unit doubleValue:value];
}

- (instancetype)initWithUnit:(HKUnit *)unit doubleValue:(double)value
{
    self = [super init];
    if (self) {
        _unit = [unit copy];
        _value = value;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone
{
    return self;
}

- (double)doubleValueForUnit:(HKUnit *)unit
{
    if (unit == nil)
        return _value;
    NSInteger selfDimension = [_unit hk_dimension];
    NSInteger unitDimension = [unit hk_dimension];
    if (selfDimension != unitDimension) {
        [NSException raise:NSInvalidArgumentException format:@"Cannot convert %@ to %@", _unit, unit];
    }
    return _value * [_unit hk_factor] / [unit hk_factor];
}

- (NSComparisonResult)compare:(HKQuantity *)quantity
{
    NSInteger dimension = [_unit hk_dimension];
    if (dimension != [quantity->_unit hk_dimension]) {
        [NSException raise:NSInvalidArgumentException format:@"Cannot compare %@ and %@", _unit, quantity->_unit];
    }
    double a = _value * [_unit hk_factor];
    double b = quantity->_value * [quantity->_unit hk_factor];
    if (a < b)
        return NSOrderedAscending;
    if (a > b)
        return NSOrderedDescending;
    return NSOrderedSame;
}

@end
