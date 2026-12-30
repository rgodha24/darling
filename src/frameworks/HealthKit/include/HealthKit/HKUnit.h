// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Darling Developers

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, HKMetricPrefix) {
    HKMetricPrefixNone = 0,
    HKMetricPrefixFemto = -15,
    HKMetricPrefixPico = -12,
    HKMetricPrefixNano = -9,
    HKMetricPrefixMicro = -6,
    HKMetricPrefixMilli = -3,
    HKMetricPrefixCenti = -2,
    HKMetricPrefixDeci = -1,
    HKMetricPrefixDeca = 1,
    HKMetricPrefixHecto = 2,
    HKMetricPrefixKilo = 3,
    HKMetricPrefixMega = 6,
    HKMetricPrefixGiga = 9,
    HKMetricPrefixTera = 12,
    HKMetricPrefixPeta = 15,
};

NS_SWIFT_SENDABLE
@interface HKUnit : NSObject <NSCopying> {
    NSInteger _dimension;
    double _factor;
}

+ (instancetype)second;
+ (instancetype)minute;
+ (instancetype)hour;
+ (instancetype)count;
+ (instancetype)kilocalorie;
+ (instancetype)largeCalorie;
+ (instancetype)jouleUnitWithMetricPrefix:(HKMetricPrefix)prefix NS_SWIFT_NAME(jouleUnit(with:));

@end

NS_ASSUME_NONNULL_END
