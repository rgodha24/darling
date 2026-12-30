//
//  NSUserDefaultsControllerProxy.m
//  AppKit
//
//  Created by Johannes Fortmann on 26.09.08.
//  Copyright 2008 -. All rights reserved.
//

#import <AppKit/NSUserDefaultsController.h>
#import <AppKit/NSUserDefaultsControllerProxy.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSKeyValueObserving.h>
#import <Foundation/NSNotification.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSString.h>
#import <Foundation/NSThread.h>
#import <Foundation/NSUserDefaults.h>

@implementation NSUserDefaultsControllerProxy

- (id) initWithController: (NSUserDefaultsController *) controller {
    if ((self = [super init]) != nil) {
        _controller = controller;
        _cachedValues = [NSMutableDictionary new];
        _observedKeys = [NSMutableSet new];
        [[NSNotificationCenter defaultCenter]
                addObserver: self
                   selector: @selector(userDefaultsDidChange:)
                       name: NSUserDefaultsDidChangeNotification
                     object: [_controller defaults]];
    }
    return self;
}

- (void) dealloc {
    for (NSString *key in _observedKeys)
        [[_controller defaults] removeObserver: self forKeyPath: key];
    [_observedKeys release];
    [_cachedValues release];
    [[NSNotificationCenter defaultCenter] removeObserver: self];
    [super dealloc];
}

// The defaults tell of a change at once and on the thread that made it; their notification comes later, without the key.
- (void) observeKey: (NSString *) key {
    if ([_observedKeys containsObject: key] || [key rangeOfString: @"."].location != NSNotFound)
        return;
    [_observedKeys addObject: key];
    [[_controller defaults] addObserver: self forKeyPath: key options: 0 context: NULL];
}

- (void) observeValueForKeyPath: (NSString *) key
                       ofObject: (id) object
                         change: (NSDictionary *) change
                        context: (void *) context
{
    [self updateKey: key];
}

- (void) updateKey: (NSString *) key {
    id val = [_cachedValues objectForKey: key];
    id newVal = [[_controller defaults] objectForKey: key];
    if (newVal == nil)
        newVal = [[_controller initialValues] objectForKey: key];
    if (val == newVal || [val isEqual: newVal])
        return;

    [self willChangeValueForKey: key];
    if (newVal)
        [_cachedValues setObject: newVal forKey: key];
    else
        [_cachedValues removeObjectForKey: key];
    [self didChangeValueForKey: key];
}

- (id) valueForKey: (NSString *) key {
    [self observeKey: key];
    id value = [_cachedValues objectForKey: key];
    if (!value) {
        value = [[_controller defaults] objectForKey: key];
        if (!value)
            value = [[_controller initialValues] objectForKey: key];

        if (value)
            [_cachedValues setObject: value forKey: key];
    }
    return value;
}

- (void) setValue: (id) value forKey: (NSString *) key {
    [self willChangeValueForKey: key];
    if (value)
        [_cachedValues setObject: value forKey: key];
    else
        [_cachedValues removeObjectForKey: key];
    if ([_controller appliesImmediately])
        [[_controller defaults] setObject: value forKey: key];
    [self didChangeValueForKey: key];
}

- (void) revert {
    for (NSString *key in [_cachedValues allKeys]) {
        [self willChangeValueForKey: key];
        [_cachedValues removeObjectForKey: key];
        [self didChangeValueForKey: key];
    }
}

- (void) save {
    for (NSString *key in [_cachedValues allKeys]) {
        [[_controller defaults] setObject: [_cachedValues objectForKey: key]
                                   forKey: key];
    }
}

- (void) revertToInitialValues {
    id initial = [_controller initialValues];
    for (NSString *key in [_cachedValues allKeys]) {
        [self willChangeValueForKey: key];

        id val = [initial objectForKey: key];
        if (val)
            [_cachedValues setObject: val forKey: key];
        else
            [_cachedValues removeObjectForKey: key];

        [self didChangeValueForKey: key];
    }
}

// For what the defaults tell only by notification, such as registered values. The one for a single value comes on a thread
// of its own, after the observers above had it.
- (void) userDefaultsDidChange: (id) notification {
    if (![NSThread isMainThread] || ![_controller appliesImmediately])
        return;
    for (NSString *key in [_observedKeys allObjects])
        [self updateKey: key];
}

- (BOOL) hasUnappliedChanges {
    id defaults = [_controller defaults];
    for (NSString *key in [_cachedValues allKeys]) {
        id val = [_cachedValues objectForKey: key];
        id newVal = [defaults objectForKey: key];
        if (![val isEqual: newVal]) {
            return YES;
        }
    }
    return NO;
}

@end
