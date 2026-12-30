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

#ifndef _HISERVICES_AXNOTIFICATIONCONSTANTS_H_
#define _HISERVICES_AXNOTIFICATIONCONSTANTS_H_

#include <CoreFoundation/CoreFoundation.h>

// Notification names of the accessibility API
#define kAXMenuOpenedNotification       CFSTR("AXMenuOpened")
#define kAXMenuClosedNotification       CFSTR("AXMenuClosed")
#define kAXMenuItemSelectedNotification CFSTR("AXMenuItemSelected")

// changes of an application, its windows and its elements
#define kAXAnnouncementRequestedNotification   CFSTR("AXAnnouncementRequested")
#define kAXApplicationActivatedNotification    CFSTR("AXApplicationActivated")
#define kAXApplicationDeactivatedNotification  CFSTR("AXApplicationDeactivated")
#define kAXApplicationHiddenNotification       CFSTR("AXApplicationHidden")
#define kAXApplicationShownNotification        CFSTR("AXApplicationShown")
#define kAXCreatedNotification                 CFSTR("AXCreated")
#define kAXDrawerCreatedNotification           CFSTR("AXDrawerCreated")
#define kAXFocusedUIElementChangedNotification CFSTR("AXFocusedUIElementChanged")
#define kAXFocusedWindowChangedNotification    CFSTR("AXFocusedWindowChanged")
#define kAXHelpTagCreatedNotification          CFSTR("AXHelpTagCreated")
#define kAXLayoutChangedNotification           CFSTR("AXLayoutChanged")
#define kAXMainWindowChangedNotification       CFSTR("AXMainWindowChanged")
#define kAXMovedNotification                   CFSTR("AXMoved")
#define kAXResizedNotification                 CFSTR("AXResized")
#define kAXRowCollapsedNotification            CFSTR("AXRowCollapsed")
#define kAXRowCountChangedNotification         CFSTR("AXRowCountChanged")
#define kAXRowExpandedNotification             CFSTR("AXRowExpanded")
#define kAXSelectedCellsChangedNotification    CFSTR("AXSelectedCellsChanged")
#define kAXSelectedChildrenChangedNotification CFSTR("AXSelectedChildrenChanged")
#define kAXSelectedChildrenMovedNotification   CFSTR("AXSelectedChildrenMoved")
#define kAXSelectedColumnsChangedNotification  CFSTR("AXSelectedColumnsChanged")
#define kAXSelectedRowsChangedNotification     CFSTR("AXSelectedRowsChanged")
#define kAXSelectedTextChangedNotification     CFSTR("AXSelectedTextChanged")
#define kAXSheetCreatedNotification            CFSTR("AXSheetCreated")
#define kAXTitleChangedNotification            CFSTR("AXTitleChanged")
#define kAXUIElementDestroyedNotification      CFSTR("AXUIElementDestroyed")
#define kAXUnitsChangedNotification            CFSTR("AXUnitsChanged")
#define kAXValueChangedNotification            CFSTR("AXValueChanged")
#define kAXWindowCreatedNotification           CFSTR("AXWindowCreated")
#define kAXWindowDeminiaturizedNotification    CFSTR("AXWindowDeminiaturized")
#define kAXWindowMiniaturizedNotification      CFSTR("AXWindowMiniaturized")
#define kAXWindowMovedNotification             CFSTR("AXWindowMoved")
#define kAXWindowResizedNotification           CFSTR("AXWindowResized")

// keys of the information that comes with an announcement
#define kAXAnnouncementKey CFSTR("AXAnnouncementKey")
#define kAXPriorityKey     CFSTR("AXPriorityKey")
#define kAXUIElementsKey   CFSTR("AXUIElementsKey")

#endif
