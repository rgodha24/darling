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

/*
 The local directory node.

 Sessions, nodes, records and queries are CF types, so they can be retained,
 released and wrapped by the OpenDirectory.framework classes. There is one
 node, "/Local/Default", which serves the user and group accounts that
 Libinfo knows about (getpwnam_r(), getgrnam_r() and their enumerators).
 "/Search" is the search node and, with nothing else configured, finds
 exactly what the local node holds. "/Configure" has a record for every
 standard attribute type and record type, and nothing else.

 What passwd(5) and group(5) have a field for is kept there, where Libinfo
 reads it, and everything else in od_record_store.h's files. A record that
 has no user or group id yet is only in those, so getpwnam() does not find
 it until it has one.

 Records are snapshots of the account taken when the record is copied. A
 change is written at once and starts from what is stored then. Password
 hashes are never kept in a record or returned as an attribute.
*/

#include "../include/generated-stubs.h"
#include <CFOpenDirectory/CFOpenDirectoryPriv.h>
#include <CFOpenDirectory/CFOpenDirectoryConstants.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreFoundation/CFRuntime.h>
#include <dispatch/dispatch.h>
#include "od_passwd_file.h"
#include "od_record_store.h"

#include <CommonCrypto/CommonCrypto.h>
#include <CommonCrypto/CommonKeyDerivation.h>
#include <CommonCrypto/CommonRandom.h>
#include <errno.h>
#include <grp.h>
#include <pthread.h>
#include <pwd.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <uuid/uuid.h>

const CFStringRef kODErrorDomainFramework = CFSTR("com.apple.OpenDirectory");

#define LOCAL_NODE_NAME CFSTR("/Local/Default")
#define SEARCH_NODE_NAME CFSTR("/Search")
#define CONFIGURE_NODE_NAME CFSTR("/Configure")

// In constants.c; they end with NULL
extern const CFStringRef* const od_standard_attribute_types[];
extern const CFStringRef* const od_standard_record_types[];

// Bit that turns a match type into its case-insensitive variant
// (kODMatchInsensitiveEqualTo is kODMatchEqualTo | 0x100).
#define MATCH_INSENSITIVE_BIT 0x0100

struct __ODSession
{
	CFRuntimeBase base;
};

struct __ODNode
{
	CFRuntimeBase base;
	CFStringRef name;
	// an administrator's credentials were given for it
	bool authenticated;
};

struct __ODRecord
{
	CFRuntimeBase base;
	CFStringRef recordType;
	CFStringRef recordName;
	// attribute name -> CFArray of CFString values
	CFDictionaryRef attributes;
	// UniqueID of a user record, -1 for other records
	long long uid;
	bool authenticated;
};

struct __ODQuery
{
	CFRuntimeBase base;
	ODNodeRef node;
	CFArrayRef recordTypes;
	CFStringRef attribute;
	ODMatchType matchType;
	CFArrayRef values;
	CFIndex maxResults;
	// Asynchronous delivery, see ODQuerySetDispatchQueue(); all guarded by queryLock
	ODQueryCallback callback;
	void* callbackInfo;
	dispatch_queue_t queue;
};

#pragma mark - CF classes

static void nodeFinalize(CFTypeRef cf)
{
	struct __ODNode* node = (struct __ODNode*) cf;
	if (node->name)
		CFRelease(node->name);
}

static void recordFinalize(CFTypeRef cf)
{
	struct __ODRecord* record = (struct __ODRecord*) cf;
	if (record->recordType)
		CFRelease(record->recordType);
	if (record->recordName)
		CFRelease(record->recordName);
	if (record->attributes)
		CFRelease(record->attributes);
}

static void queryFinalize(CFTypeRef cf)
{
	struct __ODQuery* query = (struct __ODQuery*) cf;
	if (query->node)
		CFRelease(query->node);
	if (query->recordTypes)
		CFRelease(query->recordTypes);
	if (query->attribute)
		CFRelease(query->attribute);
	if (query->values)
		CFRelease(query->values);
	if (query->queue)
		dispatch_release(query->queue);
}

static const CFRuntimeClass sessionClass = { 0, "ODSession", NULL, NULL, NULL, NULL, NULL, NULL, NULL };
static const CFRuntimeClass nodeClass = { 0, "ODNode", NULL, NULL, nodeFinalize, NULL, NULL, NULL, NULL };
static const CFRuntimeClass recordClass = { 0, "ODRecord", NULL, NULL, recordFinalize, NULL, NULL, NULL, NULL };
static const CFRuntimeClass queryClass = { 0, "ODQuery", NULL, NULL, queryFinalize, NULL, NULL, NULL, NULL };

static CFTypeID sessionTypeID, nodeTypeID, recordTypeID, queryTypeID;
// Guards the attributes of records, which ODRecordSetValue() can replace
static pthread_mutex_t recordLock = PTHREAD_MUTEX_INITIALIZER;

static pthread_once_t classesOnce = PTHREAD_ONCE_INIT;

static void registerClasses(void)
{
	sessionTypeID = _CFRuntimeRegisterClass(&sessionClass);
	nodeTypeID = _CFRuntimeRegisterClass(&nodeClass);
	recordTypeID = _CFRuntimeRegisterClass(&recordClass);
	queryTypeID = _CFRuntimeRegisterClass(&queryClass);
}

static void* createInstance(CFAllocatorRef allocator, const CFTypeID* typeID, size_t size)
{
	pthread_once(&classesOnce, registerClasses);
	return (void*) _CFRuntimeCreateInstance(allocator, *typeID, size - sizeof(CFRuntimeBase), NULL);
}

CFTypeID ODSessionGetTypeID(void)
{
	pthread_once(&classesOnce, registerClasses);
	return sessionTypeID;
}

CFTypeID ODNodeGetTypeID(void)
{
	pthread_once(&classesOnce, registerClasses);
	return nodeTypeID;
}

CFTypeID ODRecordGetTypeID(void)
{
	pthread_once(&classesOnce, registerClasses);
	return recordTypeID;
}

CFTypeID ODQueryGetTypeID(void)
{
	pthread_once(&classesOnce, registerClasses);
	return queryTypeID;
}

static bool isA(CFTypeRef object, CFTypeID typeID)
{
	return object != NULL && CFGetTypeID(object) == typeID;
}

#pragma mark - Helpers

static void setError(CFErrorRef* error, CFIndex code)
{
	if (error != NULL)
		*error = CFErrorCreate(kCFAllocatorDefault, kODErrorDomainFramework, code, NULL);
}

static void clearError(CFErrorRef* error)
{
	if (error != NULL)
		*error = NULL;
}

static CFStringRef createString(const char* s)
{
	return CFStringCreateWithCString(kCFAllocatorDefault, s, kCFStringEncodingUTF8);
}

// Returns a malloc'ed UTF-8 copy of the string
static char* copyCString(CFStringRef s)
{
	if (!isA(s, CFStringGetTypeID()))
		return NULL;

	CFIndex max = CFStringGetMaximumSizeForEncoding(CFStringGetLength(s), kCFStringEncodingUTF8) + 1;
	char* buffer = malloc(max);
	if (buffer != NULL && !CFStringGetCString(s, buffer, max, kCFStringEncodingUTF8))
	{
		free(buffer);
		buffer = NULL;
	}
	return buffer;
}

// Stores a single value for the attribute; consumes the value
static void addValue(CFMutableDictionaryRef attributes, CFStringRef attribute, CFStringRef value)
{
	if (value == NULL)
		return;

	CFArrayRef array = CFArrayCreate(kCFAllocatorDefault, (const void**) &value, 1, &kCFTypeArrayCallBacks);
	CFDictionarySetValue(attributes, attribute, array);
	CFRelease(array);
	CFRelease(value);
}

static void addCString(CFMutableDictionaryRef attributes, CFStringRef attribute, const char* value)
{
	if (value != NULL && value[0] != '\0')
		addValue(attributes, attribute, createString(value));
}

static void addNumber(CFMutableDictionaryRef attributes, CFStringRef attribute, long long value)
{
	addValue(attributes, attribute, CFStringCreateWithFormat(kCFAllocatorDefault, NULL, CFSTR("%lld"), value));
}

static void addUUID(CFMutableDictionaryRef attributes, const uuid_t uuid)
{
	uuid_string_t text;
	uuid_unparse_upper(uuid, text);
	addCString(attributes, kODAttributeTypeGUID, text);
}

static bool isRecordType(CFTypeRef type, CFStringRef wanted)
{
	return isA(type, CFStringGetTypeID()) && CFEqual(type, wanted);
}

static bool isSupportedRecordType(CFTypeRef type)
{
	return isRecordType(type, kODRecordTypeUsers) || isRecordType(type, kODRecordTypeGroups);
}

static ODRecordRef createRecord(CFStringRef recordType, CFMutableDictionaryRef attributes, const char* name)
{
	struct __ODRecord* record = createInstance(kCFAllocatorDefault, &recordTypeID, sizeof(struct __ODRecord));
	if (record == NULL)
		return NULL;

	addValue(attributes, kODAttributeTypeRecordType, CFStringCreateCopy(kCFAllocatorDefault, recordType));
	// Records found through the search node also live in the local node.
	addValue(attributes, kODAttributeTypeMetaNodeLocation, CFStringCreateCopy(kCFAllocatorDefault, LOCAL_NODE_NAME));

	record->uid = -1;
	record->recordType = CFStringCreateCopy(kCFAllocatorDefault, recordType);
	record->recordName = createString(name);
	record->attributes = CFDictionaryCreateCopy(kCFAllocatorDefault, attributes);
	return record;
}

// The gecos field of an account holds comma separated parts: the full name,
// the office (building), the office phone and the home phone.
static CFStringRef const* gecosAttributes(void)
{
	static CFStringRef attributes[4];
	attributes[0] = kODAttributeTypeFullName;
	attributes[1] = kODAttributeTypeBuilding;
	attributes[2] = kODAttributeTypePhoneNumber;
	attributes[3] = kODAttributeTypeHomePhoneNumber;
	return attributes;
}

