/*
 This file is part of Darling.

 Copyright (C) 2019 Lubos Dolezel

 Darling is free softwareyou can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 Darling is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with Darling.  If not, see <http//www.gnu.org/licenses/>.
*/

#import <Foundation/NSObject.h>
#import <Foundation/NSGeometry.h>
#import <Foundation/NSRange.h>
#import <AppKit/NSAccessibilityConstants.h>

@class NSArray, NSString, NSNumber, NSAttributedString, NSAccessibilityCustomAction;

// The minimum an object exposed to assistive applications provides.
@protocol NSAccessibilityElement <NSObject>

@required
- (NSRect) accessibilityFrame;
- (nullable id) accessibilityParent;

@optional
- (BOOL) isAccessibilityFocused;
- (nonnull NSString *) accessibilityIdentifier;

@end

// The property-based accessibility API (macOS 10.10). NSView, NSWindow, NSCell, NSMenu, NSMenuItem
// and NSApplication implement these; there is no assistive-technology backend behind them.
@protocol NSAccessibility <NSObject>

@required
@property(getter = isAccessibilityElement) BOOL accessibilityElement;
@property NSRect accessibilityFrame;
@property(getter = isAccessibilityFocused) BOOL accessibilityFocused;
@property (assign, nullable) id accessibilityParent;
@property (copy, nullable) NSString *accessibilityIdentifier;

@optional
// The actions. YES when the action was performed.
- (BOOL) accessibilityPerformCancel;
- (BOOL) accessibilityPerformConfirm;
- (BOOL) accessibilityPerformDecrement;
- (BOOL) accessibilityPerformDelete;
- (BOOL) accessibilityPerformIncrement;
- (BOOL) accessibilityPerformPick;
- (BOOL) accessibilityPerformPress;
- (BOOL) accessibilityPerformRaise;
- (BOOL) accessibilityPerformShowAlternateUI;
- (BOOL) accessibilityPerformShowDefaultUI;
- (BOOL) accessibilityPerformShowMenu;
// Whether an accessibility client may call the method.
- (BOOL) isAccessibilitySelectorAllowed: (nonnull SEL) selector;
@property (copy, nullable) NSAccessibilityRole accessibilityRole;
@property (copy, nullable) NSString *accessibilityRoleDescription;
@property (copy, nullable) NSAccessibilitySubrole accessibilitySubrole;
@property (copy, nullable) NSString *accessibilityLabel;
@property (copy, nullable) NSString *accessibilityTitle;
@property (strong, nullable) id accessibilityValue;
@property (copy, nullable) NSString *accessibilityValueDescription;
@property (copy, nullable) NSString *accessibilityHelp;
@property (copy, nullable) NSString *accessibilityPlaceholderValue;
// The URL of the file the element represents, as a string (macOS 10.10); stored only.
@property (copy, nullable) NSString *accessibilityDocument;
@property (strong, nullable) id accessibilityMinValue;
@property (strong, nullable) id accessibilityMaxValue;
@property(getter = isAccessibilityEnabled) BOOL accessibilityEnabled;
@property(getter = isAccessibilitySelected) BOOL accessibilitySelected;
@property(getter = isAccessibilityRequired) BOOL accessibilityRequired;
@property(getter = isAccessibilityExpanded) BOOL accessibilityExpanded;
@property (copy, nullable) NSArray *accessibilityChildren;
@property (copy, nullable) NSArray *accessibilitySelectedChildren;
@property (copy, nullable) NSArray *accessibilityVisibleChildren;
@property (copy, nullable) NSArray *accessibilityRows;
@property (copy, nullable) NSArray *accessibilityColumns;
@property(getter = isAccessibilityHidden) BOOL accessibilityHidden;
@property NSAccessibilityOrientation accessibilityOrientation; // an NSAccessibilityOrientation
@property (copy, nullable) NSArray *accessibilityContents;
@property (copy, nullable) NSArray *accessibilityLinkedUIElements;
// The elements that share keyboard focus with this one, such as the parts of a compound control;
// stored only.
@property (copy, nullable) NSArray *accessibilitySharedFocusElements;
@property (copy, nullable) NSArray *accessibilityServesAsTitleForUIElements;
@property (assign, nullable) id accessibilityTitleUIElement;
@property (assign, nullable) id accessibilityWindow;
@property (assign, nullable) id accessibilityTopLevelUIElement;
@property(copy) NSArray<NSAccessibilityCustomAction *> *accessibilityCustomActions;
// Of a window
@property(getter = isAccessibilityMain) BOOL accessibilityMain;
@property(getter = isAccessibilityMinimized) BOOL accessibilityMinimized;
@property(getter = isAccessibilityModal) BOOL accessibilityModal;
@property (strong, nullable) id accessibilityCloseButton;
@property (strong, nullable) id accessibilityMinimizeButton;
@property (strong, nullable) id accessibilityZoomButton;
@property (strong, nullable) id accessibilityDefaultButton;
@property (strong, nullable) id accessibilityCancelButton;
// Of the application
@property(getter = isAccessibilityFrontmost) BOOL accessibilityFrontmost;
@property (copy, nullable) NSArray *accessibilityWindows;
@property (strong, nullable) id accessibilityMainWindow;
@property (strong, nullable) id accessibilityFocusedWindow;
@property (strong, nullable) id accessibilityApplicationFocusedUIElement;
@property (strong, nullable) id accessibilityMenuBar;
@property (strong, nullable) id accessibilityExtrasMenuBar;

