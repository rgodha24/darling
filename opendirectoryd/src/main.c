/**
 * This file is part of Darling.
 *
 * Copyright (C) 2021 Darling developers
 *
 * Darling is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Darling is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Darling.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <xpc/xpc.h>
#include <dispatch/dispatch.h>
#include <stdlib.h>
#include <opendirectory/odipc.h>
#include <errno.h>
#include <membership.h>
#include <membershipPriv.h>
#include <pwd.h>
#include <grp.h>
#include <string.h>
#include <uuid/uuid.h>

#include "log.h"
#include "od_record_store.h"
#include "rpc.h"

#define GET_LOG(_name) os_log_t _name ## _get_log(void) { \
		static dispatch_once_t once_token; \
		static os_log_t log = NULL; \
		dispatch_once(&once_token, ^{ \
			log = os_log_create("com.apple.opendirectoryd", #_name); \
			if (!log) { \
				abort(); \
			} \
		}); \
		return log; \
	};

GET_LOG(general);
GET_LOG(membership);

// ODD = *O*pen*D*irectory*D*

#define ODD_PRIVATE_RPC_SERVICE_NAME "com.apple.private.opendirectoryd.rpc"
#define ODD_LIBINFO_LEGACY_SERVICE_NAME "com.apple.system.DirectoryService.libinfo_v1"
#define ODD_MEMBERSHIP_LEGACY_SERVICE_NAME "com.apple.system.DirectoryService.membership_v1"
#define ODD_API_SERVICE_NAME "com.apple.system.opendirectoryd.api"
#define ODD_LIBINFO_SERVICE_NAME "com.apple.system.opendirectoryd.libinfo"
#define ODD_MEMBERSHIP_SERVICE_NAME "com.apple.system.opendirectoryd.membership"

#define ODD_MEMBERSHIP_CURRENT_RPC_VERSION 2

static dispatch_queue_t membership_service_queue = NULL;
static xpc_connection_t membership_service_listener = NULL;

static void membership_reply_with_error(xpc_object_t incoming_message, int error) {
	xpc_object_t reply = xpc_dictionary_create_reply(incoming_message);
	xpc_dictionary_set_int64(reply, OD_RPC_ERROR, error);
	xpc_connection_send_message(xpc_dictionary_get_remote_connection(incoming_message), reply);
	xpc_release(reply);
};

// A user or group has the GeneratedUID of its record, or a UUID that carries the numeric id in its last four bytes if it
// has none of its own. A gid without a record gets a prefix of its own.
static const uuid_t _unknown_gid_compat_prefix = {0xaa, 0xaa, 0xbb, 0xbb, 0xcc, 0xcc, 0xdd, 0xdd, 0xee, 0xee, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00};
#define COMPAT_PREFIX_LEN	(sizeof(uuid_t) - sizeof(id_t))

static void uuid_of_record(bool user, const char* name, id_t id, uuid_t dest) {
	if (!od_store_copy_uuid(user, name, dest)) {
		od_store_default_uuid(user, id, dest);
	}
}

static void membership_reply_with_identifier(xpc_object_t incoming_message, const void* identifier, size_t identifier_size, int rec_type) {
	xpc_object_t reply = xpc_dictionary_create_reply(incoming_message);

	xpc_dictionary_set_data(reply, "identifier", identifier, identifier_size);
	xpc_dictionary_set_int64(reply, "rectype", rec_type);
	xpc_dictionary_set_int64(reply, OD_RPC_ERROR, 0);
	xpc_connection_send_message(xpc_dictionary_get_remote_connection(incoming_message), reply);
	xpc_release(reply);
};

// The names of the user or the group a UUID or a numeric id stands for. NULL if there is no record.
static const char* name_of_id(id_t id, int rec_type) {
	if (rec_type == MBR_REC_TYPE_USER) {
		struct passwd* pw = getpwuid(id);
		return pw ? pw->pw_name : NULL;
	}
	struct group* gr = getgrgid(id);
	return gr ? gr->gr_name : NULL;
}

// The id of the record a UUID belongs to; false if there is none.
static bool id_of_uuid(const uuid_t uu, id_t* id, int* rec_type) {
	uint32_t be_id;

	for (int user = 0; user < 2; ++user) {
		uuid_t standard;
		char* name = od_store_name_of_uuid(user, uu);

		*rec_type = user ? MBR_REC_TYPE_USER : MBR_REC_TYPE_GROUP;
		if (name) {
			struct passwd* pw = user ? getpwnam(name) : NULL;
			struct group* gr = user ? NULL : getgrnam(name);
			free(name);
			if (pw || gr) {
				*id = pw ? pw->pw_uid : gr->gr_gid;
				return true;
			}
		}
		od_store_default_uuid(user, 0, standard);
		if (memcmp(uu, standard, COMPAT_PREFIX_LEN) == 0) {
			break;
		}
		if (user) {
			if (memcmp(uu, _unknown_gid_compat_prefix, COMPAT_PREFIX_LEN) != 0) {
				return false;
			}
			*rec_type = MBR_REC_TYPE_GROUP;
		}
	}
	memcpy(&be_id, &uu[COMPAT_PREFIX_LEN], sizeof(be_id));
	*id = ntohl(be_id);
	return true;
}

static void rpc_mbr_identifier_translate(xpc_object_t message) {
	int target_type = xpc_dictionary_get_int64(message, "requesting");
	int id_type = xpc_dictionary_get_int64(message, "type");
	size_t identifier_size = 0;
	const void* identifier = xpc_dictionary_get_data(message, "identifier", &identifier_size);

	if (identifier == NULL) {
		membership_reply_with_error(message, EINVAL);
		return;
	}

	if ((id_type == ID_TYPE_USERNAME || id_type == ID_TYPE_GROUPNAME) && target_type == ID_TYPE_UUID) {
		char tmp_string[256];
		uuid_t tmp_uuid;

		strncpy(tmp_string, identifier, (identifier_size < sizeof(tmp_string)) ? identifier_size : sizeof(tmp_string));
		tmp_string[(identifier_size < sizeof(tmp_string)) ? identifier_size : sizeof(tmp_string) - 1] = '\0';

		if (id_type == ID_TYPE_USERNAME) {
			struct passwd* pw = getpwnam(tmp_string);

			if (!pw) {
				membership_reply_with_error(message, ENOENT);
				return;
			}

			uuid_of_record(true, pw->pw_name, pw->pw_uid, tmp_uuid);
			membership_reply_with_identifier(message, tmp_uuid, sizeof(tmp_uuid), MBR_REC_TYPE_USER);
		} else {
			struct group* gr = getgrnam(tmp_string);

			if (!gr) {
				membership_reply_with_error(message, ENOENT);
				return;
			}

			uuid_of_record(false, gr->gr_name, gr->gr_gid, tmp_uuid);
			membership_reply_with_identifier(message, tmp_uuid, sizeof(tmp_uuid), MBR_REC_TYPE_GROUP);
		}
	} else if ((id_type == ID_TYPE_UID || id_type == ID_TYPE_GID) && target_type == ID_TYPE_UUID) {
		id_t id;
		uuid_t tmp_uuid;

		if (identifier_size != sizeof(id)) {
			membership_reply_with_error(message, EINVAL);
			return;
		}
		memcpy(&id, identifier, sizeof(id));

		if (id_type == ID_TYPE_UID) {
			struct passwd* pw = getpwuid(id);
			uuid_of_record(true, pw ? pw->pw_name : NULL, id, tmp_uuid);
			membership_reply_with_identifier(message, tmp_uuid, sizeof(tmp_uuid), MBR_REC_TYPE_USER);
		} else {
			struct group* gr = getgrgid(id);
			if (gr) {
				uuid_of_record(false, gr->gr_name, id, tmp_uuid);
			} else {
				uint32_t be_id = htonl(id);
				uuid_copy(tmp_uuid, _unknown_gid_compat_prefix);
				memcpy(&tmp_uuid[COMPAT_PREFIX_LEN], &be_id, sizeof(be_id));
			}
			membership_reply_with_identifier(message, tmp_uuid, sizeof(tmp_uuid), MBR_REC_TYPE_GROUP);
		}
	} else if (id_type == ID_TYPE_UUID && (target_type == ID_TYPE_UID_OR_GID || target_type == ID_TYPE_UID || target_type == ID_TYPE_GID)) {
		uuid_t uu;
		id_t id;
		int rec_type;

		if (identifier_size != sizeof(uu)) {
			membership_reply_with_error(message, EINVAL);
			return;
		}
		memcpy(uu, identifier, sizeof(uu));

		if (!id_of_uuid(uu, &id, &rec_type)) {
			membership_reply_with_error(message, ENOENT);
			return;
		}

		if ((target_type == ID_TYPE_UID && rec_type != MBR_REC_TYPE_USER) || (target_type == ID_TYPE_GID && rec_type != MBR_REC_TYPE_GROUP)) {
			membership_reply_with_error(message, ENOENT);
			return;
		}

		membership_reply_with_identifier(message, &id, sizeof(id), rec_type);
	} else if ((id_type == ID_TYPE_UUID || id_type == ID_TYPE_UID || id_type == ID_TYPE_GID) &&
			(target_type == ID_TYPE_NAME || target_type == ID_TYPE_USERNAME || target_type == ID_TYPE_GROUPNAME)) {
		id_t id;
		int rec_type = (id_type == ID_TYPE_UID) ? MBR_REC_TYPE_USER : MBR_REC_TYPE_GROUP;

		if (identifier_size != ((id_type == ID_TYPE_UUID) ? sizeof(uuid_t) : sizeof(id))) {
			membership_reply_with_error(message, EINVAL);
			return;
		}
		if (id_type != ID_TYPE_UUID) {
			memcpy(&id, identifier, sizeof(id));
		} else {
			uuid_t uu;
			memcpy(uu, identifier, sizeof(uu));
			if (!id_of_uuid(uu, &id, &rec_type)) {
				membership_reply_with_error(message, ENOENT);
				return;
			}
		}

		const char* name = NULL;
		if (!(target_type == ID_TYPE_USERNAME && rec_type != MBR_REC_TYPE_USER) &&
				!(target_type == ID_TYPE_GROUPNAME && rec_type != MBR_REC_TYPE_GROUP)) {
			name = name_of_id(id, rec_type);
		}
		if (name == NULL) {
			membership_reply_with_error(message, ENOENT);
			return;
		}

		membership_reply_with_identifier(message, name, strlen(name) + 1, rec_type);
	} else {
		membership_reply_with_error(message, ENOSYS);
	}
};

static void rpc_mbr_check_service_membership(xpc_object_t message) {
	int user_id_type = xpc_dictionary_get_int64(message, "user_idtype");
	size_t user_id_size = 0;
	const uint8_t* user_id = xpc_dictionary_get_data(message, "user_id", &user_id_size);
	const char* service = xpc_dictionary_get_string(message, "service");

	if (user_id_type != ID_TYPE_UUID || user_id_size != sizeof(uuid_t)) {
		membership_reply_with_error(message, EINVAL);
		return;
	}

	xpc_object_t reply = xpc_dictionary_create_reply(message);

	// Darling doesn't really need permissions checking since everything happens within a container anyways, so just report that the user is allowed by the service.
	xpc_dictionary_set_bool(reply, "ismember", true);

	xpc_dictionary_set_int64(reply, OD_RPC_ERROR, 0);
	xpc_connection_send_message(xpc_dictionary_get_remote_connection(message), reply);
	xpc_release(reply);
};

static void rpc_mbr_set_identifier_ttl(xpc_object_t message) {
	int id_type = xpc_dictionary_get_int64(message, "type");
	size_t id_size = 0;
	const void* id = xpc_dictionary_get_data(message, "identifier", &id_size);
	unsigned int ttl_seconds = xpc_dictionary_get_int64(message, "ttl");

	// just ignore this and return success

	xpc_object_t reply = xpc_dictionary_create_reply(message);
	xpc_dictionary_set_int64(reply, OD_RPC_ERROR, 0);
	xpc_connection_send_message(xpc_dictionary_get_remote_connection(message), reply);
	xpc_release(reply);
};

// The user or group an identifier of these messages names. Its name is empty if there is no such record.
struct principal {
	bool user;
	id_t id;
	uuid_t uuid;
	char name[256];
};

static bool find_principal(int id_type, const void* identifier, size_t size, bool expect_user, struct principal* principal) {
	int rec_type = expect_user ? MBR_REC_TYPE_USER : MBR_REC_TYPE_GROUP;
	char name[256] = "";
	struct passwd* pw = NULL;
	struct group* gr = NULL;

	memset(principal, 0, sizeof(*principal));
	switch (id_type) {
		case ID_TYPE_UID:
		case ID_TYPE_GID:
			if (size != sizeof(principal->id)) {
				return false;
			}
			memcpy(&principal->id, identifier, size);
			rec_type = id_type == ID_TYPE_UID ? MBR_REC_TYPE_USER : MBR_REC_TYPE_GROUP;
			break;
		case ID_TYPE_UUID: {
			uuid_t uu;
			if (size != sizeof(uu)) {
				return false;
			}
			memcpy(uu, identifier, sizeof(uu));
			if (!id_of_uuid(uu, &principal->id, &rec_type)) {
				return false;
			}
			break;
		}
		case ID_TYPE_USERNAME:
		case ID_TYPE_GROUPNAME:
		case ID_TYPE_NAME:
			if (size == 0 || size > sizeof(name)) {
				return false;
			}
			memcpy(name, identifier, size);
			name[sizeof(name) - 1] = '\0';
			if (id_type != ID_TYPE_NAME) {
				rec_type = id_type == ID_TYPE_USERNAME ? MBR_REC_TYPE_USER : MBR_REC_TYPE_GROUP;
			}
			break;
		default:
			return false;
	}

	principal->user = rec_type == MBR_REC_TYPE_USER;
	if (principal->user) {
		pw = name[0] ? getpwnam(name) : getpwuid(principal->id);
	} else {
		gr = name[0] ? getgrnam(name) : getgrgid(principal->id);
	}
	if (!pw && !gr) {
		return name[0] == '\0';
	}
	principal->id = pw ? pw->pw_uid : gr->gr_gid;
	strlcpy(principal->name, pw ? pw->pw_name : gr->gr_name, sizeof(principal->name));
	uuid_of_record(principal->user, principal->name, principal->id, principal->uuid);
	return true;
}

static bool stored_list_has(CFDictionaryRef attributes, CFStringRef key, const uuid_t uuid) {
	CFTypeRef values = CFDictionaryGetValue(attributes, key);
	uuid_string_t text;
	uuid_unparse_upper(uuid, text);
	CFStringRef wanted = CFStringCreateWithCString(NULL, text, kCFStringEncodingUTF8);
	bool found = values && CFGetTypeID(values) == CFArrayGetTypeID()
		&& CFArrayContainsValue(values, CFRangeMake(0, CFArrayGetCount(values)), wanted);
	CFRelease(wanted);
	return found;
}

// Whether the user or group is in the group, directly or through groups nested in it.
static bool is_member(const struct principal* member, const struct principal* group, int depth) {
	struct group* gr = getgrgid(group->id);

	if (member->user) {
		struct passwd* pw = getpwuid(member->id);
		if (pw && pw->pw_gid == group->id) {
			return true;
		}
		for (char** name = gr ? gr->gr_mem : NULL; name && *name; ++name) {
			if (strcmp(*name, member->name) == 0) {
				return true;
			}
		}
	}
	// macOS: everyone is in this group
	if (group->id == 12) {
		return true;
	}
	if (group->name[0] == '\0') {
		return false;
	}

	CFDictionaryRef attributes = od_store_copy(false, group->name);
	bool found = stored_list_has(attributes, member->user ? CFSTR("dsAttrTypeStandard:GroupMembers")
		: CFSTR("dsAttrTypeStandard:NestedGroups"), member->uuid);
	CFTypeRef nested = CFDictionaryGetValue(attributes, CFSTR("dsAttrTypeStandard:NestedGroups"));
	for (CFIndex i = 0; !found && depth < 16 && nested && CFGetTypeID(nested) == CFArrayGetTypeID() && i < CFArrayGetCount(nested); ++i) {
		CFTypeRef value = CFArrayGetValueAtIndex(nested, i);
		uuid_string_t text;
		uuid_t uuid;
		struct principal inner;
		if (CFGetTypeID(value) == CFStringGetTypeID() && CFStringGetCString(value, text, sizeof(text), kCFStringEncodingUTF8)
			&& uuid_parse(text, uuid) == 0 && find_principal(ID_TYPE_UUID, uuid, sizeof(uuid), false, &inner) && !inner.user) {
			found = is_member(member, &inner, depth + 1);
		}
	}
	CFRelease(attributes);
	return found;
}

static void rpc_mbr_check_membership(xpc_object_t message) {
	size_t user_id_size = 0;
	const void* user_id = xpc_dictionary_get_data(message, "user_id", &user_id_size);
	size_t group_id_size = 0;
	const void* group_id = xpc_dictionary_get_data(message, "group_id", &group_id_size);
	struct principal user, group;

	if (!user_id || !group_id) {
		membership_reply_with_error(message, EINVAL);
		return;
	}
	if (!find_principal(xpc_dictionary_get_int64(message, "user_idtype"), user_id, user_id_size, true, &user)
		|| !find_principal(xpc_dictionary_get_int64(message, "group_idtype"), group_id, group_id_size, false, &group)) {
		membership_reply_with_error(message, ENOENT);
		return;
	}

	xpc_object_t reply = xpc_dictionary_create_reply(message);
	xpc_dictionary_set_bool(reply, "ismember", !group.user && is_member(&user, &group, 0));
	xpc_dictionary_set_int64(reply, OD_RPC_ERROR, 0);
	xpc_connection_send_message(xpc_dictionary_get_remote_connection(message), reply);
	xpc_release(reply);
};

static void rpc_mbr_cache_flush(xpc_object_t message) {
	// just ignore this and return success

	xpc_object_t reply = xpc_dictionary_create_reply(message);
	xpc_dictionary_set_int64(reply, OD_RPC_ERROR, 0);
	xpc_connection_send_message(xpc_dictionary_get_remote_connection(message), reply);
	xpc_release(reply);
};

static void handle_new_membership_connection(xpc_connection_t connection) {
	xpc_connection_set_event_handler(connection, ^(xpc_object_t object) {
		xpc_type_t type = xpc_get_type(object);

		if (type == XPC_TYPE_DICTIONARY) {
			membership_log_debug("membership connection received dictionary: %@", object);

			int rpc_version = xpc_dictionary_get_int64(object, OD_RPC_VERSION);

			if (rpc_version != ODD_MEMBERSHIP_CURRENT_RPC_VERSION) {
				membership_log_error("invalid RPC version %d in message: %@", rpc_version, object);
				membership_reply_with_error(object, EINVAL);
				return;
			}

			const char* rpc_name = xpc_dictionary_get_string(object, OD_RPC_NAME);

			membership_log_debug("RPC procedure call message: %@", object);

			switch (odd_rpc_from_name(rpc_name)) {
				case odd_rpc_mbr_identifier_translate:
					rpc_mbr_identifier_translate(object);
					break;
				case odd_rpc_mbr_check_service_membership:
					rpc_mbr_check_service_membership(object);
					break;
				case odd_rpc_mbr_set_identifier_ttl:
					rpc_mbr_set_identifier_ttl(object);
					break;
				case odd_rpc_mbr_check_membership:
					rpc_mbr_check_membership(object);
					break;
				case odd_rpc_mbr_cache_flush:
					rpc_mbr_cache_flush(object);
					break;
				case odd_rpc_unknown:
					membership_log_error("missing or invalid RPC procedure name \"%s\" in message: %@", rpc_name ? rpc_name : "", object);
					membership_reply_with_error(object, EINVAL);
					break;
			}
		} else if (type == XPC_TYPE_ERROR) {
			if (object == XPC_ERROR_CONNECTION_INVALID) {
				membership_log_debug("membership connection invalidated");
			} else {
				membership_log_error("membership connection received XPC error: %@", object);
			}
		} else {
			membership_log_error("unknown XPC object received in service listener: %@", object);
		}
	});
	// requests use getpwnam() and the like, which keep one static result: one at a time
	xpc_connection_set_target_queue(connection, membership_service_queue);
	xpc_connection_resume(connection);
};

int main(int argc, char** argv) {
	membership_service_queue = dispatch_queue_create(ODD_MEMBERSHIP_SERVICE_NAME, DISPATCH_QUEUE_SERIAL);
	if (!membership_service_queue) {
		abort();
	}

	membership_service_listener = xpc_connection_create_mach_service(ODD_MEMBERSHIP_SERVICE_NAME, membership_service_queue, XPC_CONNECTION_MACH_SERVICE_LISTENER);
	if (!membership_service_listener) {
		abort();
	}

	xpc_connection_set_event_handler(membership_service_listener, ^(xpc_object_t object) {
		xpc_type_t type = xpc_get_type(object);

		if (type == XPC_TYPE_CONNECTION) {
			handle_new_membership_connection(object);
		} else if (type == XPC_TYPE_ERROR) {
			general_log_error("service listener received XPC error: %@", object);
		} else {
			general_log_error("unknown XPC object received in service listener: %@", object);
		}
	});

	xpc_connection_resume(membership_service_listener);

	dispatch_main();
	return 0;
};