static void addGecos(CFMutableDictionaryRef attributes, const char* gecos)
{
	CFStringRef const* names = gecosAttributes();

	if (gecos == NULL)
		return;
	for (int i = 0; i < 4; i++)
	{
		const char* end = i < 3 ? strchr(gecos, ',') : NULL;
		size_t length = end != NULL ? (size_t) (end - gecos) : strlen(gecos);

		if (length > 0)
			addValue(attributes, names[i], CFStringCreateWithBytes(kCFAllocatorDefault,
					(const UInt8*) gecos, length, kCFStringEncodingUTF8, false));
		if (end == NULL)
			break;
		gecos = end + 1;
	}
}

// The hash of a user's password, in the format of macOS: a property list with
// the parameters of PBKDF2. It is only ever read here.
#define SHADOW_HASH CFSTR("dsAttrTypeNative:ShadowHashData")
#define SHADOW_HASH_TYPE CFSTR("SALTED-SHA512-PBKDF2")

static void setStoredAttribute(const void* key, const void* value, void* attributes)
{
	if (isA(key, CFStringGetTypeID()) && isA(value, CFArrayGetTypeID()) && !CFEqual(key, SHADOW_HASH))
		CFDictionarySetValue(attributes, key, value);
}

static void addStored(CFMutableDictionaryRef attributes, bool user, const char* name)
{
	CFDictionaryRef stored = od_store_copy(user, name);
	CFDictionaryApplyFunction(stored, setStoredAttribute, attributes);
	CFRelease(stored);
}

static ODRecordRef createUserRecord(const struct passwd* pw)
{
	CFMutableDictionaryRef attributes = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
			&kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	uuid_t uuid;

	addCString(attributes, kODAttributeTypeRecordName, pw->pw_name);
	addNumber(attributes, kODAttributeTypeUniqueID, (int) pw->pw_uid);
	addNumber(attributes, kODAttributeTypePrimaryGroupID, (int) pw->pw_gid);
	addGecos(attributes, pw->pw_gecos);
	addCString(attributes, kODAttributeTypeNFSHomeDirectory, pw->pw_dir);
	addCString(attributes, kODAttributeTypeUserShell, pw->pw_shell);
	od_store_default_uuid(true, pw->pw_uid, uuid);
	addUUID(attributes, uuid);
	addStored(attributes, true, pw->pw_name);

	ODRecordRef record = createRecord(kODRecordTypeUsers, attributes, pw->pw_name);
	if (record != NULL)
		record->uid = (long long) pw->pw_uid;
	CFRelease(attributes);
	return record;
}

static ODRecordRef createGroupRecord(const struct group* gr)
{
	CFMutableDictionaryRef attributes = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
			&kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	uuid_t uuid;

	addCString(attributes, kODAttributeTypeRecordName, gr->gr_name);
	addNumber(attributes, kODAttributeTypePrimaryGroupID, (int) gr->gr_gid);
	od_store_default_uuid(false, gr->gr_gid, uuid);
	addUUID(attributes, uuid);

	if (gr->gr_mem != NULL && gr->gr_mem[0] != NULL)
	{
		CFMutableArrayRef members = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
		for (char** member = gr->gr_mem; *member != NULL; member++)
		{
			CFStringRef value = createString(*member);
			if (value != NULL)
			{
				CFArrayAppendValue(members, value);
				CFRelease(value);
			}
		}
		CFDictionarySetValue(attributes, kODAttributeTypeGroupMembership, members);
		CFRelease(members);
	}

	addStored(attributes, false, gr->gr_name);
	ODRecordRef record = createRecord(kODRecordTypeGroups, attributes, gr->gr_name);
	CFRelease(attributes);
	return record;
}

// A record that Libinfo does not know because it has no id yet, or NULL
static ODRecordRef createStoredRecord(CFTypeRef recordType, const char* name)
{
	CFMutableDictionaryRef attributes = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
			&kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	ODRecordRef record = NULL;

	addStored(attributes, isRecordType(recordType, kODRecordTypeUsers), name);
	if (CFDictionaryGetCount(attributes) > 0)
	{
		if (!CFDictionaryContainsKey(attributes, kODAttributeTypeRecordName))
			addCString(attributes, kODAttributeTypeRecordName, name);
		record = createRecord(recordType, attributes, name);
	}
	CFRelease(attributes);
	return record;
}

// getpwent()/getgrent() keep process-wide iteration state
static pthread_mutex_t enumerationLock = PTHREAD_MUTEX_INITIALIZER;

static void appendRecord(CFMutableArrayRef records, ODRecordRef record)
{
	if (record != NULL)
	{
		CFArrayAppendValue(records, record);
		CFRelease(record);
	}
}

static bool haveRecordNamed(CFArrayRef records, CFStringRef name)
{
	for (CFIndex i = 0; i < CFArrayGetCount(records); i++)
	{
		if (CFEqual(((ODRecordRef) CFArrayGetValueAtIndex(records, i))->recordName, name))
			return true;
	}
	return false;
}

// All records of the type, in the order Libinfo enumerates them
static CFArrayRef copyAllRecords(CFTypeRef recordType)
{
	CFMutableArrayRef records = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);

	pthread_mutex_lock(&enumerationLock);
	if (isRecordType(recordType, kODRecordTypeUsers))
	{
		struct passwd* pw;
		setpwent();
		while ((pw = getpwent()) != NULL)
			appendRecord(records, createUserRecord(pw));
		endpwent();
	}
	else if (isRecordType(recordType, kODRecordTypeGroups))
	{
		struct group* gr;
		setgrent();
		while ((gr = getgrent()) != NULL)
			appendRecord(records, createGroupRecord(gr));
		endgrent();
	}
	pthread_mutex_unlock(&enumerationLock);

	if (isSupportedRecordType(recordType))
	{
		CFArrayRef stored = od_store_copy_names(isRecordType(recordType, kODRecordTypeUsers));
		for (CFIndex i = 0; i < CFArrayGetCount(stored); i++)
		{
			CFStringRef name = CFArrayGetValueAtIndex(stored, i);
			char* cname = haveRecordNamed(records, name) ? NULL : copyCString(name);
			if (cname != NULL)
				appendRecord(records, createStoredRecord(recordType, cname));
			free(cname);
		}
		CFRelease(stored);
	}

	return records;
}

// Record names are matched without regard to case, as the directory schema
// defines for them; this finds "Admin" when the account is "admin".
static ODRecordRef copyRecordIgnoringCase(CFTypeRef recordType, CFStringRef name)
{
	CFArrayRef all = copyAllRecords(recordType);
	ODRecordRef found = NULL;

	for (CFIndex i = 0; i < CFArrayGetCount(all) && found == NULL; i++)
	{
		ODRecordRef record = (ODRecordRef) CFArrayGetValueAtIndex(all, i);
		if (record->recordName != NULL
			&& CFStringCompare(record->recordName, name, kCFCompareCaseInsensitive) == kCFCompareEqualTo)
			found = (ODRecordRef) CFRetain(record);
	}

	CFRelease(all);
	return found;
}

static ODRecordRef copyRecordNamed(CFTypeRef recordType, CFStringRef name)
{
	char* cname = copyCString(name);
	ODRecordRef record = NULL;
	size_t size = 4096;

	if (cname == NULL)
		return NULL;

	for (;;)
	{
		char* buffer = malloc(size);
		int err;

		if (buffer == NULL)
			break;

		if (isRecordType(recordType, kODRecordTypeUsers))
		{
			struct passwd pw, *result = NULL;
			err = getpwnam_r(cname, &pw, buffer, size, &result);
			if (err == 0 && result != NULL)
				record = createUserRecord(result);
		}
		else
		{
			struct group gr, *result = NULL;
			err = getgrnam_r(cname, &gr, buffer, size, &result);
			if (err == 0 && result != NULL)
				record = createGroupRecord(result);
		}

		free(buffer);
		if (err != ERANGE || size >= 1024 * 1024)
			break;
		size *= 2;
	}

	if (record == NULL)
		record = createStoredRecord(recordType, cname);
	free(cname);

	if (record == NULL)
		record = copyRecordIgnoringCase(recordType, name);
	return record;
}

#pragma mark - Session

ODSessionRef ODSessionCreate(CFAllocatorRef allocator, CFDictionaryRef options, CFErrorRef* error)
{
	(void) options;

	ODSessionRef session = createInstance(allocator, &sessionTypeID, sizeof(struct __ODSession));
	if (session == NULL)
		setError(error, kODErrorRecordParameterError);
	else
		clearError(error);
	return session;
}

CFArrayRef ODSessionCopyNodeNames(CFAllocatorRef allocator, ODSessionRef session, CFErrorRef* error)
{
	(void) session;
	const void* names[] = { LOCAL_NODE_NAME, SEARCH_NODE_NAME };

	clearError(error);
	return CFArrayCreate(allocator, names, 2, &kCFTypeArrayCallBacks);
}

#pragma mark - Node

static ODNodeRef createNode(CFAllocatorRef allocator, CFStringRef name)
{
	struct __ODNode* node = createInstance(allocator, &nodeTypeID, sizeof(struct __ODNode));
	if (node != NULL)
		node->name = CFRetain(name);
	return node;
}

ODNodeRef ODNodeCreateWithName(CFAllocatorRef allocator, ODSessionRef session, CFStringRef nodeName, CFErrorRef* error)
{
	(void) session;

	if (isA(nodeName, CFStringGetTypeID()))
	{
		if (CFEqual(nodeName, LOCAL_NODE_NAME))
		{
			clearError(error);
			return createNode(allocator, LOCAL_NODE_NAME);
		}
		if (CFEqual(nodeName, SEARCH_NODE_NAME))
		{
			clearError(error);
			return createNode(allocator, SEARCH_NODE_NAME);
		}
		if (CFEqual(nodeName, CONFIGURE_NODE_NAME))
		{
			clearError(error);
			return createNode(allocator, CONFIGURE_NODE_NAME);
		}
	}

	setError(error, kODErrorNodeUnknownName);
	return NULL;
}

ODNodeRef ODNodeCreateWithNodeType(CFAllocatorRef allocator, ODSessionRef session, ODNodeType nodeType, CFErrorRef* error)
{
	(void) session;

	switch (nodeType)
	{
		case kODNodeTypeLocalNodes:
			clearError(error);
			return createNode(allocator, LOCAL_NODE_NAME);
		case kODNodeTypeAuthentication:
		case kODNodeTypeNetwork:
			clearError(error);
			return createNode(allocator, SEARCH_NODE_NAME);
		case kODNodeTypeConfigure:
			clearError(error);
			return createNode(allocator, CONFIGURE_NODE_NAME);
		default:
			setError(error, kODErrorNodeUnknownType);
			return NULL;
	}
}

