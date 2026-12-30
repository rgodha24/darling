/*
This file is part of Darling.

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
#ifndef _HOST_SDK_H_
#define _HOST_SDK_H_
#include <stdbool.h>
#include <stddef.h>

// The macOS SDK in the active developer directory, or in the Command Line Tools if that has none. An SDK for
// major version "major" (0 for any); of several, the one with the highest version. "exact" is a whole version
// such as "10.13" (NULL for any).
bool host_sdk_find(int major, const char* exact, char* path, size_t size);

// "Version" from the SDK's SDKSettings.plist
bool host_sdk_version(const char* sdk, char* version, size_t size);

#endif
