#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const struct {
	const char *name;
	char type[4];
	size_t pixels;
} icons[] = {
	{ "icon_16x16.png", "icp4", 16 },
	{ "icon_16x16@2x.png", "ic11", 32 },
	{ "icon_32x32.png", "icp5", 32 },
	{ "icon_32x32@2x.png", "ic12", 64 },
	{ "icon_128x128.png", "ic07", 128 },
	{ "icon_128x128@2x.png", "ic13", 256 },
	{ "icon_256x256.png", "ic08", 256 },
	{ "icon_256x256@2x.png", "ic14", 512 },
	{ "icon_512x512.png", "ic09", 512 },
	{ "icon_512x512@2x.png", "ic10", 1024 },
};

static void put_be32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)(v >> 24);
	p[1] = (uint8_t)(v >> 16);
	p[2] = (uint8_t)(v >> 8);
	p[3] = (uint8_t)v;
}

static uint32_t get_be32(const uint8_t *p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static uint8_t *readFile(const char *path, size_t *length)
{
	FILE *f = fopen(path, "rb");
	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	long size = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (size <= 0) {
		fclose(f);
		return NULL;
	}
	uint8_t *data = malloc((size_t)size);
	if (!data || fread(data, 1, (size_t)size, f) != (size_t)size) {
		free(data);
		fclose(f);
		return NULL;
	}
	fclose(f);
	*length = (size_t)size;
	return data;
}

static int writeFile(const char *path, const uint8_t *data, size_t length)
{
	FILE *f = fopen(path, "wb");
	if (!f) {
		fprintf(stderr, "iconutil: cannot create %s: %s\n", path, strerror(errno));
		return 0;
	}
	if (fwrite(data, 1, length, f) != length || fclose(f) != 0) {
		fprintf(stderr, "iconutil: cannot write %s\n", path);
		return 0;
	}
	return 1;
}

static int validPNG(const uint8_t *data, size_t length, size_t expectedPixels)
{
	CFDataRef cfdata = CFDataCreate(NULL, data, (CFIndex)length);
	if (!cfdata)
		return 0;
	CGImageSourceRef source = CGImageSourceCreateWithData(cfdata, NULL);
	int ok = 0;
	if (source) {
		CFStringRef type = CGImageSourceGetType(source);
		if (type && CFEqual(type, CFSTR("public.png"))) {
			CGImageRef image = CGImageSourceCreateImageAtIndex(source, 0, NULL);
			if (image) {
				if (!expectedPixels ||
				    (CGImageGetWidth(image) == expectedPixels && CGImageGetHeight(image) == expectedPixels))
					ok = 1;
				CGImageRelease(image);
			}
		}
		CFRelease(source);
	}
	CFRelease(cfdata);
	return ok;
}

static char *defaultOutput(const char *input, const char *oldSuffix, const char *newSuffix)
{
	size_t len = strlen(input);
	while (len > 1 && input[len - 1] == '/')
		len--;
	size_t oldLen = strlen(oldSuffix);
	char *out = malloc(len + strlen(newSuffix) + 2);
	if (!out)
		return NULL;
	memcpy(out, input, len);
	out[len] = '\0';
	if (len >= oldLen && !strcmp(out + len - oldLen, oldSuffix)) {
		strcpy(out + len - oldLen, newSuffix);
	} else {
		strcpy(out + len, newSuffix);
	}
	return out;
}

static int makeICNS(const char *iconset, const char *output)
{
	uint8_t *data = NULL;
	size_t total = 0, capacity = 0;
	int found = 0;
	for (size_t i = 0; i < sizeof(icons) / sizeof(icons[0]); ++i) {
		char path[4096];
		snprintf(path, sizeof(path), "%s/%s", iconset, icons[i].name);
		size_t length = 0;
		uint8_t *png = readFile(path, &length);
		if (!png)
			continue;
		if (!validPNG(png, length, icons[i].pixels)) {
			fprintf(stderr, "iconutil: %s is not a %zux%zu PNG image\n", path, icons[i].pixels, icons[i].pixels);
			free(png);
			free(data);
			return 1;
		}
		if (total + length + 8 > capacity) {
			capacity = (total + length + 8) * 2 + 256;
			uint8_t *grown = realloc(data, capacity);
			if (!grown) {
				free(png);
				free(data);
				return 1;
			}
			data = grown;
		}
		memcpy(data + total, icons[i].type, 4);
		put_be32(data + total + 4, (uint32_t)(length + 8));
		memcpy(data + total + 8, png, length);
		total += length + 8;
		found++;
		free(png);
	}
	if (!found) {
		fprintf(stderr, "iconutil: no icon images in %s\n", iconset);
		free(data);
		return 1;
	}
	uint8_t *file = malloc(total + 8);
	if (!file) {
		free(data);
		return 1;
	}
	memcpy(file, "icns", 4);
	put_be32(file + 4, (uint32_t)(total + 8));
	if (data)
		memcpy(file + 8, data, total);
	int ok = writeFile(output, file, total + 8);
	free(file);
	free(data);
	return ok ? 0 : 1;
}

static int makeIconset(const char *icnsPath, const char *output)
{
	size_t length = 0;
	uint8_t *data = readFile(icnsPath, &length);
	if (!data) {
		fprintf(stderr, "iconutil: cannot read %s\n", icnsPath);
		return 1;
	}
	if (length < 8 || memcmp(data, "icns", 4) != 0) {
		fprintf(stderr, "iconutil: %s is not an ICNS file\n", icnsPath);
		free(data);
		return 1;
	}
	if (mkdir(output, 0755) != 0 && errno != EEXIST) {
		fprintf(stderr, "iconutil: cannot create %s: %s\n", output, strerror(errno));
		free(data);
		return 1;
	}
	size_t total = get_be32(data + 4);
	if (total > length)
		total = length;
	size_t offset = 8;
	int found = 0;
	while (offset + 8 <= total) {
		const char *name = NULL;
		size_t pixels = 0;
		for (size_t i = 0; i < sizeof(icons) / sizeof(icons[0]); ++i) {
			if (!memcmp(data + offset, icons[i].type, 4)) {
				name = icons[i].name;
				pixels = icons[i].pixels;
				break;
			}
		}
		uint32_t chunkLength = get_be32(data + offset + 4);
		if (chunkLength < 8 || offset + chunkLength > total)
			break;
		if (name && validPNG(data + offset + 8, chunkLength - 8, pixels)) {
			char path[4096];
			snprintf(path, sizeof(path), "%s/%s", output, name);
			if (!writeFile(path, data + offset + 8, chunkLength - 8)) {
				free(data);
				return 1;
			}
			found++;
		}
		offset += chunkLength;
	}
	free(data);
	if (!found) {
		fprintf(stderr, "iconutil: no PNG icon images in %s\n", icnsPath);
		return 1;
	}
	return 0;
}

int main(int argc, char **argv)
{
	const char *kind = NULL, *out = NULL, *input = NULL;
	for (int i = 1; i < argc; ++i) {
		if (!strcmp(argv[i], "-c")) {
			if (++i >= argc) { fputs("iconutil: -c needs icns or iconset\n", stderr); return 1; }
			kind = argv[i];
		} else if (!strcmp(argv[i], "-o")) {
			if (++i >= argc) { fputs("iconutil: -o needs an output path\n", stderr); return 1; }
			out = argv[i];
		} else if (argv[i][0] == '-') {
			fprintf(stderr, "iconutil: option %s is not supported\n", argv[i]);
			return 1;
		} else if (!input) {
			input = argv[i];
		} else {
			fputs("iconutil: only one input is supported\n", stderr);
			return 1;
		}
	}
	if (!kind || !input) {
		fputs("usage: iconutil -c icns [-o output.icns] iconset.iconset\n"
		      "       iconutil -c iconset [-o output.iconset] icon.icns\n", stderr);
		return 1;
	}
	if (!strcmp(kind, "icns")) {
		char *fallback = out ? NULL : defaultOutput(input, ".iconset", ".icns");
		const char *output = out ? out : fallback;
		int status = output ? makeICNS(input, output) : 1;
		free(fallback);
		return status;
	}
	if (!strcmp(kind, "iconset")) {
		char *fallback = out ? NULL : defaultOutput(input, ".icns", ".iconset");
		const char *output = out ? out : fallback;
		int status = output ? makeIconset(input, output) : 1;
		free(fallback);
		return status;
	}
	fprintf(stderr, "iconutil: unknown output type %s (expected icns or iconset)\n", kind);
	return 1;
}
