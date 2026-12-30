// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Darling Developers

#import <HealthKit/HKUnit.h>

@interface HKUnit (HKInternal)
- (NSInteger)hk_dimension;
- (double)hk_factor;
@end
