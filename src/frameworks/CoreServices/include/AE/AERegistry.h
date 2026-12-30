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

#ifndef __AE_AEREGISTRY_H__
#define __AE_AEREGISTRY_H__

#include <AE/AEDataModel.h>

// Descriptor types of the standard Apple event suites
enum {
	// a LongDateTime (CarbonCore/DateTimeUtils.h)
	typeLongDateTime = 'ldt ',
	// a script object
	typeScript = 'scpt',
};


// The Core suite: the class of the standard events, and the event that sets the data of an object
enum {
	kAECoreSuite = 'core',
	kAESetData = 'setd',
};

// The comparison operators of object specifier tests
enum {
	kAEGreaterThan = '>   ',
	kAEGreaterThanEquals = '>=  ',
	kAEEquals = '=   ',
	kAELessThan = '<   ',
	kAELessThanEquals = '<=  ',
	kAEBeginsWith = 'bgwt',
	kAEEndsWith = 'ends',
	kAEContains = 'cont',
};


// The reason attribute of a quit Apple event and the reason codes.
// Values: kAERestart and kAEShutDown are in Apple Technical Q&A QA1134 and
// the archived Processes guide; kAEReallyLogOut is in QA1134; kAELogOut and
// kAEQuitReason are four-character codes from AERegistry.h as listed in the
// clean-room PureDarwin header (PureDarwin/PureDarwin src/Libraries/CoreServices/include/CoreServices/AppleEvents.h,
// MPL-2.0) and Apple documentation (developer.apple.com/documentation/coreservices/kaequitreason).
enum {
	kAEQuitReason = 'why?',
};

enum {
	kAELogOut = 'logo',
	kAEReallyLogOut = 'rlgo',
	kAERestart = 'rest',
	kAEShutDown = 'shut',
};

#endif