CFStringRef ODNodeGetName(ODNodeRef node)
{
	return isA(node, ODNodeGetTypeID()) ? node->name : NULL;
}

static bool isSearchNode(ODNodeRef node)
{
	return CFEqual(node->name, SEARCH_NODE_NAME);
}

static bool isConfigureNode(ODNodeRef node)
{
	return CFEqual(node->name, CONFIGURE_NODE_NAME);
}

static bool nodeHasRecordType(ODNodeRef node, CFTypeRef type)
{
	if (isConfigureNode(node))
		return isRecordType(type, kODRecordTypeAttributeTypes) || isRecordType(type, kODRecordTypeRecordTypes);
	return isSupportedRecordType(type);
}

// All records of the type in the configuration node
static CFArrayRef copyConfiguredTypes(CFStringRef recordType)
{
	const CFStringRef* const* types = CFEqual(recordType, kODRecordTypeAttributeTypes) ? od_standard_attribute_types
		: od_standard_record_types;
	CFMutableArrayRef records = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);

	for (; *types != NULL; types++)
	{
		char* name = copyCString(**types);
		CFMutableDictionaryRef attributes = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
				&kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
		addCString(attributes, kODAttributeTypeRecordName, name);
		ODRecordRef record = createRecord(recordType, attributes, name);
		if (record != NULL)
		{
			CFArrayAppendValue(records, record);
			CFRelease(record);
		}
		CFRelease(attributes);
		free(name);
	}
	return records;
}

CFArrayRef ODNodeCopySubnodeNames(ODNodeRef node, CFErrorRef* error)
{
	if (!isA(node, ODNodeGetTypeID()))
	{
		setError(error, kODErrorRecordParameterError);
		return NULL;
	}

	// The search node searches the local node; the local node has none.
	if (isSearchNode(node))
	{
		const void* names[] = { LOCAL_NODE_NAME };
		clearError(error);
		return CFArrayCreate(kCFAllocatorDefault, names, 1, &kCFTypeArrayCallBacks);
	}

	setError(error, kODErrorPluginOperationNotSupported);
	return NULL;
}

CFArrayRef ODNodeCopyUnreachableSubnodeNames(ODNodeRef node, CFErrorRef* error)
{
	if (!isA(node, ODNodeGetTypeID()))
	{
		setError(error, kODErrorRecordParameterError);
		return NULL;
	}

	// NULL without an error means that every subnode is reachable.
	if (isSearchNode(node))
	{
		clearError(error);
		return NULL;
	}

	setError(error, kODErrorPluginOperationNotSupported);
	return NULL;
}

CFArrayRef ODNodeCopySupportedRecordTypes(ODNodeRef node, CFErrorRef* error)
{
	const void* local[] = { kODRecordTypeUsers, kODRecordTypeGroups };
	const void* configure[] = { kODRecordTypeAttributeTypes, kODRecordTypeRecordTypes };

	if (!isA(node, ODNodeGetTypeID()))
	{
		setError(error, kODErrorRecordParameterError);
		return NULL;
	}

	clearError(error);
	return CFArrayCreate(kCFAllocatorDefault, isConfigureNode(node) ? configure : local, 2, &kCFTypeArrayCallBacks);
}

CFArrayRef ODNodeCopySupportedAttributes(ODNodeRef node, ODRecordType recordType, CFErrorRef* error)
{
	// The ones with a meaning here; a record can have any others too
	const void* shared[] = { kODAttributeTypeRecordName, kODAttributeTypeRecordType, kODAttributeTypeMetaNodeLocation,
		kODAttributeTypeGUID, kODAttributeTypeFullName, kODAttributeTypePassword, kODAttributeTypePrimaryGroupID };
	const void* user[] = { kODAttributeTypeUniqueID, kODAttributeTypeNFSHomeDirectory, kODAttributeTypeUserShell,
		kODAttributeTypeBuilding, kODAttributeTypePhoneNumber, kODAttributeTypeHomePhoneNumber,
		kODAttributeTypeAuthenticationAuthority };
	const void* group[] = { kODAttributeTypeGroupMembership, kODAttributeTypeGroupMembers, kODAttributeTypeNestedGroups };

	if (!isA(node, ODNodeGetTypeID()) || (recordType != NULL && !isSupportedRecordType(recordType)))
	{
		setError(error, isA(node, ODNodeGetTypeID()) ? kODErrorRecordInvalidType : kODErrorRecordParameterError);
		return NULL;
	}

	CFMutableArrayRef attributes = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
	for (int i = 0; i < 7; i++)
		CFArrayAppendValue(attributes, shared[i]);
	for (int i = 0; i < 7 && (recordType == NULL || CFEqual(recordType, kODRecordTypeUsers)); i++)
		CFArrayAppendValue(attributes, user[i]);
	for (int i = 0; i < 3 && (recordType == NULL || CFEqual(recordType, kODRecordTypeGroups)); i++)
		CFArrayAppendValue(attributes, group[i]);
	clearError(error);
	return attributes;
}

CFDictionaryRef ODNodeCopyDetails(ODNodeRef node, CFArrayRef keys, CFErrorRef* error)
{
	if (!isA(node, ODNodeGetTypeID()) || (keys != NULL && !isA(keys, CFArrayGetTypeID())))
	{
		setError(error, kODErrorRecordParameterError);
		return NULL;
	}

	CFMutableDictionaryRef details = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
			&kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	const void* local[] = { CFSTR("Local"), CFSTR("Default") };
	const void* other = isSearchNode(node) ? CFSTR("Search") : CFSTR("Configure");
	bool readOnly = isSearchNode(node) || isConfigureNode(node);
	CFArrayRef path = CFArrayCreate(kCFAllocatorDefault, readOnly ? &other : local, readOnly ? 1 : 2, &kCFTypeArrayCallBacks);
	CFDictionarySetValue(details, kODAttributeTypeNodePath, path);
	CFRelease(path);
	addCString(details, kODAttributeTypeReadOnlyNode, readOnly ? "ReadOnly" : "ReadWrite");
	CFArrayRef types = ODNodeCopySupportedRecordTypes(node, NULL);
	CFDictionarySetValue(details, kODAttributeTypeRecordType, types);
	CFRelease(types);
	if (isSearchNode(node))
		addValue(details, kODAttributeTypeSearchPath, CFStringCreateCopy(kCFAllocatorDefault, LOCAL_NODE_NAME));

	if (keys != NULL && !CFArrayContainsValue(keys, CFRangeMake(0, CFArrayGetCount(keys)), kODAttributeTypeAllAttributes))
	{
		const void* all[] = { kODAttributeTypeNodePath, kODAttributeTypeReadOnlyNode, kODAttributeTypeRecordType,
			kODAttributeTypeSearchPath };
		for (int i = 0; i < 4; i++)
		{
			if (!CFArrayContainsValue(keys, CFRangeMake(0, CFArrayGetCount(keys)), all[i]))
				CFDictionaryRemoveValue(details, all[i]);
		}
	}
	clearError(error);
	return details;
}

ODRecordRef ODNodeCopyRecord(ODNodeRef node, ODRecordType recordType, CFStringRef recordName, CFTypeRef attributes, CFErrorRef* error)
{
	// Records always carry every attribute this node has, so the requested
	// set is only a hint.
	(void) attributes;

	if (!isA(node, ODNodeGetTypeID()) || !isA(recordName, CFStringGetTypeID()))
	{
		setError(error, kODErrorRecordParameterError);
		return NULL;
	}
	if (!nodeHasRecordType(node, recordType))
	{
		setError(error, kODErrorRecordAttributeUnknownType);
		return NULL;
	}

	// A record that does not exist is not an error.
	clearError(error);
	ODRecordRef record = NULL;
	if (isConfigureNode(node))
	{
		CFArrayRef all = copyConfiguredTypes(recordType);
		for (CFIndex i = 0; i < CFArrayGetCount(all) && record == NULL; i++)
		{
			ODRecordRef candidate = (ODRecordRef) CFArrayGetValueAtIndex(all, i);
			if (CFEqual(candidate->recordName, recordName))
				record = (ODRecordRef) CFRetain(candidate);
		}
		CFRelease(all);
	}
	else
		record = copyRecordNamed(recordType, recordName);
	if (record != NULL)
		record->authenticated = node->authenticated;
	return record;
}

#pragma mark - Record

CFStringRef ODRecordGetRecordType(ODRecordRef record)
{
	return isA(record, ODRecordGetTypeID()) ? record->recordType : NULL;
}

CFStringRef ODRecordGetRecordName(ODRecordRef record)
{
	return isA(record, ODRecordGetTypeID()) ? record->recordName : NULL;
}

CFArrayRef ODRecordCopyValues(ODRecordRef record, ODAttributeType attribute, CFErrorRef* error)
{
	if (!isA(record, ODRecordGetTypeID()) || !isA(attribute, CFStringGetTypeID()))
	{
		setError(error, kODErrorRecordParameterError);
		return NULL;
	}

	// An attribute the record does not have yields NULL without an error.
	clearError(error);
	pthread_mutex_lock(&recordLock);
	CFArrayRef values = CFDictionaryGetValue(record->attributes, attribute);
	if (values != NULL)
		CFRetain(values);
	pthread_mutex_unlock(&recordLock);
	return values;
}

struct copyDetailsContext
{
	CFMutableDictionaryRef details;
	bool standard;
	bool native;
};

static void copyMatchingAttribute(const void* key, const void* value, void* rawContext)
{
	struct copyDetailsContext* ctx = rawContext;
	if (!isA(key, CFStringGetTypeID()))
		return;
	if ((ctx->standard && CFStringHasPrefix(key, CFSTR("dsAttrTypeStandard:")))
		|| (ctx->native && CFStringHasPrefix(key, CFSTR("dsAttrTypeNative:"))))
	{
		CFDictionarySetValue(ctx->details, key, value);
	}
}

