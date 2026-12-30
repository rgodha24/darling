/*
 This file is part of Darling.

 Copyright (C) 2026 Darling Developers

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

#import <Foundation/Foundation.h>
#import <CoreLocation/CLLocation.h>

NS_ASSUME_NONNULL_BEGIN

@interface CLVisit : NSObject <NSCopying, NSSecureCoding> {
    NSDate *_arrivalDate;
    NSDate *_departureDate;
    CLLocationCoordinate2D _coordinate;
    CLLocationAccuracy _horizontalAccuracy;
}

- (instancetype)init;
- (nullable instancetype)initWithCoder:(NSCoder *)coder;
- (void)encodeWithCoder:(NSCoder *)coder;

@property (readonly, copy) NSDate *arrivalDate;
@property (readonly, copy) NSDate *departureDate;
@property (readonly) CLLocationCoordinate2D coordinate;
@property (readonly) CLLocationAccuracy horizontalAccuracy;

@end

NS_ASSUME_NONNULL_END
