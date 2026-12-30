// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Darling Developers

#import "HKUnitInternal.h"
#import <math.h>

@implementation HKUnit

- (instancetype)_initWithDimension:(NSInteger)dimension factor:(double)factor
{
    self = [super init];
    if (self) {
        _dimension = dimension;
        _factor = factor;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone
{
    return self;
}

- (NSInteger)hk_dimension { return _dimension; }
- (double)hk_factor { return _factor; }

+ (instancetype)second
{
    return [[self alloc] _initWithDimension:1 factor:1.0];
}

+ (instancetype)minute
{
    return [[self alloc] _initWithDimension:1 factor:60.0];
}

+ (instancetype)hour
{
    return [[self alloc] _initWithDimension:1 factor:3600.0];
}

+ (instancetype)count
{
    return [[self alloc] _initWithDimension:0 factor:1.0];
}

+ (instancetype)kilocalorie
{
    return [[self alloc] _initWithDimension:2 factor:4184.0];
}

+ (instancetype)largeCalorie
{
    return [[self alloc] _initWithDimension:2 factor:4184.0];
}

+ (instancetype)jouleUnitWithMetricPrefix:(HKMetricPrefix)prefix
{
    return [[self alloc] _initWithDimension:2 factor:pow(10.0, (double)prefix)];
}

@end
