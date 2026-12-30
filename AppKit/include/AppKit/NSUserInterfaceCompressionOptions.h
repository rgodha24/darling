/*
 This file is part of Darling.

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
#import <Foundation/NSSet.h>

// A set-like value naming the ways a view may compress its layout.
API_AVAILABLE(macos(10.13))
@interface NSUserInterfaceCompressionOptions : NSObject <NSCopying, NSCoding> {
    NSSet *_identifiers;
}

@property (class, readonly, copy, nonnull) NSUserInterfaceCompressionOptions *hideImagesOption;
@property (class, readonly, copy, nonnull) NSUserInterfaceCompressionOptions *hideTextOption;
@property (class, readonly, copy, nonnull) NSUserInterfaceCompressionOptions *reduceMetricsOption;
@property (class, readonly, copy, nonnull) NSUserInterfaceCompressionOptions *breakEqualWidthsOption;
@property (class, readonly, copy, nonnull) NSUserInterfaceCompressionOptions *standardOptions;

- (nonnull instancetype) init;
- (nonnull instancetype) initWithIdentifier: (nonnull NSString *) identifier;
- (nonnull instancetype) initWithCompressionOptions: (NSSet<NSUserInterfaceCompressionOptions *> *) options;

@property (readonly, getter=isEmpty) BOOL empty;

- (BOOL) containsOptions: (nonnull NSUserInterfaceCompressionOptions *) options;
- (BOOL) intersectsOptions: (nonnull NSUserInterfaceCompressionOptions *) options;
- (nonnull NSUserInterfaceCompressionOptions *) optionsByAddingOptions: (nonnull NSUserInterfaceCompressionOptions *) options;
- (nonnull NSUserInterfaceCompressionOptions *) optionsByRemovingOptions: (nonnull NSUserInterfaceCompressionOptions *) options;

@end
