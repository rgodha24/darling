/*
 This file is part of Darling.

 Copyright (C) 2020 Lubos Dolezel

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
#ifndef CGEVENTSOURCE_H
#define CGEVENTSOURCE_H
#include <CoreFoundation/CFBase.h>
#include <CoreGraphics/CGEventTypes.h>
#include <stdint.h>

__BEGIN_DECLS

CF_IMPLICIT_BRIDGING_ENABLED

extern CFTypeID CGEventSourceGetTypeID(void) CF_SWIFT_NAME(getter:CGEventSource.typeID());

extern CGEventSourceRef _Nullable CGEventSourceCreate(
    CGEventSourceStateID stateID) CF_SWIFT_NAME(CGEventSource.init(stateID:));

extern CGEventSourceKeyboardType CGEventSourceGetKeyboardType(
    CGEventSourceRef _Nullable source) CF_SWIFT_NAME(getter:CGEventSource.keyboardType(self:));

extern void CGEventSourceSetKeyboardType(CGEventSourceRef _Nullable source,
    CGEventSourceKeyboardType keyboardType) CF_SWIFT_NAME(setter:CGEventSource.keyboardType(self:_:));
extern double CGEventSourceGetPixelsPerLine(
    CGEventSourceRef _Nullable source) CF_SWIFT_NAME(getter:CGEventSource.pixelsPerLine(self:));
extern void CGEventSourceSetPixelsPerLine(CGEventSourceRef _Nullable source,
    double pixelsPerLine) CF_SWIFT_NAME(setter:CGEventSource.pixelsPerLine(self:_:));
extern CGEventSourceStateID CGEventSourceGetSourceStateID(
    CGEventSourceRef _Nullable source) CF_SWIFT_NAME(getter:CGEventSource.sourceStateID(self:));

extern bool CGEventSourceButtonState(CGEventSourceStateID stateID,
    CGMouseButton button) CF_SWIFT_NAME(CGEventSource.buttonState(_:button:));

extern bool CGEventSourceKeyState(CGEventSourceStateID stateID,
    CGKeyCode key) CF_SWIFT_NAME(CGEventSource.keyState(_:key:));

extern CGEventFlags CGEventSourceFlagsState(CGEventSourceStateID stateID) CF_SWIFT_NAME(CGEventSource.flagsState(_:));

extern CFTimeInterval CGEventSourceSecondsSinceLastEventType(
    CGEventSourceStateID stateID, CGEventType eventType) CF_SWIFT_NAME(CGEventSource.secondsSinceLastEventType(_:eventType:));
extern uint32_t CGEventSourceCounterForEventType(CGEventSourceStateID
                                                     stateID,
    CGEventType eventType) CF_SWIFT_NAME(CGEventSource.counterForEventType(_:eventType:));
extern void CGEventSourceSetUserData(CGEventSourceRef _Nullable source,
    int64_t userData) CF_SWIFT_NAME(setter:CGEventSource.userData(self:_:));
extern int64_t CGEventSourceGetUserData(CGEventSourceRef _Nullable source) CF_SWIFT_NAME(getter:CGEventSource.userData(self:));
extern void CGEventSourceSetLocalEventsFilterDuringSuppressionState(
    CGEventSourceRef _Nullable source, CGEventFilterMask filter,
    CGEventSuppressionState state) CF_SWIFT_NAME(CGEventSource.setLocalEventsFilterDuringSuppressionState(self:_:state:));
extern CGEventFilterMask
CGEventSourceGetLocalEventsFilterDuringSuppressionState(
    CGEventSourceRef _Nullable source, CGEventSuppressionState state) CF_SWIFT_NAME(CGEventSource.getLocalEventsFilterDuringSuppressionState(self:_:));
extern void CGEventSourceSetLocalEventsSuppressionInterval(
    CGEventSourceRef _Nullable source, CFTimeInterval seconds) CF_SWIFT_NAME(setter:CGEventSource.localEventsSuppressionInterval(self:_:));

extern CFTimeInterval CGEventSourceGetLocalEventsSuppressionInterval(
    CGEventSourceRef _Nullable source) CF_SWIFT_NAME(getter:CGEventSource.localEventsSuppressionInterval(self:));

CF_IMPLICIT_BRIDGING_DISABLED

__END_DECLS

#endif