CFDictionaryRef ODRecordCopyDetails(ODRecordRef record, CFArrayRef attributes, CFErrorRef* error)
{
	if (!isA(record, ODRecordGetTypeID()) || (attributes != NULL && !isA(attributes, CFArrayGetTypeID())))
	{
		setError(error, kODErrorRecordParameterError);
		return NULL;
	}

	clearError(error);
	pthread_mutex_lock(&recordLock);
	bool all = (attributes == NULL);
	CFIndex count = all ? 0 : CFArrayGetCount(attributes);
	bool standard = false;
	bool native = false;
	for (CFIndex i = 0; !all && i < count; i++)
	{
		CFTypeRef attribute = CFArrayGetValueAtIndex(attributes, i);
		if (!isA(attribute, CFStringGetTypeID()))
			continue;
		if (CFEqual(attribute, kODAttributeTypeAllAttributes))
		{
			all = true;
			break;
		}
		if (CFEqual(attribute, kODAttributeTypeStandardOnly))
			standard = true;
		else if (CFEqual(attribute, kODAttributeTypeNativeOnly))
			native = true;
	}

	if (all)
	{
		CFDictionaryRef copy = CFDictionaryCreateCopy(kCFAllocatorDefault, record->attributes);
		pthread_mutex_unlock(&recordLock);
		return copy;
	}

	CFMutableDictionaryRef details = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
			&kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	if (details == NULL)
	{
		pthread_mutex_unlock(&recordLock);
		return NULL;
	}

	for (CFIndex i = 0; i < count; i++)
	{
		CFTypeRef attribute = CFArrayGetValueAtIndex(attributes, i);
		if (!isA(attribute, CFStringGetTypeID())
			|| CFEqual(attribute, kODAttributeTypeStandardOnly)
			|| CFEqual(attribute, kODAttributeTypeNativeOnly))
			continue;
		CFTypeRef values = CFDictionaryGetValue(record->attributes, attribute);
		if (values != NULL)
			CFDictionarySetValue(details, attribute, values);
	}

	if (standard || native)
	{
		struct copyDetailsContext ctx = { details, standard, native };
		CFDictionaryApplyFunction(record->attributes, copyMatchingAttribute, &ctx);
	}

	pthread_mutex_unlock(&recordLock);
	return details;
}

bool ODRecordAuthenticationAllowed(ODRecordRef record, CFErrorRef* error)
{
	if (!isA(record, ODRecordGetTypeID()) || !isRecordType(record->recordType, kODRecordTypeUsers))
	{
		setError(error, kODErrorRecordParameterError);
		return false;
	}

	// No account policies are kept, so any user may try to authenticate.
	clearError(error);
	return true;
}

// crypt() returns a static buffer
static pthread_mutex_t cryptLock = PTHREAD_MUTEX_INITIALIZER;

static bool constantTimeEquals(const char* a, const char* b)
{
	size_t la = strlen(a), lb = strlen(b);
	unsigned char diff = (la != lb);

	for (size_t i = 0; i < la && i < lb; i++)
		diff |= (unsigned char) (a[i] ^ b[i]);
	return diff == 0;
}

static CFDataRef createHash(CFStringRef password, CFDataRef salt, long rounds, CFIndex length)
{
	char* text = copyCString(password);
	CFMutableDataRef hash = CFDataCreateMutable(kCFAllocatorDefault, length);
	CFDataSetLength(hash, length);

	bool ok = text != NULL && CCKeyDerivationPBKDF(kCCPBKDF2, text, strlen(text), CFDataGetBytePtr(salt), CFDataGetLength(salt),
			kCCPRFHmacAlgSHA512, (unsigned) rounds, CFDataGetMutableBytePtr(hash), length) == kCCSuccess;
	if (text != NULL)
	{
		memset(text, 0, strlen(text));
		free(text);
	}
	if (!ok)
	{
		CFRelease(hash);
		return NULL;
	}
	return hash;
}

// The value of SHADOW_HASH for a new password
static CFArrayRef createShadowHash(CFStringRef password)
{
	enum { saltLength = 32, hashLength = 128, rounds = 100000 };
	CFMutableDataRef salt = CFDataCreateMutable(kCFAllocatorDefault, saltLength);
	CFDataRef hash = NULL;
	CFArrayRef values = NULL;

	CFDataSetLength(salt, saltLength);
	if (CCRandomGenerateBytes(CFDataGetMutableBytePtr(salt), saltLength) == kCCSuccess)
		hash = createHash(password, salt, rounds, hashLength);
	if (hash != NULL)
	{
		int count = rounds;
		CFNumberRef iterations = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &count);
		const void* keys[] = { CFSTR("entropy"), CFSTR("iterations"), CFSTR("salt") };
		const void* parameters[] = { hash, iterations, salt };
		CFDictionaryRef inner = CFDictionaryCreate(kCFAllocatorDefault, keys, parameters, 3, &kCFTypeDictionaryKeyCallBacks,
				&kCFTypeDictionaryValueCallBacks);
		const void* type = SHADOW_HASH_TYPE;
		CFDictionaryRef outer = CFDictionaryCreate(kCFAllocatorDefault, &type, (const void**) &inner, 1,
				&kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
		CFDataRef data = CFPropertyListCreateData(kCFAllocatorDefault, outer, kCFPropertyListBinaryFormat_v1_0, 0, NULL);
		values = CFArrayCreate(kCFAllocatorDefault, (const void**) &data, 1, &kCFTypeArrayCallBacks);
		CFRelease(data);
		CFRelease(outer);
		CFRelease(inner);
		CFRelease(iterations);
		CFRelease(hash);
	}
	CFRelease(salt);
	return values;
}

// Returns whether the user has such a hash, and in *matches whether it is the one of the password
static bool verifyAgainstShadowHash(const char* name, const char* password, bool* matches)
{
	CFDictionaryRef stored = od_store_copy(true, name);
	CFTypeRef values = CFDictionaryGetValue(stored, SHADOW_HASH);
	CFTypeRef data = isA(values, CFArrayGetTypeID()) && CFArrayGetCount(values) > 0 ? CFArrayGetValueAtIndex(values, 0) : NULL;
	CFPropertyListRef plist = isA(data, CFDataGetTypeID())
		? CFPropertyListCreateWithData(kCFAllocatorDefault, data, kCFPropertyListImmutable, NULL, NULL) : NULL;
	CFTypeRef parameters = isA(plist, CFDictionaryGetTypeID()) ? CFDictionaryGetValue(plist, SHADOW_HASH_TYPE) : NULL;
	bool found = false;

	if (isA(parameters, CFDictionaryGetTypeID()))
	{
		CFTypeRef hash = CFDictionaryGetValue(parameters, CFSTR("entropy"));
		CFTypeRef salt = CFDictionaryGetValue(parameters, CFSTR("salt"));
		CFTypeRef iterations = CFDictionaryGetValue(parameters, CFSTR("iterations"));
		int rounds = 0;

		found = isA(hash, CFDataGetTypeID()) && CFDataGetLength(hash) > 0 && isA(salt, CFDataGetTypeID())
			&& isA(iterations, CFNumberGetTypeID()) && CFNumberGetValue(iterations, kCFNumberIntType, &rounds) && rounds > 0;
		if (found)
		{
			CFStringRef text = createString(password);
			CFDataRef computed = text != NULL ? createHash(text, salt, rounds, CFDataGetLength(hash)) : NULL;
			unsigned char difference = computed == NULL;
			for (CFIndex i = 0; computed != NULL && i < CFDataGetLength(hash); i++)
				difference |= CFDataGetBytePtr(hash)[i] ^ CFDataGetBytePtr(computed)[i];
			*matches = difference == 0;
			if (computed != NULL)
				CFRelease(computed);
			if (text != NULL)
				CFRelease(text);
		}
	}
	if (plist != NULL)
		CFRelease(plist);
	CFRelease(stored);
	return found;
}

// Checks the password against the stored hash, or the one Libinfo returns for the account. An
// account without a usable hash (empty, "*" or disabled with "!") never
// verifies, and Libinfo hands out hashes only to callers allowed to see them.
static bool verifyAgainstAccountEx(const char* name, const char* password, bool* hasHash)
{
	size_t size = 4096;
	bool matches = false;

	if (hasHash != NULL)
		*hasHash = false;

	for (;;)
	{
		char* buffer = malloc(size);
		struct passwd pw, *result = NULL;
		int err;

		if (buffer == NULL)
			return false;

		err = getpwnam_r(name, &pw, buffer, size, &result);
		if (err == 0 && result != NULL)
		{
			const char* hash = result->pw_passwd;
			if (verifyAgainstShadowHash(name, password, &matches))
			{
				if (hasHash != NULL)
					*hasHash = true;
			}
			else if (hash != NULL && strlen(hash) > 2 && hash[0] != '*' && hash[0] != '!')
			{
				if (hasHash != NULL)
					*hasHash = true;
				pthread_mutex_lock(&cryptLock);
				const char* computed = crypt(password, hash);
				matches = computed != NULL && constantTimeEquals(computed, hash);
				pthread_mutex_unlock(&cryptLock);
			}
		}

		memset(buffer, 0, size);
		free(buffer);
		if (err != ERANGE || size >= 1024 * 1024)
			break;
		size *= 2;
	}

	return matches;
}

static bool verifyAgainstAccount(const char* name, const char* password)
{
	return verifyAgainstAccountEx(name, password, NULL);
}

bool ODRecordVerifyPassword(ODRecordRef record, CFStringRef password, CFErrorRef* error)
{
	if (!isA(record, ODRecordGetTypeID()) || !isRecordType(record->recordType, kODRecordTypeUsers)
		|| !isA(password, CFStringGetTypeID()))
	{
		setError(error, kODErrorRecordParameterError);
		return false;
	}

	char* name = copyCString(record->recordName);
	char* given = copyCString(password);
	bool matches = name != NULL && given != NULL && verifyAgainstAccount(name, given);

	if (given != NULL)
	{
		memset(given, 0, strlen(given));
		free(given);
	}
	free(name);

	if (matches)
		clearError(error);
	else
		setError(error, kODErrorCredentialsInvalid);
	return matches;
}

#pragma mark - Changing records

// First value of the attribute as a C string ("" when it has none)
static char* copyFirstValue(CFDictionaryRef attributes, CFStringRef attribute)
{
	CFArrayRef values = CFDictionaryGetValue(attributes, attribute);
	char* text = values != NULL && CFArrayGetCount(values) > 0 ? copyCString(CFArrayGetValueAtIndex(values, 0)) : NULL;
	return text != NULL ? text : strdup("");
}

