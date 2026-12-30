// Copyright (C) 2026 Lubos Dolezel
//
// -[NSView isHorizontalContentSizeConstraintActive] and the vertical one: while NO, the layout ignores the intrinsic size of
// that axis; the intrinsic size itself does not change.
//
// Build: clang -fobjc-arc -framework AppKit appkit-content-size-constraint-active.m
#import <AppKit/AppKit.h>
#include <stdio.h>

static int failures;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

@interface Sized : NSView
@end
@implementation Sized
- (NSSize)intrinsicContentSize { return NSMakeSize(120, 40); }
@end

int main(void) {
    @autoreleasepool {
        NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 400, 300)];
        Sized *view = [Sized new];
        view.translatesAutoresizingMaskIntoConstraints = NO;
        [root addSubview:view];
        NSLayoutConstraint *height = [view.heightAnchor constraintEqualToConstant:10], *width = [view.widthAnchor constraintEqualToConstant:20];
        height.priority = width.priority = 100;
        [NSLayoutConstraint activateConstraints:@[ [view.leadingAnchor constraintEqualToAnchor:root.leadingAnchor],
            [view.topAnchor constraintEqualToAnchor:root.topAnchor], height, width ]];
        CHECK(view.isHorizontalContentSizeConstraintActive && view.isVerticalContentSizeConstraintActive);
        [root layoutSubtreeIfNeeded];
        CHECK(NSEqualSizes(view.frame.size, NSMakeSize(120, 40)));
        view.verticalContentSizeConstraintActive = NO;
        CHECK(!view.isVerticalContentSizeConstraintActive && view.isHorizontalContentSizeConstraintActive);
        [root layoutSubtreeIfNeeded];
        CHECK(NSEqualSizes(view.frame.size, NSMakeSize(120, 10)));
        CHECK(NSEqualSizes(view.intrinsicContentSize, NSMakeSize(120, 40)));
        view.horizontalContentSizeConstraintActive = NO;
        [root layoutSubtreeIfNeeded];
        CHECK(NSEqualSizes(view.frame.size, NSMakeSize(20, 10)));
        view.verticalContentSizeConstraintActive = view.horizontalContentSizeConstraintActive = YES;
        [root layoutSubtreeIfNeeded];
        CHECK(NSEqualSizes(view.frame.size, NSMakeSize(120, 40)));
    }
    if (failures == 0) puts("PASS");
    return failures != 0;
}
