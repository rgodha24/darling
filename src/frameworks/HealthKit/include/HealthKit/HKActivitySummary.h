// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Darling Developers

#import <Foundation/Foundation.h>
#import <HealthKit/HKQuantity.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, HKActivityMoveMode) {
    HKActivityMoveModeActiveEnergy = 1,
    HKActivityMoveModeAppleMoveTime = 2,
};

@interface HKActivitySummary : NSObject <NSCopying> {
    HKActivityMoveMode _activityMoveMode;
    HKQuantity *_activeEnergyBurned;
    HKQuantity *_activeEnergyBurnedGoal;
    HKQuantity *_appleMoveTime;
    HKQuantity *_appleMoveTimeGoal;
    HKQuantity *_appleExerciseTime;
    HKQuantity *_appleExerciseTimeGoal;
    HKQuantity *_appleStandHours;
    HKQuantity *_appleStandHoursGoal;
    HKQuantity *_exerciseTimeGoal;
    HKQuantity *_standHoursGoal;
    BOOL _paused;
}

- (instancetype)init NS_DESIGNATED_INITIALIZER;
@property (nonatomic) HKActivityMoveMode activityMoveMode;
@property (nonatomic, copy) HKQuantity *activeEnergyBurned;
@property (nonatomic, copy) HKQuantity *activeEnergyBurnedGoal;
@property (nonatomic, copy) HKQuantity *appleMoveTime;
@property (nonatomic, copy) HKQuantity *appleMoveTimeGoal;
@property (nonatomic, copy) HKQuantity *appleExerciseTime;
@property (nonatomic, copy) HKQuantity *appleExerciseTimeGoal;
@property (nonatomic, copy) HKQuantity *appleStandHours;
@property (nonatomic, copy) HKQuantity *appleStandHoursGoal;
@property (nonatomic, copy, nullable) HKQuantity *exerciseTimeGoal;
@property (nonatomic, copy, nullable) HKQuantity *standHoursGoal;
@property (nonatomic, getter=isPaused) BOOL paused;

@end

NS_ASSUME_NONNULL_END
