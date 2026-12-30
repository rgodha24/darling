/*
 This file is part of Darling.

 Copyright (C) 2019-2020 Lubos Dolezel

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

#ifndef _CGEVENT_H_
#define _CGEVENT_H_

#include <CoreGraphics/CGEventTypes.h>
#include <CoreGraphics/CGGeometry.h>
#include <CoreGraphics/CGError.h>
#include <CoreGraphics/CGRemoteOperation.h>
// Darling's own code gets the window server SPI with the public header; macOS
// keeps it out of the SDK, and code built against the SDK declares the parts
// it uses itself (with types of its choosing, which would conflict).
#ifdef DARLING
#include <CoreGraphics/CoreGraphicsPrivate.h>
#endif

__BEGIN_DECLS

CF_IMPLICIT_BRIDGING_ENABLED

extern CFTypeID CGEventGetTypeID(void) CF_SWIFT_NAME(getter:CGEvent.typeID());

extern CGEventRef _Nullable CGEventCreate(CGEventSourceRef _Nullable source) CF_SWIFT_NAME(CGEvent.init(source:));
extern CFDataRef _Nullable CGEventCreateData(
    CFAllocatorRef _Nullable allocator,
    CGEventRef _Nullable event);

extern CGEventRef _Nullable CGEventCreateFromData(
    CFAllocatorRef _Nullable allocator, CFDataRef _Nullable data) CF_SWIFT_NAME(CGEvent.init(withDataAllocator:data:));
extern CGEventRef _Nullable CGEventCreateMouseEvent(
    CGEventSourceRef _Nullable source,
    CGEventType mouseType, CGPoint mouseCursorPosition,
    CGMouseButton mouseButton) CF_SWIFT_NAME(CGEvent.init(mouseEventSource:mouseType:mouseCursorPosition:mouseButton:));
extern CGEventRef _Nullable CGEventCreateKeyboardEvent(
    CGEventSourceRef _Nullable source,
    CGKeyCode virtualKey, bool keyDown) CF_SWIFT_NAME(CGEvent.init(keyboardEventSource:virtualKey:keyDown:));
extern CGEventRef _Nullable CGEventCreateScrollWheelEvent(
    CGEventSourceRef _Nullable source,
    CGScrollEventUnit units, uint32_t wheelCount, int32_t wheel1, ...);



extern CGEventRef _Nullable CGEventCreateScrollWheelEvent2(
    CGEventSourceRef _Nullable source,
    CGScrollEventUnit units, uint32_t wheelCount, int32_t wheel1, int32_t wheel2, int32_t wheel3) CF_SWIFT_NAME(CGEvent.init(scrollWheelEvent2Source:units:wheelCount:wheel1:wheel2:wheel3:));



extern CGEventRef _Nullable CGEventCreateCopy(CGEventRef _Nullable event) CF_SWIFT_NAME(CGEvent.copy(self:));
extern CGEventSourceRef _Nullable CGEventCreateSourceFromEvent(
    CGEventRef _Nullable event) CF_SWIFT_NAME(CGEventSource.init(event:));



extern void CGEventSetSource(CGEventRef _Nullable event,
    CGEventSourceRef _Nullable source) CF_SWIFT_NAME(CGEvent.setSource(self:_:));

extern CGEventType CGEventGetType(CGEventRef _Nullable event) CF_SWIFT_NAME(getter:CGEvent.type(self:));

extern void CGEventSetType(CGEventRef _Nullable event, CGEventType type) CF_SWIFT_NAME(setter:CGEvent.type(self:_:));

extern CGEventTimestamp CGEventGetTimestamp(CGEventRef _Nullable event) CF_SWIFT_NAME(getter:CGEvent.timestamp(self:));

extern void CGEventSetTimestamp(CGEventRef _Nullable event,
    CGEventTimestamp timestamp) CF_SWIFT_NAME(setter:CGEvent.timestamp(self:_:));

extern CGPoint CGEventGetLocation(CGEventRef _Nullable event) CF_SWIFT_NAME(getter:CGEvent.location(self:));

extern CGPoint CGEventGetUnflippedLocation(CGEventRef _Nullable event) CF_SWIFT_NAME(getter:CGEvent.unflippedLocation(self:));

extern void CGEventSetLocation(CGEventRef _Nullable event, CGPoint location) CF_SWIFT_NAME(setter:CGEvent.location(self:_:));


extern CGEventFlags CGEventGetFlags(CGEventRef _Nullable event) CF_SWIFT_NAME(getter:CGEvent.flags(self:));

extern void CGEventSetFlags(CGEventRef _Nullable event, CGEventFlags flags) CF_SWIFT_NAME(setter:CGEvent.flags(self:_:));

extern void CGEventKeyboardGetUnicodeString(CGEventRef _Nullable event,
    UniCharCount maxStringLength, UniCharCount *_Nullable actualStringLength,
    UniChar * _Nullable unicodeString) CF_SWIFT_NAME(CGEvent.keyboardGetUnicodeString(self:maxStringLength:actualStringLength:unicodeString:));

extern void CGEventKeyboardSetUnicodeString(CGEventRef _Nullable event,
    UniCharCount stringLength, const UniChar * _Nullable unicodeString) CF_SWIFT_NAME(CGEvent.keyboardSetUnicodeString(self:stringLength:unicodeString:));

extern int64_t CGEventGetIntegerValueField(CGEventRef _Nullable event,
    CGEventField field) CF_SWIFT_NAME(CGEvent.getIntegerValueField(self:_:));

extern void CGEventSetIntegerValueField(CGEventRef _Nullable event,
    CGEventField field, int64_t value) CF_SWIFT_NAME(CGEvent.setIntegerValueField(self:_:value:));

extern double CGEventGetDoubleValueField(CGEventRef _Nullable event,
    CGEventField field) CF_SWIFT_NAME(CGEvent.getDoubleValueField(self:_:));
extern void CGEventSetDoubleValueField(CGEventRef _Nullable event,
    CGEventField field, double value) CF_SWIFT_NAME(CGEvent.setDoubleValueField(self:_:value:));

extern CFMachPortRef _Nullable CGEventTapCreate(CGEventTapLocation tap,
    CGEventTapPlacement place, CGEventTapOptions options,
    CGEventMask eventsOfInterest, CGEventTapCallBack callback,
    void * _Nullable userInfo) CF_SWIFT_NAME(CGEvent.tapCreate(tap:place:options:eventsOfInterest:callback:userInfo:));


extern CFMachPortRef _Nullable CGEventTapCreateForPSN(
    void * processSerialNumber,
    CGEventTapPlacement place, CGEventTapOptions options,
    CGEventMask eventsOfInterest, CGEventTapCallBack callback,
    void *_Nullable userInfo) CF_SWIFT_NAME(CGEvent.tapCreateForPSN(processSerialNumber:place:options:eventsOfInterest:callback:userInfo:));

extern CFMachPortRef _Nullable CGEventTapCreateForPid(pid_t pid,
  CGEventTapPlacement place, CGEventTapOptions options,
  CGEventMask eventsOfInterest, CGEventTapCallBack callback,
  void * _Nullable userInfo) CF_SWIFT_NAME(CGEvent.tapCreateForPid(pid:place:options:eventsOfInterest:callback:userInfo:));
extern void CGEventTapEnable(CFMachPortRef tap, bool enable) CF_SWIFT_NAME(CGEvent.tapEnable(tap:enable:));

extern bool CGEventTapIsEnabled(CFMachPortRef tap) CF_SWIFT_NAME(CGEvent.tapIsEnabled(tap:));
extern void CGEventTapPostEvent(CGEventTapProxy _Nullable proxy,
    CGEventRef _Nullable event) CF_SWIFT_NAME(CGEvent.tapPostEvent(_:self:));

extern void CGEventPost(CGEventTapLocation tap, CGEventRef _Nullable event) CF_SWIFT_NAME(CGEvent.post(tap:self:));
extern void CGEventPostToPSN(void * _Nullable processSerialNumber,
    CGEventRef _Nullable event) CF_SWIFT_NAME(CGEvent.postToPSN(processSerialNumber:self:));

extern void CGEventPostToPid( pid_t pid,
    CGEventRef _Nullable event) CF_SWIFT_NAME(CGEvent.postToPid(_:self:));

extern CGError CGGetEventTapList(uint32_t maxNumberOfTaps,
    CGEventTapInformation * _Nullable tapList,
    uint32_t * _Nullable eventTapCount);

// Whether the process may post events to, or listen to the events of, the whole session. The
// Request functions ask the user for that right where the system can.
extern bool CGPreflightPostEventAccess(void);
extern bool CGRequestPostEventAccess(void);
extern bool CGPreflightListenEventAccess(void);
extern bool CGRequestListenEventAccess(void);

CF_IMPLICIT_BRIDGING_DISABLED

__END_DECLS

#endif