// The gecos field made of the record's parts; trailing empty parts are left
// out as finger(1) writes them.
static char* copyGecos(CFDictionaryRef attributes)
{
	CFStringRef const* names = gecosAttributes();
	char* parts[4];
	size_t total = 4;
	int last = -1;

	for (int i = 0; i < 4; i++)
	{
		parts[i] = copyFirstValue(attributes, names[i]);
		total += strlen(parts[i]);
		if (parts[i][0] != '\0')
			last = i;
	}

	char* gecos = calloc(1, total);
	for (int i = 0; gecos != NULL && i <= last; i++)
	{
		if (i > 0)
			strcat(gecos, ",");
		strcat(gecos, parts[i]);
	}
	for (int i = 0; i < 4; i++)
		free(parts[i]);
	return gecos;
}

static CFIndex errorForErrno(int err)
{
	switch (err)
	{
		case EACCES:
		case EPERM:
			return kODErrorRecordPermissionError;
		case EROFS:
			return kODErrorRecordReadOnlyNode;
		case EINVAL:
			return kODErrorRecordAttributeValueSchemaError;
		default:
			return kODErrorPluginError;
	}
}

static bool attributeIsOneOf(CFStringRef attribute, const CFStringRef* list, size_t count)
{
	for (size_t i = 0; i < count; i++)
	{
		if (CFEqual(attribute, list[i]))
			return true;
	}
	return false;
}

static bool isGecosAttribute(CFStringRef attribute)
{
	return attributeIsOneOf(attribute, gecosAttributes(), 4);
}

// The attributes that passwd(5) or group(5) hold once the record has its ids.
// All but the members of a group have one value.
static bool isFileAttribute(CFStringRef recordType, CFStringRef attribute)
{
	if (CFEqual(attribute, kODAttributeTypeRecordName) || CFEqual(attribute, kODAttributeTypePrimaryGroupID))
		return true;
	if (CFEqual(recordType, kODRecordTypeGroups))
		return CFEqual(attribute, kODAttributeTypeGroupMembership);

	const CFStringRef user[] = { kODAttributeTypeUniqueID, kODAttributeTypeNFSHomeDirectory, kODAttributeTypeUserShell };
	return isGecosAttribute(attribute) || attributeIsOneOf(attribute, user, 3);
}

static bool isSingleValued(CFStringRef recordType, CFStringRef attribute)
{
	return (isFileAttribute(recordType, attribute) && !CFEqual(attribute, kODAttributeTypeGroupMembership)
		&& !CFEqual(attribute, kODAttributeTypeRecordName)) || CFEqual(attribute, kODAttributeTypeGUID);
}

// Root and administrators whose credentials were given change everything, the
// owner of an account its shell and the parts of the gecos field.
static bool callerMayChange(ODRecordRef record, CFStringRef attribute)
{
	if (geteuid() == 0 || record->authenticated)
		return true;
	return attribute != NULL && record->uid == (long long) geteuid()
		&& (isGecosAttribute(attribute) || CFEqual(attribute, kODAttributeTypeUserShell));
}

static bool parseId(CFDictionaryRef attributes, CFStringRef attribute, int* id)
{
	char* text = copyFirstValue(attributes, attribute);
	char* end;
	errno = 0;
	long value = strtol(text, &end, 10);
	bool ok = text[0] != '\0' && *end == '\0' && errno == 0 && value >= INT_MIN && value <= UINT32_MAX;
	free(text);
	*id = (int) value;
	return ok;
}

static char* copyMembers(CFDictionaryRef attributes)
{
	CFArrayRef values = CFDictionaryGetValue(attributes, kODAttributeTypeGroupMembership);
	CFStringRef joined = values != NULL ? CFStringCreateByCombiningStrings(kCFAllocatorDefault, values, CFSTR(",")) : NULL;
	char* text = joined != NULL ? copyCString(joined) : strdup("");
	if (joined != NULL)
		CFRelease(joined);
	return text;
}

// Whether the values fit into the record's fields in passwd(5) or group(5);
// a full name with a comma is stored with the other attributes instead
static bool fitsField(CFArrayRef values, const char* separators)
{
	for (CFIndex i = 0; i < CFArrayGetCount(values); i++)
	{
		char* text = copyCString(CFArrayGetValueAtIndex(values, i));
		bool fits = text != NULL && strpbrk(text, separators) == NULL;
		free(text);
		if (!fits)
			return false;
	}
	return true;
}

static int setEntries(bool user, const char* name, CFDictionaryRef attributes)
{
	static const struct { const char* path; enum odpw_format format; } files[] = {
		{ "/etc/master.passwd", ODPW_MASTER },
		{ "/etc/passwd", ODPW_PASSWD },
		{ "/etc/group", ODPW_GROUP },
	};
	int uid = 0, gid = 0;
	int err = 0;
	bool any = false;
	// without its ids the record has no entry
	bool complete = attributes != NULL && parseId(attributes, kODAttributeTypePrimaryGroupID, &gid)
		&& (!user || parseId(attributes, kODAttributeTypeUniqueID, &uid));

	for (int i = user ? 0 : 2; i < (user ? 2 : 3) && err == 0; i++)
	{
		if (!complete)
		{
			err = odpw_set_entry(files[i].path, files[i].format, name, NULL);
		}
		else
		{
			char uidText[16], gidText[16];
			char* line;
			char* old[ODPW_MAX_FIELDS];
			snprintf(uidText, sizeof(uidText), "%d", uid);
			snprintf(gidText, sizeof(gidText), "%d", gid);
			err = odpw_copy_entry(files[i].path, files[i].format, name, &line, old);
			if (err == 0)
			{
				const char* hash = line != NULL ? old[1] : "*";
				char* gecos = copyGecos(attributes);
				char* home = copyFirstValue(attributes, kODAttributeTypeNFSHomeDirectory);
				char* shell = copyFirstValue(attributes, kODAttributeTypeUserShell);
				char* members = copyMembers(attributes);
				if (files[i].format == ODPW_MASTER)
				{
					const char* fields[] = { name, hash, uidText, gidText, line ? old[4] : "", line ? old[5] : "0",
						line ? old[6] : "0", gecos, home, shell };
					err = odpw_set_entry(files[i].path, ODPW_MASTER, name, fields);
				}
				else if (files[i].format == ODPW_PASSWD)
				{
					const char* fields[] = { name, hash, uidText, gidText, gecos, home, shell };
					err = odpw_set_entry(files[i].path, ODPW_PASSWD, name, fields);
				}
				else
				{
					const char* fields[] = { name, hash, gidText, members };
					err = odpw_set_entry(files[i].path, ODPW_GROUP, name, fields);
				}
				free(gecos);
				free(home);
				free(shell);
				free(members);
			}
			free(line);
		}
		// a prefix may lack one of the files
		if (err == ENOENT)
			err = 0;
		else
			any = true;
	}
	return err != 0 ? err : any ? 0 : ENOENT;
}

struct splitContext
{
	CFStringRef recordType;
	CFMutableDictionaryRef file, other;
	bool complete;
	int err;
};

static void splitAttribute(const void* key, const void* value, void* rawContext)
{
	struct splitContext* split = rawContext;

	if (!split->complete)
		CFDictionarySetValue(split->other, key, value);
	else if (!isFileAttribute(split->recordType, key))
		CFDictionarySetValue(split->other, key, value);
	else if (CFEqual(key, kODAttributeTypeRecordName))
	{
		// the first one is the entry's
		if (CFArrayGetCount(value) > 1)
			CFDictionarySetValue(split->other, key, value);
	}
	else if (fitsField(value, isGecosAttribute(key) || CFEqual(key, kODAttributeTypeGroupMembership) ? ",:\n\r" : ":\n\r"))
		CFDictionarySetValue(split->file, key, value);
	else if (isGecosAttribute(key))
		CFDictionarySetValue(split->other, key, value);
	else
		split->err = EINVAL;
}

// Writes a record; the caller has the store's lock
static int saveRecord(CFStringRef recordType, const char* name, CFDictionaryRef attributes)
{
	bool user = CFEqual(recordType, kODRecordTypeUsers);
	int uid, gid;
	struct splitContext split = { .recordType = recordType,
		.complete = parseId(attributes, kODAttributeTypePrimaryGroupID, &gid)
			&& (!user || parseId(attributes, kODAttributeTypeUniqueID, &uid)) };

	split.file = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	split.other = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	CFDictionaryApplyFunction(attributes, splitAttribute, &split);

	// what every record of the node has is not stored
	CFDictionaryRemoveValue(split.other, kODAttributeTypeRecordType);
	CFDictionaryRemoveValue(split.other, kODAttributeTypeMetaNodeLocation);
	if (split.complete)
	{
		uuid_t standard;
		uuid_string_t text;
		char* own = copyFirstValue(attributes, kODAttributeTypeGUID);
		od_store_default_uuid(user, user ? uid : gid, standard);
		uuid_unparse_upper(standard, text);
		if (strcasecmp(own, text) == 0)
			CFDictionaryRemoveValue(split.other, kODAttributeTypeGUID);
		free(own);
	}

	// the hash is not among the record's attributes
	CFDictionaryRef before = od_store_copy(user, name);
	CFTypeRef hash = CFDictionaryGetValue(before, SHADOW_HASH);
	if (hash != NULL && !CFDictionaryContainsKey(split.other, SHADOW_HASH))
		CFDictionarySetValue(split.other, SHADOW_HASH, hash);
	CFRelease(before);

	int err = split.err;
	if (err == 0)
		err = od_store_write(user, name, split.other);
	if (err == 0)
		err = setEntries(user, name, split.complete ? split.file : NULL);
	CFRelease(split.file);
	CFRelease(split.other);
	return err;
}

static int removeRecord(CFStringRef recordType, const char* name)
{
	bool user = CFEqual(recordType, kODRecordTypeUsers);
	CFDictionaryRef nothing = CFDictionaryCreate(kCFAllocatorDefault, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks,
			&kCFTypeDictionaryValueCallBacks);
	int err = setEntries(user, name, NULL);
	if (err == 0)
		err = od_store_write(user, name, nothing);
	CFRelease(nothing);
	return err;
}

static bool valuesAreValid(CFArrayRef values)
{
	for (CFIndex i = 0; i < CFArrayGetCount(values); i++)
	{
		CFTypeRef value = CFArrayGetValueAtIndex(values, i);
		if (!isA(value, CFStringGetTypeID()) && !isA(value, CFDataGetTypeID()))
			return false;
	}
	return true;
}

