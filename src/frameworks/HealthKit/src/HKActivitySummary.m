// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Darling Developers

#import <HealthKit/HKActivitySummary.h>

@implementation HKActivitySummary

- (instancetype)init
{
    self = [super init];
    if (self) {
        _activityMoveMode = HKActivityMoveModeActiveEnergy;
        _activeEnergyBurned = [[HKQuantity alloc] initWithUnit:[HKUnit kilocalorie] doubleValue:0];
        _activeEnergyBurnedGoal = [[HKQuantity alloc] initWithUnit:[HKUnit kilocalorie] doubleValue:0];
        _appleMoveTime = [[HKQuantity alloc] initWithUnit:[HKUnit minute] doubleValue:0];
        _appleMoveTimeGoal = [[HKQuantity alloc] initWithUnit:[HKUnit minute] doubleValue:0];
        _appleExerciseTime = [[HKQuantity alloc] initWithUnit:[HKUnit minute] doubleValue:0];
        _appleExerciseTimeGoal = [[HKQuantity alloc] initWithUnit:[HKUnit minute] doubleValue:0];
        _appleStandHours = [[HKQuantity alloc] initWithUnit:[HKUnit count] doubleValue:0];
        _appleStandHoursGoal = [[HKQuantity alloc] initWithUnit:[HKUnit count] doubleValue:0];
        _exerciseTimeGoal = nil;
        _standHoursGoal = nil;
        _paused = NO;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone
{
    return self;
}

@synthesize activityMoveMode = _activityMoveMode;
@synthesize activeEnergyBurned = _activeEnergyBurned;
@synthesize activeEnergyBurnedGoal = _activeEnergyBurnedGoal;
@synthesize appleMoveTime = _appleMoveTime;
@synthesize appleMoveTimeGoal = _appleMoveTimeGoal;
@synthesize appleExerciseTime = _appleExerciseTime;
@synthesize appleExerciseTimeGoal = _appleExerciseTimeGoal;
@synthesize appleStandHours = _appleStandHours;
@synthesize appleStandHoursGoal = _appleStandHoursGoal;
@synthesize exerciseTimeGoal = _exerciseTimeGoal;
@synthesize standHoursGoal = _standHoursGoal;
@synthesize paused = _paused;

@end
