#ifndef _USER_FOLDER_H
#define _USER_FOLDER_H

#include <sys/types.h>

// The directory of a user below /var/folders, as in Apple's published _dirhelper.c (Libc-997.90.3, encode_uuid_uid()):
// the user's UUID and uid, five bits a character, with a slash after the second. The UUID is the one macOS gives a uid
// without a directory record (mbr_uid_to_uuid(3) returns it for every system account), so root's directory is the one
// it has on a Mac, zz/zyxvpxvq6csfxvn_n0000000000000, and no lookup is needed: opendirectoryd itself comes here.
static inline void user_folder(uid_t uid, char out[34])
{
	static const char encode[] = "0123456789_bcdfghjklmnpqrstvwxyz";
	unsigned char bytes[20] = { 0xff, 0xff, 0xee, 0xee, 0xdd, 0xdd, 0xcc, 0xcc, 0xbb, 0xbb, 0xaa, 0xaa };

	for (int i = 0; i < 4; i++)
		bytes[12 + i] = bytes[16 + i] = (unsigned char) (uid >> (24 - 8 * i));

	for (int i = 0; i < 32; i++)
	{
		const int bit = i * 5;
		const unsigned pair = bytes[bit / 8] << 8 | (bit / 8 + 1 < 20 ? bytes[bit / 8 + 1] : 0);

		if (i == 2)
			*out++ = '/';
		*out++ = encode[(pair >> (11 - bit % 8)) & 31];
	}
	*out = '\0';
}

#endif
