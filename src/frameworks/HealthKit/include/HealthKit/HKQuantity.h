// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Darling Developers

#import <Foundation/Foundation.h>
#import <HealthKit/HKUnit.h>

NS_ASSUME_NONNULL_BEGIN

NS_SWIFT_SENDABLE
@interface HKQuantity : NSObject <NSCopying> {
    double _value;
    HKUnit *_unit;
}

+ (instancetype)quantityWithUnit:(HKUnit *)unit doubleValue:(double)value;
- (instancetype)initWithUnit:(HKUnit *)unit doubleValue:(double)value NS_DESIGNATED_INITIALIZER;
- (double)doubleValueForUnit:(HKUnit *)unit NS_SWIFT_NAME(doubleValue(for:));
- (NSComparisonResult)compare:(HKQuantity *)quantity;

@end

NS_ASSUME_NONNULL_END