// How a change makes the new values of an attribute out of the stored ones
enum change
{
	CHANGE_SET,
	CHANGE_ADD,
	CHANGE_REMOVE,
};

static CFIndex applyChange(CFMutableDictionaryRef attributes, CFStringRef recordType, CFStringRef attribute, enum change change,
		CFArrayRef values)
{
	CFArrayRef current = CFDictionaryGetValue(attributes, attribute);
	CFMutableArrayRef result = change != CHANGE_SET && current != NULL
		? CFArrayCreateMutableCopy(kCFAllocatorDefault, 0, current) : CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
	CFIndex code = kODErrorSuccess;

	for (CFIndex i = 0; i < CFArrayGetCount(values); i++)
	{
		CFTypeRef value = CFArrayGetValueAtIndex(values, i);
		if (change != CHANGE_REMOVE)
		{
			CFArrayAppendValue(result, value);
			continue;
		}
		CFIndex at = CFArrayGetFirstIndexOfValue(result, CFRangeMake(0, CFArrayGetCount(result)), value);
		if (at == kCFNotFound)
			code = kODErrorRecordAttributeValueNotFound;
		else
			CFArrayRemoveValueAtIndex(result, at);
	}
	if (CFArrayGetCount(result) > 1 && isSingleValued(recordType, attribute))
		code = kODErrorRecordAttributeValueSchemaError;
	if (CFArrayGetCount(result) == 0 && CFEqual(attribute, kODAttributeTypeRecordName))
		code = kODErrorRecordAttributeValueSchemaError;

	if (CFArrayGetCount(result) == 0)
		CFDictionaryRemoveValue(attributes, attribute);
	else
		CFDictionarySetValue(attributes, attribute, result);
	CFRelease(result);
	return code;
}

static void replaceContents(ODRecordRef record, ODRecordRef current)
{
	pthread_mutex_lock(&recordLock);
	CFDictionaryRef attributes = record->attributes;
	CFStringRef name = record->recordName;
	record->attributes = CFRetain(current->attributes);
	record->recordName = CFRetain(current->recordName);
	record->uid = current->uid;
	pthread_mutex_unlock(&recordLock);
	CFRelease(attributes);
	CFRelease(name);
}

static bool changeRecord(ODRecordRef record, CFStringRef attribute, enum change change, CFArrayRef values, CFErrorRef* error)
{
	if (!valuesAreValid(values))
	{
		setError(error, kODErrorRecordParameterError);
		return false;
	}
	if (!callerMayChange(record, attribute) || CFEqual(attribute, kODAttributeTypeRecordType)
		|| CFEqual(attribute, kODAttributeTypeMetaNodeLocation) || CFEqual(attribute, SHADOW_HASH))
	{
		setError(error, kODErrorRecordPermissionError);
		return false;
	}

	int lock = od_store_lock();
	if (lock == -1)
	{
		setError(error, errorForErrno(errno));
		return false;
	}

	CFIndex code = kODErrorSuccess;
	ODRecordRef current = copyRecordNamed(record->recordType, record->recordName);
	if (current == NULL)
		code = kODErrorRecordNoLongerExists;
	else
	{
		CFMutableDictionaryRef attributes = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, current->attributes);
		code = applyChange(attributes, record->recordType, attribute, change, values);

		char* oldName = copyCString(current->recordName);
		char* newName = copyFirstValue(attributes, kODAttributeTypeRecordName);
		bool renamed = strcmp(oldName, newName) != 0;
		if (code == kODErrorSuccess && !od_store_valid_name(newName))
			code = kODErrorRecordAttributeValueSchemaError;
		if (code == kODErrorSuccess && renamed && strcasecmp(oldName, newName) != 0)
		{
			CFStringRef wanted = createString(newName);
			ODRecordRef other = copyRecordNamed(record->recordType, wanted);
			CFRelease(wanted);
			if (other != NULL)
			{
				code = kODErrorRecordAlreadyExists;
				CFRelease(other);
			}
		}
		if (code == kODErrorSuccess)
		{
			if (renamed)
			{
				// the hash moves along
				CFDictionaryRef stored = od_store_copy(CFEqual(record->recordType, kODRecordTypeUsers), oldName);
				CFTypeRef hash = CFDictionaryGetValue(stored, SHADOW_HASH);
				if (hash != NULL)
					CFDictionarySetValue(attributes, SHADOW_HASH, hash);
				CFRelease(stored);
			}
			int err = saveRecord(record->recordType, newName, attributes);
			if (err == 0 && renamed)
				err = removeRecord(record->recordType, oldName);
			if (err != 0)
				code = errorForErrno(err);
			else
			{
				CFStringRef name = createString(newName);
				ODRecordRef after = copyRecordNamed(record->recordType, name);
				CFRelease(name);
				if (after != NULL)
				{
					replaceContents(record, after);
					CFRelease(after);
				}
			}
		}
		free(oldName);
		free(newName);
		CFRelease(attributes);
		CFRelease(current);
	}
	od_store_unlock(lock);

	if (code != kODErrorSuccess)
	{
		setError(error, code);
		return false;
	}
	clearError(error);
	return true;
}

static CFArrayRef copyValueAsArray(CFTypeRef valueOrValues)
{
	return isA(valueOrValues, CFArrayGetTypeID()) ? CFRetain(valueOrValues)
		: CFArrayCreate(kCFAllocatorDefault, &valueOrValues, 1, &kCFTypeArrayCallBacks);
}

bool ODRecordSetValue(ODRecordRef record, ODAttributeType attribute, CFTypeRef valueOrValues, CFErrorRef* error)
{
	if (!isA(record, ODRecordGetTypeID()) || !isA(attribute, CFStringGetTypeID()) || valueOrValues == NULL)
	{
		setError(error, kODErrorRecordParameterError);
		return false;
	}

	CFArrayRef values = copyValueAsArray(valueOrValues);
	bool ok = changeRecord(record, attribute, CHANGE_SET, values, error);
	CFRelease(values);
	return ok;
}

static bool changeOneValue(ODRecordRef record, ODAttributeType attribute, enum change change, CFTypeRef value, CFErrorRef* error)
{
	if (!isA(record, ODRecordGetTypeID()) || !isA(attribute, CFStringGetTypeID()) || value == NULL
		|| isA(value, CFArrayGetTypeID()))
	{
		setError(error, kODErrorRecordParameterError);
		return false;
	}

	CFArrayRef values = copyValueAsArray(value);
	bool ok = changeRecord(record, attribute, change, values, error);
	CFRelease(values);
	return ok;
}

bool ODRecordAddValue(ODRecordRef record, ODAttributeType attribute, CFTypeRef value, CFErrorRef* error)
{
	return changeOneValue(record, attribute, CHANGE_ADD, value, error);
}

bool ODRecordRemoveValue(ODRecordRef record, ODAttributeType attribute, CFTypeRef value, CFErrorRef* error)
{
	return changeOneValue(record, attribute, CHANGE_REMOVE, value, error);
}

// Changes are written when they are made, so what is left is to read what
// others have changed
bool ODRecordSynchronize(ODRecordRef record, CFErrorRef* error)
{
	if (!isA(record, ODRecordGetTypeID()))
	{
		setError(error, kODErrorRecordParameterError);
		return false;
	}

	ODRecordRef current = copyRecordNamed(record->recordType, record->recordName);
	if (current == NULL)
	{
		setError(error, kODErrorRecordNoLongerExists);
		return false;
	}
	replaceContents(record, current);
	CFRelease(current);
	clearError(error);
	return true;
}

struct createContext
{
	CFMutableDictionaryRef attributes;
	CFStringRef recordType;
	CFIndex code;
};

static void addInitialAttribute(const void* key, const void* value, void* rawContext)
{
	struct createContext* create = rawContext;
	if (!isA(key, CFStringGetTypeID()) || !isA(value, CFArrayGetTypeID()) || !valuesAreValid(value))
	{
		create->code = kODErrorRecordParameterError;
		return;
	}
	// the record's name is an argument of its own
	if (CFEqual(key, kODAttributeTypeRecordName))
		return;
	CFIndex code = applyChange(create->attributes, create->recordType, key, CHANGE_SET, value);
	if (code != kODErrorSuccess)
		create->code = code;
}

ODRecordRef ODNodeCreateRecord(ODNodeRef node, ODRecordType recordType, CFStringRef recordName, CFDictionaryRef attributeDict,
		CFErrorRef* error)
{
	if (!isA(node, ODNodeGetTypeID()) || !isA(recordName, CFStringGetTypeID())
		|| (attributeDict != NULL && !isA(attributeDict, CFDictionaryGetTypeID())))
	{
		setError(error, kODErrorRecordParameterError);
		return NULL;
	}
	if (!isSupportedRecordType(recordType))
	{
		setError(error, kODErrorRecordInvalidType);
		return NULL;
	}
	// records are created in a node that holds some
	bool readOnly = isSearchNode(node) || isConfigureNode(node);
	if (readOnly || (geteuid() != 0 && !node->authenticated))
	{
		setError(error, readOnly ? kODErrorRecordReadOnlyNode : kODErrorRecordPermissionError);
		return NULL;
	}

	char* name = copyCString(recordName);
	if (!od_store_valid_name(name))
	{
		free(name);
		setError(error, kODErrorRecordParameterError);
		return NULL;
	}
	int lock = od_store_lock();
	if (lock == -1)
	{
		free(name);
		setError(error, errorForErrno(errno));
		return NULL;
	}

	struct createContext create = { CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks,
			&kCFTypeDictionaryValueCallBacks), recordType, kODErrorSuccess };
	ODRecordRef record = copyRecordNamed(recordType, recordName);
	if (record != NULL)
	{
		create.code = kODErrorRecordAlreadyExists;
		CFRelease(record);
		record = NULL;
	}
	else
	{
		addCString(create.attributes, kODAttributeTypeRecordName, name);
		addCString(create.attributes, kODAttributeTypePassword, "*");
		if (attributeDict != NULL)
			CFDictionaryApplyFunction(attributeDict, addInitialAttribute, &create);
		// as on macOS, every record gets a UUID of its own
		if (!CFDictionaryContainsKey(create.attributes, kODAttributeTypeGUID))
		{
			uuid_t uuid;
			uuid_generate_random(uuid);
			addUUID(create.attributes, uuid);
		}
	}
	if (create.code == kODErrorSuccess)
	{
		int err = saveRecord(recordType, name, create.attributes);
		if (err != 0)
			create.code = errorForErrno(err);
		else if ((record = copyRecordNamed(recordType, recordName)) == NULL)
			create.code = kODErrorPluginError;
		else
			record->authenticated = node->authenticated;
	}
	od_store_unlock(lock);
	CFRelease(create.attributes);
	free(name);

	if (create.code != kODErrorSuccess)
		setError(error, create.code);
	else
		clearError(error);
	return record;
}

