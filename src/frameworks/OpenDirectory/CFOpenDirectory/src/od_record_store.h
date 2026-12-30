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

#ifndef _OD_RECORD_STORE_H
#define _OD_RECORD_STORE_H

#include <CoreFoundation/CoreFoundation.h>
#include <stdbool.h>
#include <uuid/uuid.h>

// The attributes of local users and groups that passwd(5) and group(5) have no
// field for, and all attributes of a record that has no user or group id yet.
// One property list per record, in the directories macOS keeps its records in:
// /var/db/dslocal/nodes/Default/{users,groups}/<name>.plist, mode 0600. It
// maps an attribute's full name to the array of its values.
// CFOpenDirectory's local node and opendirectoryd both read it.

#define OD_STORE_GUID CFSTR("dsAttrTypeStandard:GeneratedUID")
#define OD_STORE_HELPER "/usr/libexec/od_record_helper"

enum od_store_verify_result
{
	OD_STORE_VERIFY_WRONG = 0,
	OD_STORE_VERIFY_RIGHT = 1,
	OD_STORE_VERIFY_NO_USER = 2,
};

// Whether a record can have the name
bool od_store_valid_name(const char* name);

// Attributes only root may read
bool od_store_attribute_is_private(CFStringRef key);

// Never NULL; empty if nothing is stored. Non-root callers get no private attributes.
CFMutableDictionaryRef od_store_copy(bool user, const char* name);
// Direct read without the helper, for root and the helper
CFMutableDictionaryRef od_store_copy_raw(bool user, const char* name);
// A copy with the private attributes removed
CFMutableDictionaryRef od_store_public_copy(CFDictionaryRef attributes);

// Removes the file if there is nothing to store. Returns 0 or an errno value
int od_store_write(bool user, const char* name, CFDictionaryRef attributes);

// The names of the records that have something stored
CFArrayRef od_store_copy_names(bool user);

// Held while a record is read, changed and written, in passwd and group too.
// Returns a descriptor for od_store_unlock() or -1 with errno set
int od_store_lock(void);
void od_store_unlock(int lock);

// The UUID of a record that has no GeneratedUID of its own: it carries the id
void od_store_default_uuid(bool user, uint32_t id, uuid_t uuid);

// The record's stored GeneratedUID
bool od_store_copy_uuid(bool user, const char* name, uuid_t uuid);
// The name of the record with this GeneratedUID, which the caller frees, or NULL
char* od_store_name_of_uuid(bool user, const uuid_t uuid);

// The password hash the writer stores, and the verification of the stored one.
// Non-root callers use the helper; it takes the password on a pipe.
CFArrayRef od_store_create_shadow_hash(CFStringRef password);
int od_store_verify_user(const char* name, const char* password, bool* hasHash);
int od_store_verify_password(const char* name, const char* password, bool* hasHash);

#endif
