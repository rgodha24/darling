#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

static const char *formatName(CFStringRef uti)
{
	if (!uti)
		return "unknown";
	if (CFEqual(uti, CFSTR("public.png"))) return "png";
	if (CFEqual(uti, CFSTR("public.jpeg"))) return "jpeg";
	if (CFEqual(uti, CFSTR("public.tiff"))) return "tiff";
	if (CFEqual(uti, CFSTR("com.apple.icns"))) return "icns";
	if (CFEqual(uti, CFSTR("com.compuserve.gif"))) return "gif";
	if (CFEqual(uti, CFSTR("com.microsoft.bmp"))) return "bmp";
	return "unknown";
}

static CFStringRef utiForFormat(const char *format)
{
	if (!strcasecmp(format, "png")) return CFSTR("public.png");
	if (!strcasecmp(format, "jpeg") || !strcasecmp(format, "jpg")) return CFSTR("public.jpeg");
	if (!strcasecmp(format, "tiff") || !strcasecmp(format, "tif")) return CFSTR("public.tiff");
	if (!strcasecmp(format, "icns")) return CFSTR("com.apple.icns");
	if (!strcasecmp(format, "gif")) return CFSTR("com.compuserve.gif");
	if (!strcasecmp(format, "bmp")) return CFSTR("com.microsoft.bmp");
	return NULL;
}

static void printValue(CFTypeRef value)
{
	if (!value) {
		fputs("(null)", stdout);
		return;
	}
	CFTypeID type = CFGetTypeID(value);
	if (type == CFStringGetTypeID()) {
		char buf[1024];
		if (CFStringGetCString((CFStringRef)value, buf, sizeof(buf), kCFStringEncodingUTF8))
			fputs(buf, stdout);
	} else if (type == CFBooleanGetTypeID()) {
		fputs(CFBooleanGetValue((CFBooleanRef)value) ? "yes" : "no", stdout);
	} else if (type == CFNumberGetTypeID()) {
		double d = 0;
		CFNumberGetValue((CFNumberRef)value, kCFNumberDoubleType, &d);
		if (floor(d) == d)
			printf("%.0f", d);
		else
			printf("%g", d);
	} else if (type == CFArrayGetTypeID()) {
		CFArrayRef array = (CFArrayRef)value;
		for (CFIndex i = 0; i < CFArrayGetCount(array); ++i) {
			if (i) fputs(", ", stdout);
			printValue(CFArrayGetValueAtIndex(array, i));
		}
	} else if (type == CFDictionaryGetTypeID()) {
		CFDictionaryRef dict = (CFDictionaryRef)value;
		CFIndex count = CFDictionaryGetCount(dict);
		const void **keys = calloc((size_t)count, sizeof(*keys));
		const void **values = calloc((size_t)count, sizeof(*values));
		CFDictionaryGetKeysAndValues(dict, keys, values);
		for (CFIndex i = 0; i < count; ++i) {
			if (i) fputs(", ", stdout);
			printValue(keys[i]);
			fputs("=", stdout);
			printValue(values[i]);
		}
		free(keys);
		free(values);
	} else {
		CFStringRef description = CFCopyDescription(value);
		if (description) {
			char buf[1024];
			if (CFStringGetCString(description, buf, sizeof(buf), kCFStringEncodingUTF8))
				fputs(buf, stdout);
			CFRelease(description);
		}
	}
}

static int printProperty(CFDictionaryRef props, CFStringRef type, const char *name, int all);

static int printOneProperty(CFDictionaryRef props, CFStringRef type, const char *name)
{
	if (!strcmp(name, "format")) {
		printf("  format: %s\n", formatName(type));
		return 1;
	}
	CFStringRef key = NULL;
	if (!strcmp(name, "pixelWidth")) key = kCGImagePropertyPixelWidth;
	else if (!strcmp(name, "pixelHeight")) key = kCGImagePropertyPixelHeight;
	else if (!strcmp(name, "space")) key = kCGImagePropertyColorModel;
	else if (!strcmp(name, "depth")) key = kCGImagePropertyDepth;
	else if (!strcmp(name, "hasAlpha")) key = kCGImagePropertyHasAlpha;
	else if (!strcmp(name, "dpiWidth")) key = kCGImagePropertyDPIWidth;
	else if (!strcmp(name, "dpiHeight")) key = kCGImagePropertyDPIHeight;
	if (key != NULL) {
		CFTypeRef value = props ? CFDictionaryGetValue(props, key) : NULL;
		printf("  %s: ", name);
		printValue(value);
		putchar('\n');
		return value != NULL;
	}
	return 0;
}

