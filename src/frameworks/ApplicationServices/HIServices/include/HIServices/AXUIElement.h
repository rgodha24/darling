/*
 This file is part of Darling.

 Copyright (C) 2026 Lubos Dolezel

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

#ifndef _HISERVICES_AXUIELEMENT_H_
#define _HISERVICES_AXUIELEMENT_H_

#include <CoreFoundation/CoreFoundation.h>
#include <HIServices/AXError.h>
#include <AvailabilityMacros.h>
#include <sys/types.h>

CF_IMPLICIT_BRIDGING_ENABLED
CF_ASSUME_NONNULL_BEGIN

#ifdef __cplusplus
extern "C" {
#endif

// An accessible element of an application, or the system-wide element
typedef const struct CF_BRIDGED_TYPE(id) __AXUIElement *AXUIElementRef;

// Reports the notifications of another application
typedef struct CF_BRIDGED_MUTABLE_TYPE(id) __AXObserver *AXObserverRef;

typedef void (*AXObserverCallback)(AXObserverRef observer, AXUIElementRef element, CFStringRef notification,
	void * _Nullable refcon);
typedef void (*AXObserverCallbackWithInfo)(AXObserverRef observer, AXUIElementRef element, CFStringRef notification,
	CFDictionaryRef info, void * _Nullable refcon);

typedef CF_OPTIONS(UInt32, AXCopyMultipleAttributeOptions) {
	kAXCopyMultipleAttributeOptionStopOnError = 0x1,
};

CFTypeID AXUIElementGetTypeID(void);
AXUIElementRef AXUIElementCreateApplication(pid_t pid);
AXUIElementRef AXUIElementCreateSystemWide(void);
AXError AXUIElementGetPid(AXUIElementRef element, pid_t *pid);
AXError AXUIElementSetMessagingTimeout(AXUIElementRef element, float timeoutInSeconds);

AXError AXUIElementCopyAttributeNames(AXUIElementRef element, CFArrayRef _Nullable * __attribute__((cf_returns_retained)) names);
AXError AXUIElementCopyAttributeValue(AXUIElementRef element, CFStringRef attribute, CFTypeRef _Nullable * __attribute__((cf_returns_retained)) value);
AXError AXUIElementGetAttributeValueCount(AXUIElementRef element, CFStringRef attribute, CFIndex *count);
AXError AXUIElementCopyAttributeValues(AXUIElementRef element, CFStringRef attribute, CFIndex index,
	CFIndex maxValues, CFArrayRef _Nullable * __attribute__((cf_returns_retained)) values);
AXError AXUIElementCopyMultipleAttributeValues(AXUIElementRef element, CFArrayRef attributes,
	AXCopyMultipleAttributeOptions options, CFArrayRef _Nullable * __attribute__((cf_returns_retained)) values);
AXError AXUIElementIsAttributeSettable(AXUIElementRef element, CFStringRef attribute, Boolean *settable);
AXError AXUIElementSetAttributeValue(AXUIElementRef element, CFStringRef attribute, CFTypeRef value);
AXError AXUIElementCopyParameterizedAttributeNames(AXUIElementRef element, CFArrayRef _Nullable * __attribute__((cf_returns_retained)) names);
AXError AXUIElementCopyParameterizedAttributeValue(AXUIElementRef element, CFStringRef parameterizedAttribute,
	CFTypeRef parameter, CFTypeRef _Nullable * __attribute__((cf_returns_retained)) result);
AXError AXUIElementCopyActionNames(AXUIElementRef element, CFArrayRef _Nullable * __attribute__((cf_returns_retained)) names);
AXError AXUIElementCopyActionDescription(AXUIElementRef element, CFStringRef action, CFStringRef _Nullable * __attribute__((cf_returns_retained)) description);
AXError AXUIElementPerformAction(AXUIElementRef element, CFStringRef action);
AXError AXUIElementCopyElementAtPosition(AXUIElementRef application, float x, float y, AXUIElementRef _Nullable * __attribute__((cf_returns_retained)) element);

// Observing other applications is not implemented: creation fails with kAXErrorAPIDisabled, the error a Mac without the accessibility permission gives, and the rest fails without an observer.
AXError AXObserverCreate(pid_t application, AXObserverCallback callback, AXObserverRef _Nullable * __attribute__((cf_returns_retained)) outObserver);
AXError AXObserverCreateWithInfoCallback(pid_t application, AXObserverCallbackWithInfo callback,
	AXObserverRef _Nullable * __attribute__((cf_returns_retained)) outObserver);
AXError AXObserverAddNotification(AXObserverRef observer, AXUIElementRef element, CFStringRef notification,
	void * _Nullable refcon);
AXError AXObserverRemoveNotification(AXObserverRef observer, AXUIElementRef element, CFStringRef notification);
CFRunLoopSourceRef AXObserverGetRunLoopSource(AXObserverRef observer);

// Whether this process may use the accessibility API. No user can be asked, so the prompt option has no effect.
Boolean AXIsProcessTrusted(void);
Boolean AXIsProcessTrustedWithOptions(CFDictionaryRef _Nullable options);
extern CFStringRef kAXTrustedCheckOptionPrompt;
Boolean AXAPIEnabled(void) DEPRECATED_IN_MAC_OS_X_VERSION_10_9_AND_LATER;

#ifdef __cplusplus
}
#endif

CF_ASSUME_NONNULL_END
CF_IMPLICIT_BRIDGING_DISABLED

#endif
