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

#ifndef _HISERVICES_AXATTRIBUTECONSTANTS_H_
#define _HISERVICES_AXATTRIBUTECONSTANTS_H_

#include <CoreFoundation/CoreFoundation.h>

// Attribute names of the accessibility API. The parameterized text attributes
// have the same names as their NSAccessibility counterparts in AppKit.

// parameterized text attributes
#define kAXLineForIndexParameterizedAttribute             CFSTR("AXLineForIndex")
#define kAXRangeForLineParameterizedAttribute             CFSTR("AXRangeForLine")
#define kAXStringForRangeParameterizedAttribute           CFSTR("AXStringForRange")
#define kAXRangeForPositionParameterizedAttribute         CFSTR("AXRangeForPosition")
#define kAXRangeForIndexParameterizedAttribute            CFSTR("AXRangeForIndex")
#define kAXBoundsForRangeParameterizedAttribute           CFSTR("AXBoundsForRange")
#define kAXRTFForRangeParameterizedAttribute              CFSTR("AXRTFForRange")
#define kAXAttributedStringForRangeParameterizedAttribute CFSTR("AXAttributedStringForRange")
#define kAXStyleRangeForIndexParameterizedAttribute       CFSTR("AXStyleRangeForIndex")

// menu item attributes
#define kAXMenuItemCmdCharAttribute                       CFSTR("AXMenuItemCmdChar")
#define kAXMenuItemCmdVirtualKeyAttribute                 CFSTR("AXMenuItemCmdVirtualKey")
#define kAXMenuItemCmdGlyphAttribute                      CFSTR("AXMenuItemCmdGlyph")
#define kAXMenuItemCmdModifiersAttribute                  CFSTR("AXMenuItemCmdModifiers")
#define kAXMenuItemMarkCharAttribute                      CFSTR("AXMenuItemMarkChar")
#define kAXMenuItemPrimaryUIElementAttribute              CFSTR("AXMenuItemPrimaryUIElement")