bool ODRecordDelete(ODRecordRef record, CFErrorRef* error)
{
	if (!isA(record, ODRecordGetTypeID()))
	{
		setError(error, kODErrorRecordParameterError);
		return false;
	}
	if (!callerMayChange(record, NULL))
	{
		setError(error, kODErrorRecordPermissionError);
		return false;
	}

	int lock = od_store_lock();
	if (lock == -1)
	{
		setError(error, errorForErrno(errno));
		return false;
	}
	char* name = copyCString(record->recordName);
	int err = removeRecord(record->recordType, name);
	free(name);
	od_store_unlock(lock);

	if (err != 0)
		setError(error, errorForErrno(err));
	else
		clearError(error);
	return err == 0;
}

#pragma mark - Members

static CFStringRef copyFirstString(ODRecordRef record, CFStringRef attribute)
{
	CFArrayRef values = ODRecordCopyValues(record, attribute, NULL);
	CFTypeRef value = values != NULL && CFArrayGetCount(values) > 0 ? CFArrayGetValueAtIndex(values, 0) : NULL;
	CFStringRef result = isA(value, CFStringGetTypeID()) ? CFRetain(value) : NULL;
	if (values != NULL)
		CFRelease(values);
	return result;
}

static bool hasValue(ODRecordRef record, CFStringRef attribute, CFStringRef wanted)
{
	CFArrayRef values = wanted != NULL ? ODRecordCopyValues(record, attribute, NULL) : NULL;
	bool found = values != NULL && CFArrayContainsValue(values, CFRangeMake(0, CFArrayGetCount(values)), wanted);
	if (values != NULL)
		CFRelease(values);
	return found;
}

static bool checkMemberArguments(ODRecordRef group, ODRecordRef member, CFErrorRef* error)
{
	if (!isA(group, ODRecordGetTypeID()) || !isA(member, ODRecordGetTypeID()))
	{
		setError(error, kODErrorRecordParameterError);
		return false;
	}
	if (!isRecordType(group->recordType, kODRecordTypeGroups))
	{
		setError(error, kODErrorRecordInvalidType);
		return false;
	}
	clearError(error);
	return true;
}

// A user is listed in a group by name and by UUID, a group by UUID
static bool changeMember(ODRecordRef group, ODRecordRef member, bool add, CFErrorRef* error)
{
	if (!checkMemberArguments(group, member, error))
		return false;

	bool user = isRecordType(member->recordType, kODRecordTypeUsers);
	CFStringRef uuid = copyFirstString(member, kODAttributeTypeGUID);
	const struct { CFStringRef attribute, value; } lists[] = {
		{ user ? kODAttributeTypeGroupMembers : kODAttributeTypeNestedGroups, uuid },
		{ kODAttributeTypeGroupMembership, user ? member->recordName : NULL },
	};
	bool ok = true;

	for (int i = 0; i < 2 && ok; i++)
	{
		if (lists[i].value != NULL && hasValue(group, lists[i].attribute, lists[i].value) != add)
			ok = changeOneValue(group, lists[i].attribute, add ? CHANGE_ADD : CHANGE_REMOVE, lists[i].value, error);
	}
	if (uuid != NULL)
		CFRelease(uuid);
	return ok;
}

bool ODRecordAddMember(ODRecordRef group, ODRecordRef member, CFErrorRef* error)
{
	return changeMember(group, member, true, error);
}

bool ODRecordRemoveMember(ODRecordRef group, ODRecordRef member, CFErrorRef* error)
{
	return changeMember(group, member, false, error);
}

static bool containsMember(ODRecordRef group, ODRecordRef member, int depth)
{
	CFStringRef uuid = copyFirstString(member, kODAttributeTypeGUID);
	bool user = isRecordType(member->recordType, kODRecordTypeUsers);
	bool found;

	if (user)
	{
		CFStringRef gid = copyFirstString(group, kODAttributeTypePrimaryGroupID);
		found = hasValue(member, kODAttributeTypePrimaryGroupID, gid) || hasValue(group, kODAttributeTypeGroupMembers, uuid)
			|| hasValue(group, kODAttributeTypeGroupMembership, member->recordName);
		if (gid != NULL)
			CFRelease(gid);
	}
	else
		found = hasValue(group, kODAttributeTypeNestedGroups, uuid);
	if (uuid != NULL)
		CFRelease(uuid);

	// groups can contain each other
	CFArrayRef nested = !found && depth < 16 ? ODRecordCopyValues(group, kODAttributeTypeNestedGroups, NULL) : NULL;
	if (nested != NULL)
	{
		CFArrayRef groups = copyAllRecords(kODRecordTypeGroups);
		for (CFIndex i = 0; i < CFArrayGetCount(groups) && !found; i++)
		{
			ODRecordRef other = (ODRecordRef) CFArrayGetValueAtIndex(groups, i);
			CFStringRef otherUUID = copyFirstString(other, kODAttributeTypeGUID);
			if (otherUUID == NULL)
				continue;
			if (CFArrayContainsValue(nested, CFRangeMake(0, CFArrayGetCount(nested)), otherUUID))
				found = containsMember(other, member, depth + 1);
			CFRelease(otherUUID);
		}
		CFRelease(groups);
		CFRelease(nested);
	}
	return found;
}

bool ODRecordContainsMember(ODRecordRef group, ODRecordRef member, CFErrorRef* error)
{
	return checkMemberArguments(group, member, error) && containsMember(group, member, 0);
}

bool ODRecordContainsMemberRefresh(ODRecordRef group, ODRecordRef member, CFErrorRef* error)
{
	return checkMemberArguments(group, member, error) && ODRecordSynchronize(group, error)
		&& containsMember(group, member, 0);
}

#pragma mark - Credentials

// The user's own password is needed to change it, unless root or an administrator does
bool ODRecordChangePassword(ODRecordRef record, CFStringRef oldPassword, CFStringRef newPassword, CFErrorRef* error)
{
	if (!isA(record, ODRecordGetTypeID()) || !isRecordType(record->recordType, kODRecordTypeUsers)
		|| !isA(newPassword, CFStringGetTypeID()) || (oldPassword != NULL && !isA(oldPassword, CFStringGetTypeID())))
	{
		setError(error, kODErrorCredentialsParameterError);
		return false;
	}
	if (!callerMayChange(record, NULL))
	{
		if (oldPassword == NULL)
		{
			setError(error, kODErrorRecordPermissionError);
			return false;
		}
		if (!ODRecordVerifyPassword(record, oldPassword, error))
			return false;
	}

	CFArrayRef hash = createShadowHash(newPassword);
	if (hash == NULL)
	{
		setError(error, kODErrorPluginError);
		return false;
	}
	int lock = od_store_lock();
	int err = lock == -1 ? errno : 0;
	if (err == 0)
	{
		char* name = copyCString(record->recordName);
		CFMutableDictionaryRef stored = od_store_copy(true, name);
		CFDictionarySetValue(stored, SHADOW_HASH, hash);
		addCString(stored, kODAttributeTypePassword, "********");
		addCString(stored, kODAttributeTypeAuthenticationAuthority, ";ShadowHash;HASHLIST:<SALTED-SHA512-PBKDF2>");
		err = od_store_write(true, name, stored);
		CFRelease(stored);
		free(name);
		od_store_unlock(lock);
	}
	CFRelease(hash);
	if (err != 0)
	{
		setError(error, errorForErrno(err));
		return false;
	}
	return ODRecordSynchronize(record, error);
}

// An account without a usable password (as the accounts of a Darling prefix
// are) is accepted for the user it belongs to and for root, since a process
// that runs as that user can already change the account's files.
static bool credentialsAreValid(CFStringRef username, CFStringRef password, CFErrorRef* error)
{
	if (!isA(username, CFStringGetTypeID()) || !isA(password, CFStringGetTypeID()))
	{
		setError(error, kODErrorCredentialsParameterError);
		return false;
	}

	char* name = copyCString(username);
	char* given = copyCString(password);
	bool hasHash = false;
	bool ok = false;

	if (name != NULL && given != NULL)
	{
		struct passwd pw, *result = NULL;
		char buffer[4096];

		ok = verifyAgainstAccountEx(name, given, &hasHash);
		if (!ok && !hasHash && getpwnam_r(name, &pw, buffer, sizeof(buffer), &result) == 0 && result != NULL)
			ok = geteuid() == 0 || result->pw_uid == geteuid();
	}

	if (given != NULL)
	{
		memset(given, 0, strlen(given));
		free(given);
	}
	free(name);

	if (ok)
		clearError(error);
	else
		setError(error, kODErrorCredentialsInvalid);
	return ok;
}

static bool isAdministrator(CFStringRef username)
{
	ODRecordRef user = copyRecordNamed(kODRecordTypeUsers, username);
	ODRecordRef admin = copyRecordNamed(kODRecordTypeGroups, CFSTR("admin"));
	bool result = user != NULL && (user->uid == 0 || (admin != NULL && containsMember(admin, user, 0)));
	if (user != NULL)
		CFRelease(user);
	if (admin != NULL)
		CFRelease(admin);
	return result;
}

bool ODRecordSetNodeCredentials(ODRecordRef record, CFStringRef username, CFStringRef password, CFErrorRef* error)
{
	if (!isA(record, ODRecordGetTypeID()))
	{
		setError(error, kODErrorCredentialsParameterError);
		return false;
	}
	if (!credentialsAreValid(username, password, error))
		return false;
	record->authenticated = isAdministrator(username);
	return true;
}

