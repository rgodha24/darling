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

#import <CoreLocation/CLVisit.h>

@implementation CLVisit

- (instancetype)init
{
    self = [super init];
    if (self) {
        _arrivalDate = [[NSDate distantPast] copy];
        _departureDate = [[NSDate distantFuture] copy];
        _coordinate = kCLLocationCoordinate2DInvalid;
        _horizontalAccuracy = -1.0;
    }
    return self;
}

- (NSDate *)arrivalDate { return _arrivalDate; }
- (NSDate *)departureDate { return _departureDate; }
- (CLLocationCoordinate2D)coordinate { return _coordinate; }
- (CLLocationAccuracy)horizontalAccuracy { return _horizontalAccuracy; }

- (id)copyWithZone:(NSZone *)zone
{
    return self;
}

+ (BOOL)supportsSecureCoding
{
    return YES;
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder
{
    return [self init];
}

- (void)encodeWithCoder:(NSCoder *)coder
{
    (void)coder;
}

@end