static int printProperty(CFDictionaryRef props, CFStringRef type, const char *name, int all)
{
	if (all) {
		static const char *const names[] = {
			"pixelWidth", "pixelHeight", "format", "space", "depth",
			"hasAlpha", "dpiWidth", "dpiHeight",
		};
		for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
			printOneProperty(props, type, names[i]);
		return 1;
	}
	return printOneProperty(props, type, name);
}

static CGImageRef createScaled(CGImageRef source, size_t width, size_t height)
{
	CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
	if (!space)
		return NULL;
	CGContextRef context = CGBitmapContextCreate(NULL, width, height, 8, width * 4, space,
		(CGBitmapInfo)kCGImageAlphaPremultipliedLast);
	CGColorSpaceRelease(space);
	if (!context)
		return NULL;
	CGContextSetInterpolationQuality(context, kCGInterpolationHigh);
	CGContextDrawImage(context, CGRectMake(0, 0, (CGFloat)width, (CGFloat)height), source);
	CGImageRef result = CGBitmapContextCreateImage(context);
	CGContextRelease(context);
	return result;
}

int main(int argc, char **argv)
{
	const char *get = NULL, *outPath = NULL, *format = NULL, *input = NULL;
	int resize = 0;
	size_t resizeHeight = 0, resizeWidth = 0;
	int maxLimit = 0;
	size_t maxDim = 0;
	int resampleWidth = 0;
	size_t wantedWidth = 0;

	for (int i = 1; i < argc; ++i) {
		const char *arg = argv[i];
		if (!strcmp(arg, "--getProperty") || !strcmp(arg, "-g")) {
			if (++i >= argc) { fputs("sips: -g needs a property name\n", stderr); return 1; }
			get = argv[i];
		} else if (!strcmp(arg, "-s")) {
			if (i + 2 >= argc) { fputs("sips: -s needs a property and a value\n", stderr); return 1; }
			if (strcmp(argv[i + 1], "format")) {
				fprintf(stderr, "sips: setting %s is not supported\n", argv[i + 1]);
				return 1;
			}
			format = argv[i + 2];
			i += 2;
		} else if (!strcmp(arg, "-z")) {
			if (i + 2 >= argc) { fputs("sips: -z needs height and width\n", stderr); return 1; }
			resizeHeight = strtoul(argv[++i], NULL, 10);
			resizeWidth = strtoul(argv[++i], NULL, 10);
			resize = 1;
		} else if (!strcmp(arg, "-Z")) {
			if (++i >= argc) { fputs("sips: -Z needs a maximum dimension\n", stderr); return 1; }
			maxDim = strtoul(argv[i], NULL, 10);
			maxLimit = 1;
		} else if (!strcmp(arg, "--resampleWidth")) {
			if (++i >= argc) { fputs("sips: --resampleWidth needs a width\n", stderr); return 1; }
			wantedWidth = strtoul(argv[i], NULL, 10);
			resampleWidth = 1;
		} else if (!strcmp(arg, "--out") || !strcmp(arg, "-o")) {
			if (++i >= argc) { fputs("sips: --out needs a path\n", stderr); return 1; }
			outPath = argv[i];
		} else if (arg[0] == '-' && arg[1] != '\0') {
			fprintf(stderr, "sips: option %s is not supported\n", arg);
			return 1;
		} else if (!input) {
			input = arg;
		} else {
			fputs("sips: only one input file is supported\n", stderr);
			return 1;
		}
	}
	if (!input) {
		fputs("sips: no input file\n", stderr);
		return 1;
	}

	CFStringRef pathString = CFStringCreateWithCString(NULL, input, kCFStringEncodingUTF8);
	CFURLRef url = CFURLCreateWithFileSystemPath(NULL, pathString, kCFURLPOSIXPathStyle, false);
	if (pathString) CFRelease(pathString);
	if (!url) { fputs("sips: invalid path\n", stderr); return 1; }
	CGImageSourceRef source = CGImageSourceCreateWithURL(url, NULL);
	if (!source) {
		fprintf(stderr, "sips: cannot read %s\n", input);
		CFRelease(url);
		return 1;
	}
	CFStringRef type = CGImageSourceGetType(source);
	CFDictionaryRef props = CGImageSourceCopyPropertiesAtIndex(source, 0, NULL);

	if (get) {
		printf("%s\n", input);
		int ok = printProperty(props, type, get, !strcmp(get, "all"));
		if (props) CFRelease(props);
		CFRelease(source);
		CFRelease(url);
		if (!ok) {
			fprintf(stderr, "sips: unknown property %s\n", get);
			return 1;
		}
		return 0;
	}

	CFStringRef outUTI = format ? utiForFormat(format) : (type ? CFRetain(type) : NULL);
	if (!outUTI) {
		fprintf(stderr, "sips: unknown format %s\n", format ? format : "(input)");
		if (props) CFRelease(props);
		CFRelease(source);
		CFRelease(url);
		return 1;
	}

	CGImageRef original = CGImageSourceCreateImageAtIndex(source, 0, NULL);
	if (!original) {
		fprintf(stderr, "sips: cannot decode %s\n", input);
		CFRelease(outUTI);
		if (props) CFRelease(props);
		CFRelease(source);
		CFRelease(url);
		return 1;
	}
	size_t width = CGImageGetWidth(original), height = CGImageGetHeight(original);
	size_t newWidth = width, newHeight = height;
	if (resize) {
		newWidth = resizeWidth;
		newHeight = resizeHeight;
	} else if (maxLimit) {
		if (width >= height && width > maxDim)
			newWidth = maxDim, newHeight = (size_t)llround((double)height * maxDim / width);
		else if (height > width && height > maxDim)
			newHeight = maxDim, newWidth = (size_t)llround((double)width * maxDim / height);
	} else if (resampleWidth) {
		newWidth = wantedWidth;
		newHeight = (size_t)llround((double)height * wantedWidth / width);
	}
	if (newWidth < 1) newWidth = 1;
	if (newHeight < 1) newHeight = 1;
	CGImageRef outputImage = original;
	if (newWidth != width || newHeight != height) {
		outputImage = createScaled(original, newWidth, newHeight);
		if (!outputImage) {
			fputs("sips: cannot resize image\n", stderr);
			CGImageRelease(original);
			CFRelease(outUTI);
			if (props) CFRelease(props);
			CFRelease(source);
			CFRelease(url);
			return 1;
		}
	}

	const char *destinationPath = outPath ? outPath : input;
	char tempPath[4096];
	int inPlace = outPath == NULL;
	if (inPlace) {
		snprintf(tempPath, sizeof(tempPath), "%s.sips.%ld", input, (long)getpid());
		destinationPath = tempPath;
		unlink(tempPath);
	}
	CFStringRef destString = CFStringCreateWithCString(NULL, destinationPath, kCFStringEncodingUTF8);
	CFURLRef destURL = destString ? CFURLCreateWithFileSystemPath(NULL, destString, kCFURLPOSIXPathStyle, false) : NULL;
	if (destString) CFRelease(destString);
	CGImageDestinationRef dest = destURL ? CGImageDestinationCreateWithURL(destURL, outUTI, 1, NULL) : NULL;
	if (destURL) CFRelease(destURL);
	int status = 0;
	if (!dest) {
		fprintf(stderr, "sips: cannot create %s as %s\n", destinationPath, formatName(outUTI));
		status = 1;
	} else {
		CGImageDestinationAddImage(dest, outputImage, NULL);
		if (!CGImageDestinationFinalize(dest)) {
			fprintf(stderr, "sips: could not write %s\n", destinationPath);
			status = 1;
		}
		CFRelease(dest);
	}
	if (status == 0 && inPlace) {
		if (rename(tempPath, input) != 0) {
			fprintf(stderr, "sips: cannot replace %s: %s\n", input, strerror(errno));
			unlink(tempPath);
			status = 1;
		}
	}
	if (status != 0 && inPlace)
		unlink(tempPath);
	if (outputImage != original)
		CGImageRelease(outputImage);
	CGImageRelease(original);
	CFRelease(outUTI);
	if (props) CFRelease(props);
	CFRelease(source);
	CFRelease(url);
	return status;
}
