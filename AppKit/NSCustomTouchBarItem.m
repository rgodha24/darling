/*
 This file is part of Darling.

 Copyright (C) 2019 Lubos Dolezel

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

#import <AppKit/NSCustomTouchBarItem.h>
#import <AppKit/NSViewController.h>
#import "NSStubForwarding-Private.h"

@implementation NSCustomTouchBarItem

@synthesize view = _view;
@synthesize viewController = _viewController;
@synthesize customizationLabel = _customizationLabel;

NS_STUB_FORWARDING

// By default this is the view of the view controller.
// https://developer.apple.com/documentation/appkit/nscustomtouchbaritem/view
- (NSView *) view {
    return _view != nil ? _view : [_viewController view];
}

- (void) setView: (NSView *) view {
    [view retain];
    [_view release];
    _view = view;
}

- (void) dealloc {
    [_view release];
    [_viewController release];
    [_customizationLabel release];
    [super dealloc];
}

@end

@implementation NSButtonGroupTouchBarItem

NS_STUB_FORWARDING

@end
