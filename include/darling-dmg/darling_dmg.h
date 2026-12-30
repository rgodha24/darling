/*
 * libdarling-dmg: attaching disk images in Darling.
 *
 * This is Darling's own private interface, used by hdiutil and DiskImageMounter. It is not modelled on any Apple
 * framework and is not part of the macOS API.
 *
 * Every function that returns int returns 0 on success or an errno value; none of them sets errno.
 */
#ifndef DARLING_DMG_H
#define DARLING_DMG_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct darling_dmg_image darling_dmg_image;

/* Opens a disk image for attaching. ENOENT/EACCES/... for a file that cannot be opened,
 * EFTYPE for a file that is not a disk image this library can read. */
int darling_dmg_open(const char* path, darling_dmg_image** out);
/* Opens the same regular file described by fd, without reopening its name. */
int darling_dmg_open_fd(int fd, darling_dmg_image** out);

/* The parser's explanation for the last failed open in this thread, or null.
 * The pointer remains valid until this thread calls an open function again. */
const char* darling_dmg_open_error_message(void);
void darling_dmg_close(darling_dmg_image* image);

struct darling_dmg_attachment_info {
	const char* volume_kind;
	const char* volume_name;
	uint64_t volume_size;
	uint32_t volume_block_size;
};

/* Describes the supported volume without mounting it and duplicates the opened image descriptor.
 * The caller closes the descriptor. The strings remain valid until darling_dmg_close. */
int darling_dmg_copy_attachment_info(darling_dmg_image* image, int* fd, struct darling_dmg_attachment_info* info);

/* The name of the volume in the image, UTF-8. Valid until darling_dmg_close. */
const char* darling_dmg_volume_name(darling_dmg_image* image);

/* The mounted file-system kind, such as "hfs" or "prodos". Valid until darling_dmg_close. */
const char* darling_dmg_filesystem_kind(darling_dmg_image* image);

/* The partition scheme of the image's whole disk: "GUID_partition_scheme", "Apple_partition_scheme", or "" for an
 * image without a partition map. Valid until darling_dmg_close. */
const char* darling_dmg_partition_scheme(darling_dmg_image* image);

enum {
	DARLING_DMG_MOUNT_NODEV = 1u << 0,
	DARLING_DMG_MOUNT_NOSUID = 1u << 1,
	DARLING_DMG_MOUNT_NOATIME = 1u << 2,
	DARLING_DMG_MOUNT_NOBROWSE = 1u << 3,
	DARLING_DMG_MOUNT_WRITABLE = 1u << 4, /* for an image that darling_dmg_is_writable allows it for; the image is written when the volume is unmounted */
};

struct darling_dmg_mount_options {
	uint32_t flags;
	uint32_t uid; /* UINT32_MAX preserves the image's owner */
	uint32_t gid; /* UINT32_MAX preserves the image's group */
	const char* source_name; /* Optional BSD device path used as the mount source. */
};

/* Private metadata on the root of a mount with a BSD device path. */
#define DARLING_DMG_IMAGE_PATH_XATTR "org.darlinghq.disk-image-path"

/* Whether the volume can be mounted with DARLING_DMG_MOUNT_WRITABLE: an HFS+ volume in an image without compression or checksums (UDRW),
 * whose file the caller can write to. */
int darling_dmg_is_writable(darling_dmg_image* image);

struct darling_dmg_attach_options {
	const char* mount_root;  /* directory the mount point is made in; NULL means "/Volumes" */
	const char* mount_point; /* exact mount point; NULL means one is made in mount_root from the volume name */
};

/* Mounts the image's volume read-only. The volume stays mounted after the calling process exits. When the image is
 * attached already, nothing is mounted: its mount point is returned and the options are ignored.
 * The mount point used is written to mount_point (NUL-terminated); ENAMETOOLONG if it does not fit. */
int darling_dmg_attach(darling_dmg_image* image, const struct darling_dmg_attach_options* options,
	char* mount_point, size_t mount_point_size);

int darling_dmg_attach_with_mount_options(darling_dmg_image* image, const struct darling_dmg_attach_options* options,
	const struct darling_dmg_mount_options* mount_options, char* mount_point, size_t mount_point_size);

/* Calls report for every image that is attached. */
void darling_dmg_list_attached(void (*report)(const char* image_path, const char* mount_point, void* context), void* context);

/* The mount point of the image's volume when the image (the file it was opened from, symbolic links resolved) is
 * attached already, NUL-terminated. ENOENT when it is not attached; ENAMETOOLONG if the mount point does not fit. */
int darling_dmg_attached_mount_point(darling_dmg_image* image, char* mount_point, size_t mount_point_size);