bool ODNodeSetCredentials(ODNodeRef node, ODRecordType recordType, CFStringRef recordName, CFStringRef password, CFErrorRef* error)
{
	if (!isA(node, ODNodeGetTypeID()) || (recordType != NULL && !isRecordType(recordType, kODRecordTypeUsers)))
	{
		setError(error, kODErrorCredentialsParameterError);
		return false;
	}
	if (!credentialsAreValid(recordName, password, error))
		return false;
	node->authenticated = isAdministrator(recordName);
	return true;
}

#pragma mark - Query

// Wraps a single value in an array; arrays are copied
static CFArrayRef copyAsArray(CFTypeRef valueOrList)
{
	if (valueOrList == NULL)
		return CFArrayCreate(kCFAllocatorDefault, NULL, 0, &kCFTypeArrayCallBacks);
	if (CFGetTypeID(valueOrList) == CFArrayGetTypeID())
		return CFArrayCreateCopy(kCFAllocatorDefault, valueOrList);
	return CFArrayCreate(kCFAllocatorDefault, &valueOrList, 1, &kCFTypeArrayCallBacks);
}

// Query values may be strings or UTF-8 data
static CFStringRef copyQueryValue(CFTypeRef value)
{
	if (isA(value, CFStringGetTypeID()))
		return CFRetain(value);
	if (isA(value, CFDataGetTypeID()))
		return CFStringCreateFromExternalRepresentation(kCFAllocatorDefault, value, kCFStringEncodingUTF8);
	return NULL;
}

ODQueryRef ODQueryCreateWithNode(CFAllocatorRef allocator, ODNodeRef node, CFTypeRef recordTypeOrList, ODAttributeType attribute,
	ODMatchType matchType, CFTypeRef queryValueOrList, CFTypeRef returnAttributeOrList, CFIndex maxResults, CFErrorRef* error)
{
	// Records always carry every attribute, so the requested set is a hint.
	(void) returnAttributeOrList;

	if (!isA(node, ODNodeGetTypeID()) || recordTypeOrList == NULL)
	{
		setError(error, kODErrorRecordParameterError);
		return NULL;
	}

	struct __ODQuery* query = createInstance(allocator, &queryTypeID, sizeof(struct __ODQuery));
	if (query == NULL)
	{
		setError(error, kODErrorRecordParameterError);
		return NULL;
	}

	CFArrayRef values = copyAsArray(queryValueOrList);
	CFMutableArrayRef strings = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
	for (CFIndex i = 0; i < CFArrayGetCount(values); i++)
	{
		CFStringRef value = copyQueryValue(CFArrayGetValueAtIndex(values, i));
		if (value != NULL)
		{
			CFArrayAppendValue(strings, value);
			CFRelease(value);
		}
	}
	CFRelease(values);

	// DirectoryService callers ask for every record with this name (kDSRecordsAll in the public DirServicesConst.h)
	if (isA(attribute, CFStringGetTypeID()) && CFEqual(attribute, kODAttributeTypeRecordName)
		&& CFArrayContainsValue(strings, CFRangeMake(0, CFArrayGetCount(strings)), CFSTR("dsRecordsAll")))
		matchType = kODMatchAny;

	query->node = (ODNodeRef) CFRetain(node);
	query->recordTypes = copyAsArray(recordTypeOrList);
	query->attribute = isA(attribute, CFStringGetTypeID()) ? CFStringCreateCopy(kCFAllocatorDefault, attribute) : NULL;
	query->matchType = matchType;
	query->values = strings;
	query->maxResults = maxResults;

	clearError(error);
	return query;
}

ODQueryRef ODQueryCreateWithNodeType(CFAllocatorRef allocator, ODNodeType nodeType, CFTypeRef recordTypeOrList, ODAttributeType attribute,
	ODMatchType matchType, CFTypeRef queryValueOrList, CFTypeRef returnAttributeOrList, CFIndex maxResults, CFErrorRef* error)
{
	ODNodeRef node = ODNodeCreateWithNodeType(allocator, NULL, nodeType, error);
	if (node == NULL)
		return NULL;

	ODQueryRef query = ODQueryCreateWithNode(allocator, node, recordTypeOrList, attribute, matchType,
			queryValueOrList, returnAttributeOrList, maxResults, error);
	CFRelease(node);
	return query;
}

static bool valueMatches(CFStringRef value, CFStringRef wanted, ODMatchType matchType, bool caseInsensitive)
{
	CFStringCompareFlags flags = caseInsensitive ? kCFCompareCaseInsensitive : 0;
	CFRange all = CFRangeMake(0, CFStringGetLength(value));

	switch (matchType & ~MATCH_INSENSITIVE_BIT)
	{
		case kODMatchEqualTo:
			return CFStringCompare(value, wanted, flags) == kCFCompareEqualTo;
		case kODMatchBeginsWith:
			return CFStringFindWithOptions(value, wanted, all, flags | kCFCompareAnchored, NULL);
		case kODMatchEndsWith:
			return CFStringFindWithOptions(value, wanted, all, flags | kCFCompareAnchored | kCFCompareBackwards, NULL);
		case kODMatchContains:
			return CFStringFindWithOptions(value, wanted, all, flags, NULL);
		default:
			return false;
	}
}

static bool recordMatches(ODQueryRef query, ODRecordRef record)
{
	if (query->matchType == kODMatchAny)
		return true;
	if (query->attribute == NULL)
		return false;

	pthread_mutex_lock(&recordLock);
	CFArrayRef values = CFDictionaryGetValue(record->attributes, query->attribute);
	if (values != NULL)
		CFRetain(values);
	pthread_mutex_unlock(&recordLock);
	if (values == NULL)
		return false;

	// Record names compare without regard to case, as their schema says.
	bool caseInsensitive = (query->matchType & MATCH_INSENSITIVE_BIT) != 0
		|| CFEqual(query->attribute, kODAttributeTypeRecordName);

	bool matched = false;
	for (CFIndex i = 0; i < CFArrayGetCount(values) && !matched; i++)
	{
		for (CFIndex j = 0; j < CFArrayGetCount(query->values) && !matched; j++)
		{
			matched = valueMatches(CFArrayGetValueAtIndex(values, i), CFArrayGetValueAtIndex(query->values, j),
					query->matchType, caseInsensitive);
		}
	}
	CFRelease(values);
	return matched;
}

CFArrayRef ODQueryCopyResults(ODQueryRef query, bool allowPartialResults, CFErrorRef* error)
{
	// Results are computed synchronously, so they are always complete.
	(void) allowPartialResults;

	if (!isA(query, ODQueryGetTypeID()))
	{
		setError(error, kODErrorRecordParameterError);
		return NULL;
	}

	bool anySupported = false;
	CFMutableArrayRef results = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);

	for (CFIndex t = 0; t < CFArrayGetCount(query->recordTypes); t++)
	{
		CFTypeRef recordType = CFArrayGetValueAtIndex(query->recordTypes, t);
		if (!nodeHasRecordType(query->node, recordType))
			continue;
		anySupported = true;

		CFArrayRef candidates;
		if (isConfigureNode(query->node))
			candidates = copyConfiguredTypes(recordType);
		else if ((query->matchType & ~MATCH_INSENSITIVE_BIT) == kODMatchEqualTo && query->attribute != NULL
			&& CFEqual(query->attribute, kODAttributeTypeRecordName))
		{
			// Direct lookups instead of enumerating every account
			CFMutableArrayRef named = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
			for (CFIndex i = 0; i < CFArrayGetCount(query->values); i++)
				appendRecord(named, copyRecordNamed(recordType, CFArrayGetValueAtIndex(query->values, i)));
			candidates = named;
		}
		else
			candidates = copyAllRecords(recordType);

		for (CFIndex i = 0; i < CFArrayGetCount(candidates); i++)
		{
			if (query->maxResults > 0 && CFArrayGetCount(results) >= query->maxResults)
				break;

			ODRecordRef record = (ODRecordRef) CFArrayGetValueAtIndex(candidates, i);
			if (recordMatches(query, record))
				CFArrayAppendValue(results, record);
		}
		CFRelease(candidates);
	}

	if (!anySupported)
	{
		CFRelease(results);
		setError(error, kODErrorRecordAttributeUnknownType);
		return NULL;
	}

	clearError(error);
	return results;
}

#pragma mark - Asynchronous queries

// Protects the callback, its context and the queue of every query
static pthread_mutex_t queryLock = PTHREAD_MUTEX_INITIALIZER;

void ODQuerySetCallback(ODQueryRef query, ODQueryCallback callback, void* userInfo)
{
	if (!isA(query, ODQueryGetTypeID()))
		return;

	pthread_mutex_lock(&queryLock);
	query->callback = callback;
	query->callbackInfo = userInfo;
	pthread_mutex_unlock(&queryLock);
}

// Runs on the query's queue: delivers all results in one call, then the completion call
// (NULL results and NULL error) or, if the query failed, a single call carrying the error.
// Does nothing if the query was detached from the queue or given another one meanwhile.
static void deliverResults(ODQueryRef query, dispatch_queue_t queue)
{
	CFErrorRef error = NULL;
	CFArrayRef results = ODQueryCopyResults(query, false, &error);

	for (int phase = 0; phase < 2; phase++)
	{
		pthread_mutex_lock(&queryLock);
		ODQueryCallback callback = query->callback;
		void* info = query->callbackInfo;
		bool attached = (query->queue == queue);
		pthread_mutex_unlock(&queryLock);

		if (!attached || callback == NULL)
			break;

		if (phase == 0)
		{
			if (results == NULL)
			{
				callback(query, NULL, error, info);
				break;
			}
			if (CFArrayGetCount(results) > 0)
				callback(query, results, NULL, info);
		}
		else
			callback(query, NULL, NULL, info);
	}

	if (results != NULL)
		CFRelease(results);
	if (error != NULL)
		CFRelease(error);
}

void ODQuerySetDispatchQueue(ODQueryRef query, dispatch_queue_t queue)
{
	if (!isA(query, ODQueryGetTypeID()))
		return;

	if (queue != NULL)
		dispatch_retain(queue);

	pthread_mutex_lock(&queryLock);
	dispatch_queue_t previous = query->queue;
	query->queue = queue;
	pthread_mutex_unlock(&queryLock);

	if (previous != NULL)
		dispatch_release(previous);

	if (queue != NULL)
	{
		// The block keeps the query alive until it has run
		CFRetain(query);
		dispatch_async(queue, ^{
			deliverResults(query, queue);
			CFRelease(query);
		});
	}
}