@end

// An element that groups others (the group role); it asks for nothing more.
@protocol NSAccessibilityGroup <NSAccessibilityElement>
@end

// The role protocols. An object adopts the one for its role and answers the methods it requires.
@protocol NSAccessibilityButton <NSAccessibilityElement>
@required
- (nullable NSString *) accessibilityLabel;
- (BOOL) accessibilityPerformPress;
@end

@protocol NSAccessibilitySwitch <NSAccessibilityButton>
@required
- (nullable NSString *) accessibilityValue;
@optional
- (BOOL) accessibilityPerformIncrement;
- (BOOL) accessibilityPerformDecrement;
@end

@protocol NSAccessibilityRadioButton <NSAccessibilityButton>
@required
- (nullable NSNumber *) accessibilityValue;
@end

@protocol NSAccessibilityCheckBox <NSAccessibilityButton>
@required
- (nullable NSNumber *) accessibilityValue;
@end

@protocol NSAccessibilityStaticText <NSAccessibilityElement>
@required
- (nullable NSString *) accessibilityValue;
@optional
- (nullable NSAttributedString *) accessibilityAttributedStringForRange: (NSRange) range;
- (NSRange) accessibilityVisibleCharacterRange;
@end

@protocol NSAccessibilityNavigableStaticText <NSAccessibilityStaticText>
@required
- (nullable NSString *) accessibilityStringForRange: (NSRange) range;
- (NSInteger) accessibilityLineForIndex: (NSInteger) index;
- (NSRange) accessibilityRangeForLine: (NSInteger) lineNumber;
- (NSRect) accessibilityFrameForRange: (NSRange) range;
@end

@protocol NSAccessibilityProgressIndicator <NSAccessibilityGroup>
@required
- (nullable NSNumber *) accessibilityValue;
@end

@protocol NSAccessibilityStepper <NSAccessibilityElement>
@required
- (nullable NSString *) accessibilityLabel;
- (BOOL) accessibilityPerformIncrement;
- (BOOL) accessibilityPerformDecrement;
@optional
- (nullable id) accessibilityValue;
@end

@protocol NSAccessibilitySlider <NSAccessibilityElement>
@required
- (nullable NSString *) accessibilityLabel;
- (nullable id) accessibilityValue;
- (BOOL) accessibilityPerformIncrement;
- (BOOL) accessibilityPerformDecrement;
@end

@protocol NSAccessibilityImage <NSAccessibilityElement>
@required
- (nullable NSString *) accessibilityLabel;
@end

// Elements that are loaded when an assistive technology asks for them (custom rotor results)
@protocol NSAccessibilityElementLoading <NSObject>
@required
- (nullable id<NSAccessibilityElement>) accessibilityElementWithToken: (NSAccessibilityLoadingToken) token;
@optional
- (NSRange) accessibilityRangeInTargetElementWithToken: (NSAccessibilityLoadingToken) token;
@end