/* What the file system said when the last darling_dmg_attach on this image failed to mount it (e.g. a FUSE or
 * fusermount error), UTF-8, possibly several lines; NULL if nothing. Valid until the next attach or close. */
const char* darling_dmg_attach_messages(darling_dmg_image* image);

/* Unmounts the volume mounted at mount_point (MNT_FORCE when force is non-zero) and removes the mount point
 * directory. ENOENT if nothing is mounted there; otherwise the error unmount(2) failed with. */
int darling_dmg_detach(const char* mount_point, int force);

/* Licence agreement ("SLA") an image asks to be accepted before it is attached, in one language. */
struct darling_dmg_license {
	const char* language;      /* BCP 47 tag, e.g. "en-US", "de-DE", "ja-JP" */
	int is_default;            /* the language the image names as its default */
	int is_rtf;                /* text is RTF rather than plain text */
	const char* text;          /* UTF-8; line breaks are '\n' */
	const char* language_name; /* the remaining strings are UTF-8, NULL if the image does not provide them */
	const char* agree;
	const char* disagree;
	const char* print;
	const char* save;
	const char* message;       /* the prompt shown with the buttons */
};

/* Number of languages the image's agreement comes in; 0 if it has none (or one that cannot be read). */
size_t darling_dmg_license_count(darling_dmg_image* image);
/* NULL if index is out of range. Valid until darling_dmg_close. */
const struct darling_dmg_license* darling_dmg_license_at(darling_dmg_image* image, size_t index);
/* The agreement in the first of the preferred languages (BCP 47 tags, '_' accepted for '-') the image has, matched
 * by the full tag first and then by language alone; otherwise the default one. NULL if the image has none. */
const struct darling_dmg_license* darling_dmg_license_for_languages(darling_dmg_image* image,
	const char* const* preferred, size_t count);

/* The formats that images are written in, by the names that hdiutil(1) has for them. */
enum darling_dmg_format {
	DARLING_DMG_FORMAT_UDRW, /* the sectors of the disk and nothing else */
	DARLING_DMG_FORMAT_UDRO, /* UDIF, not compressed */
	DARLING_DMG_FORMAT_UDZO, /* UDIF, compressed with zlib */
	DARLING_DMG_FORMAT_UDBZ, /* UDIF, compressed with bzip2 */
	DARLING_DMG_FORMAT_ULFO, /* UDIF, compressed with LZFSE */
	DARLING_DMG_FORMAT_ULMO, /* UDIF, compressed with LZMA */
};

struct darling_dmg_create_options {
	const char* volume_name;      /* UTF-8 */
	const char* const* sources;   /* what is copied into the volume */
	size_t source_count;
	int copy_contents;            /* the sources are directories, and what is in them is copied to the root of the volume, not they themselves */
	uint64_t size;                /* of the whole disk in bytes; 0 makes it as large as the sources need */
	enum darling_dmg_format format;
	int compression_level;        /* of the compressor of the format, or -1 */
	int partition_map;            /* a GUID partition map with the volume as its only partition */
	int case_sensitive;           /* an HFSX volume, whose names are case-sensitive, instead of an HFS+ one */
	int journaled;
	int overwrite;                /* a file that is at path */
};

/* Makes a disk image with a new HFS+ volume at path. Returns 0, or -1 with the reason in darling_dmg_write_error_message; then the
 * file at path is as it was. */
int darling_dmg_create(const char* path, const struct darling_dmg_create_options* options);

/* Writes the disk in the image at source, which can have any format that darling_dmg_open reads partitions from, to a new image.
 * Returns like darling_dmg_create. */
int darling_dmg_convert(const char* source, const char* path, enum darling_dmg_format format, int compression_level, int overwrite);

/* Changes the size in bytes of an image for that darling_dmg_is_writable is true, and that is not attached; 0 makes it as small as its files allow. */
int darling_dmg_resize(const char* path, uint64_t size);

/* The smallest size in bytes that darling_dmg_resize accepts for the image, the one it has and the one that its disk has space for. */
int darling_dmg_size_limits(const char* path, uint64_t* minimum, uint64_t* current, uint64_t* maximum);

/* Compares a UDIF image with its checksums. report gets each of them: the name of the part of the disk, or "" for the ones of the image itself.
 * Returns 1 if all are right, 0 if not, and -1 with a message if the image has none or cannot be read. */
int darling_dmg_verify(const char* path, void (*report)(const char* part, uint32_t crc, int valid, void* context), void* context);

/* Why the last function above failed in this thread, or null. */
const char* darling_dmg_write_error_message(void);

#ifdef __cplusplus
}
#endif

#endif