// attributes
#define kAXAllowedValuesAttribute                          CFSTR("AXAllowedValues")
#define kAXAlternateUIVisibleAttribute                     CFSTR("AXAlternateUIVisible")
#define kAXCancelButtonAttribute                           CFSTR("AXCancelButton")
#define kAXCellForColumnAndRowParameterizedAttribute       CFSTR("AXCellForColumnAndRow")
#define kAXChildrenAttribute                               CFSTR("AXChildren")
#define kAXClearButtonAttribute                            CFSTR("AXClearButton")
#define kAXCloseButtonAttribute                            CFSTR("AXCloseButton")
#define kAXColumnCountAttribute                            CFSTR("AXColumnCount")
#define kAXColumnHeaderUIElementsAttribute                 CFSTR("AXColumnHeaderUIElements")
#define kAXColumnIndexRangeAttribute                       CFSTR("AXColumnIndexRange")
#define kAXColumnTitlesAttribute                           CFSTR("AXColumnTitles")
#define kAXColumnsAttribute                                CFSTR("AXColumns")
#define kAXContentsAttribute                               CFSTR("AXContents")
#define kAXCriticalValueAttribute                          CFSTR("AXCriticalValue")
#define kAXDecrementButtonAttribute                        CFSTR("AXDecrementButton")
#define kAXDefaultButtonAttribute                          CFSTR("AXDefaultButton")
#define kAXDescription                                     CFSTR("AXDescription")
#define kAXDescriptionAttribute                            CFSTR("AXDescription")
#define kAXDisclosedByRowAttribute                         CFSTR("AXDisclosedByRow")
#define kAXDisclosedRowsAttribute                          CFSTR("AXDisclosedRows")
#define kAXDisclosingAttribute                             CFSTR("AXDisclosing")
#define kAXDisclosureLevelAttribute                        CFSTR("AXDisclosureLevel")
#define kAXDocumentAttribute                               CFSTR("AXDocument")
#define kAXEditedAttribute                                 CFSTR("AXEdited")
#define kAXEnabledAttribute                                CFSTR("AXEnabled")
#define kAXExpandedAttribute                               CFSTR("AXExpanded")
#define kAXExtrasMenuBarAttribute                          CFSTR("AXExtrasMenuBar")
#define kAXFilenameAttribute                               CFSTR("AXFilename")
#define kAXFocusedAttribute                                CFSTR("AXFocused")
#define kAXFocusedUIElementAttribute                       CFSTR("AXFocusedUIElement")
#define kAXFocusedWindowAttribute                          CFSTR("AXFocusedWindow")
#define kAXFrontmostAttribute                              CFSTR("AXFrontmost")
#define kAXFullScreenButtonAttribute                       CFSTR("AXFullScreenButton")
#define kAXGrowAreaAttribute                               CFSTR("AXGrowArea")
#define kAXHandlesAttribute                                CFSTR("AXHandles")
#define kAXHeaderAttribute                                 CFSTR("AXHeader")
#define kAXHelpAttribute                                   CFSTR("AXHelp")
#define kAXHiddenAttribute                                 CFSTR("AXHidden")
#define kAXHorizontalScrollBarAttribute                    CFSTR("AXHorizontalScrollBar")
#define kAXHorizontalUnitDescriptionAttribute              CFSTR("AXHorizontalUnitDescription")
#define kAXHorizontalUnitsAttribute                        CFSTR("AXHorizontalUnits")
#define kAXIdentifierAttribute                             CFSTR("AXIdentifier")
#define kAXIncrementButtonAttribute                        CFSTR("AXIncrementButton")
#define kAXIncrementorAttribute                            CFSTR("AXIncrementor")
#define kAXIndexAttribute                                  CFSTR("AXIndex")
#define kAXInsertionPointLineNumberAttribute               CFSTR("AXInsertionPointLineNumber")
#define kAXLabelUIElementsAttribute                        CFSTR("AXLabelUIElements")
#define kAXLabelValueAttribute                             CFSTR("AXLabelValue")
#define kAXLayoutPointForScreenPointParameterizedAttribute CFSTR("AXLayoutPointForScreenPoint")
#define kAXLayoutSizeForScreenSizeParameterizedAttribute   CFSTR("AXLayoutSizeForScreenSize")
#define kAXLinkedUIElementsAttribute                       CFSTR("AXLinkedUIElements")
#define kAXMainAttribute                                   CFSTR("AXMain")
#define kAXMainWindowAttribute                             CFSTR("AXMainWindow")
#define kAXMarkerTypeAttribute                             CFSTR("AXMarkerType")
#define kAXMarkerTypeDescriptionAttribute                  CFSTR("AXMarkerTypeDescription")
#define kAXMarkerUIElementsAttribute                       CFSTR("AXMarkerUIElements")
#define kAXMatteContentUIElementAttribute                  CFSTR("AXMatteContentUIElement")
#define kAXMatteHoleAttribute                              CFSTR("AXMatteHole")
#define kAXMaxValueAttribute                               CFSTR("AXMaxValue")
#define kAXMenuBarAttribute                                CFSTR("AXMenuBar")
#define kAXMinValueAttribute                               CFSTR("AXMinValue")
#define kAXMinimizeButtonAttribute                         CFSTR("AXMinimizeButton")
#define kAXMinimizedAttribute                              CFSTR("AXMinimized")
#define kAXModalAttribute                                  CFSTR("AXModal")
#define kAXNextContentsAttribute                           CFSTR("AXNextContents")
#define kAXNumberOfCharactersAttribute                     CFSTR("AXNumberOfCharacters")
#define kAXOrderedByRowAttribute                           CFSTR("AXOrderedByRow")
#define kAXOrientationAttribute                            CFSTR("AXOrientation")
#define kAXOverflowButtonAttribute                         CFSTR("AXOverflowButton")
#define kAXParentAttribute                                 CFSTR("AXParent")
#define kAXPlaceholderValueAttribute                       CFSTR("AXPlaceholderValue")
#define kAXPositionAttribute                               CFSTR("AXPosition")
#define kAXPreviousContentsAttribute                       CFSTR("AXPreviousContents")
#define kAXProxyAttribute                                  CFSTR("AXProxy")
#define kAXRoleAttribute                                   CFSTR("AXRole")
#define kAXRoleDescriptionAttribute                        CFSTR("AXRoleDescription")
#define kAXRowCountAttribute                               CFSTR("AXRowCount")
#define kAXRowHeaderUIElementsAttribute                    CFSTR("AXRowHeaderUIElements")
#define kAXRowIndexRangeAttribute                          CFSTR("AXRowIndexRange")
#define kAXRowsAttribute                                   CFSTR("AXRows")
#define kAXScreenPointForLayoutPointParameterizedAttribute CFSTR("AXScreenPointForLayoutPoint")
#define kAXScreenSizeForLayoutSizeParameterizedAttribute   CFSTR("AXScreenSizeForLayoutSize")
#define kAXSearchButtonAttribute                           CFSTR("AXSearchButton")
#define kAXSelectedAttribute                               CFSTR("AXSelected")
#define kAXSelectedCellsAttribute                          CFSTR("AXSelectedCells")
#define kAXSelectedChildrenAttribute                       CFSTR("AXSelectedChildren")
#define kAXSelectedColumnsAttribute                        CFSTR("AXSelectedColumns")
#define kAXSelectedRowsAttribute                           CFSTR("AXSelectedRows")
#define kAXSelectedTextAttribute                           CFSTR("AXSelectedText")
#define kAXSelectedTextRangeAttribute                      CFSTR("AXSelectedTextRange")
#define kAXSelectedTextRangesAttribute                     CFSTR("AXSelectedTextRanges")
#define kAXServesAsTitleForUIElementsAttribute             CFSTR("AXServesAsTitleForUIElements")
#define kAXSharedCharacterRangeAttribute                   CFSTR("AXSharedCharacterRange")
#define kAXSharedFocusElementsAttribute                    CFSTR("AXSharedFocusElements")
#define kAXSharedTextUIElementsAttribute                   CFSTR("AXSharedTextUIElements")
#define kAXShownMenuUIElementAttribute                     CFSTR("AXShownMenuUIElement")
#define kAXSizeAttribute                                   CFSTR("AXSize")
#define kAXSortDirectionAttribute                          CFSTR("AXSortDirection")
#define kAXSplittersAttribute                              CFSTR("AXSplitters")
#define kAXSubroleAttribute                                CFSTR("AXSubrole")
#define kAXTabsAttribute                                   CFSTR("AXTabs")
#define kAXTitleAttribute                                  CFSTR("AXTitle")
#define kAXTitleUIElementAttribute                         CFSTR("AXTitleUIElement")
#define kAXToolbarButtonAttribute                          CFSTR("AXToolbarButton")
#define kAXTopLevelUIElementAttribute                      CFSTR("AXTopLevelUIElement")
#define kAXURLAttribute                                    CFSTR("AXURL")
#define kAXUnitDescriptionAttribute                        CFSTR("AXUnitDescription")
#define kAXUnitsAttribute                                  CFSTR("AXUnits")
#define kAXValueAttribute                                  CFSTR("AXValue")
#define kAXValueDescriptionAttribute                       CFSTR("AXValueDescription")
#define kAXVerticalScrollBarAttribute                      CFSTR("AXVerticalScrollBar")
#define kAXVerticalUnitDescriptionAttribute                CFSTR("AXVerticalUnitDescription")
#define kAXVerticalUnitsAttribute                          CFSTR("AXVerticalUnits")
#define kAXVisibleCellsAttribute                           CFSTR("AXVisibleCells")
#define kAXVisibleCharacterRangeAttribute                  CFSTR("AXVisibleCharacterRange")
#define kAXVisibleChildrenAttribute                        CFSTR("AXVisibleChildren")
#define kAXVisibleColumnsAttribute                         CFSTR("AXVisibleColumns")
#define kAXVisibleRowsAttribute                            CFSTR("AXVisibleRows")
#define kAXWarningValueAttribute                           CFSTR("AXWarningValue")
#define kAXWindowAttribute                                 CFSTR("AXWindow")
#define kAXWindowsAttribute                                CFSTR("AXWindows")
#define kAXZoomButtonAttribute                             CFSTR("AXZoomButton")

#endif
