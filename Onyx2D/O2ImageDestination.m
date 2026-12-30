#import <Onyx2D/O2Encoder_BMP.h>
#import <Onyx2D/O2Encoder_GIF.h>
#import <Onyx2D/O2Encoder_JPG.h>
#import <Onyx2D/O2Encoder_PNG.h>
#import <Onyx2D/O2Encoder_TIFF.h>
#import <Onyx2D/O2Exceptions.h>
#import <Onyx2D/O2Image.h>
#import <Onyx2D/O2ImageDestination.h>

// Using the same value as CoreGraphics - that's removing the needs for
// conversion
const CFStringRef kO2ImageDestinationLossyCompressionQuality =
        (const CFStringRef) @"kCGImageDestinationLossyCompressionQuality";
const CFStringRef kO2ImageDestinationBackgroundColor =
        (const CFStringRef) @"kCGImageDestinationBackgroundColor";
const CFStringRef kO2ImageDestinationDPI =
        (const CFStringRef) @"kCGImageDestinationDPI";

struct O2ICNSEncoder {
    CFMutableDataRef data;
    bool failed;
};

static uint32_t icnsTypeForSize(size_t width, size_t height)
{
#define O2_ICNS_TYPE(a, b, c, d) (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 8) | (uint32_t)(d))
    if (width != height)
        return 0;
    switch (width) {
    case 16: return O2_ICNS_TYPE('i', 'c', 'p', '4');
    case 32: return O2_ICNS_TYPE('i', 'c', 'p', '5');
    case 64: return O2_ICNS_TYPE('i', 'c', '1', '2');
    case 128: return O2_ICNS_TYPE('i', 'c', '0', '7');
    case 256: return O2_ICNS_TYPE('i', 'c', '0', '8');
    case 512: return O2_ICNS_TYPE('i', 'c', '0', '9');
    case 1024: return O2_ICNS_TYPE('i', 'c', '1', '0');
    default: return 0;
    }
#undef O2_ICNS_TYPE
}

static void icnsAppendImage(struct O2ICNSEncoder *encoder, O2ImageRef image, CFDictionaryRef properties)
{
    uint32_t type = icnsTypeForSize(O2ImageGetWidth(image), O2ImageGetHeight(image));
    if (type == 0) {
        encoder->failed = true;
        return;
    }
    CFMutableDataRef png = CFDataCreateMutable(NULL, 0);
    O2DataConsumerRef consumer = O2DataConsumerCreateWithCFData(png);
    O2PNGEncoderRef pngEncoder = O2PNGEncoderCreate(consumer);
    O2PNGEncoderWriteImage(pngEncoder, image, properties);
    bool ok = !pngEncoder->_failed;
    O2PNGEncoderDealloc(pngEncoder);
    O2DataConsumerRelease(consumer);
    if (!ok || CFDataGetLength(png) == 0) {
        encoder->failed = true;
        CFRelease(png);
        return;
    }
    uint8_t header[8];
    header[0] = (uint8_t)(type >> 24);
    header[1] = (uint8_t)(type >> 16);
    header[2] = (uint8_t)(type >> 8);
    header[3] = (uint8_t)type;
    uint32_t length = (uint32_t)(CFDataGetLength(png) + 8);
    header[4] = (uint8_t)(length >> 24);
    header[5] = (uint8_t)(length >> 16);
    header[6] = (uint8_t)(length >> 8);
    header[7] = (uint8_t)length;
    CFDataAppendBytes(encoder->data, header, 8);
    CFDataAppendBytes(encoder->data, CFDataGetBytePtr(png), CFDataGetLength(png));
    CFRelease(png);
}

@interface _O2ImageDestination : O2ImageDestination
@end

@implementation O2ImageDestination

typedef enum {
    O2ImageFileUnknown,
    O2ImageFileTIFF,
    O2ImageFileBMP,
    O2ImageFileGIF,
    O2ImageFileJPEG,
    O2ImageFilePNG,
    O2ImageFileJPEG2000,
    O2ImageFileICNS,
} O2ImageFileType;

static O2ImageFileType fileTypeForUTI(CFStringRef uti) {

    if ([(NSString *) uti isEqualToString: @"public.tiff"])
        return O2ImageFileTIFF;

    if ([(NSString *) uti isEqualToString: @"com.microsoft.bmp"])
        return O2ImageFileBMP;

    if ([(NSString *) uti isEqualToString: @"com.compuserve.gif"])
        return O2ImageFileGIF;

    if ([(NSString *) uti isEqualToString: @"public.jpeg"])
        return O2ImageFileJPEG;

    if ([(NSString *) uti isEqualToString: @"public.png"])
        return O2ImageFilePNG;

    if ([(NSString *) uti isEqualToString: @"public.jpeg-2000"])
        return O2ImageFileJPEG2000;

    if ([(NSString *) uti isEqualToString: @"com.apple.icns"])
        return O2ImageFileICNS;

    return O2ImageFileUnknown;
}

CFTypeID O2ImageDestinationGetTypeID(void) {
    return 0;
}

// The types that have an encoder here (fileTypeForUTI also knows JPEG 2000, which
// has none). macOS lists more; the documented answer is never NULL.
// Test: tests/src/imageio_destination_types.c
CFArrayRef O2ImageDestinationCopyTypeIdentifiers(void) {
    const void *types[] = {
        CFSTR("public.png"), CFSTR("public.tiff"), CFSTR("com.microsoft.bmp"),
        CFSTR("com.compuserve.gif"),
        CFSTR("com.apple.icns"),
#ifdef LIBJPEG_PRESENT
        CFSTR("public.jpeg"),
#endif
    };
    return CFArrayCreate(NULL, types, sizeof(types) / sizeof(types[0]),
                         &kCFTypeArrayCallBacks);
}

O2ImageDestinationRef O2ImageDestinationCreateWithData(CFMutableDataRef data,
                                                       CFStringRef type,
                                                       size_t imageCount,
                                                       CFDictionaryRef options)
{
    O2DataConsumerRef consumer = O2DataConsumerCreateWithCFData(data);
    O2ImageDestinationRef self = O2ImageDestinationCreateWithDataConsumer(
            consumer, type, imageCount, options);
    O2DataConsumerRelease(consumer);
    return self;
}

O2ImageDestinationRef
O2ImageDestinationCreateWithDataConsumer(O2DataConsumerRef dataConsumer,
                                         CFStringRef type, size_t imageCount,
                                         CFDictionaryRef options)
{
    // No destination for an unknown type, as on macOS 26.7.3
    if (fileTypeForUTI(type) == O2ImageFileUnknown)
        return NULL;

    O2ImageDestinationRef self =
            NSAllocateObject([O2ImageDestination class], 0, NULL);

    if (self) {

        self->_consumer = O2DataConsumerRetain(dataConsumer);
        self->_type = fileTypeForUTI(type);
        self->_imageCount = imageCount;
        self->_options = (options == NULL) ? NULL : CFRetain(options);

        switch (self->_type) {

        case O2ImageFileUnknown:
            break;

        case O2ImageFileTIFF:
            self->_encoder = O2TIFFEncoderCreate(self->_consumer);
            break;

        case O2ImageFileBMP:
            self->_encoder = O2BMPEncoderCreate(self->_consumer);
            break;

        case O2ImageFileGIF:
            self->_encoder = O2GIFEncoderCreate(self->_consumer);
            break;

        case O2ImageFileJPEG:
#ifdef LIBJPEG_PRESENT
            self->_encoder = O2JPGEncoderCreate(self->_consumer);
#endif
            break;

        case O2ImageFilePNG:
            self->_encoder = O2PNGEncoderCreate(self->_consumer);
            break;

        case O2ImageFileJPEG2000:
            break;

        case O2ImageFileICNS: {
            struct O2ICNSEncoder *encoder = calloc(1, sizeof(*encoder));
            if (encoder != NULL) {
                encoder->data = CFDataCreateMutable(NULL, 0);
                self->_encoder = encoder;
            }
            break;
        }
        }
    }

    return self;
}

O2ImageDestinationRef O2ImageDestinationCreateWithURL(CFURLRef url,
                                                      CFStringRef type,
                                                      size_t imageCount,
                                                      CFDictionaryRef options)
{
    O2DataConsumerRef consumer = O2DataConsumerCreateWithURL(url);
    O2ImageDestinationRef self = O2ImageDestinationCreateWithDataConsumer(
            consumer, type, imageCount, options);
    O2DataConsumerRelease(consumer);
    return self;
}

void O2ImageDestinationSetProperties(O2ImageDestinationRef self,
                                     CFDictionaryRef properties)
{
}

void O2ImageDestinationAddImage(O2ImageDestinationRef self, O2ImageRef image,
                                CFDictionaryRef properties)
{
    // A NULL image counts as none, as on macOS: the BMP and GIF encoders would write nothing for it
    // Nor can one be added to a finished destination, which has no encoder any more.
    if (self == NULL || image == NULL || self->_encoder == NULL)
        return;

    // Not when the destination is made: O2ImageDestinationCopyImageSource needs one nothing was written to.
    if (self->_type == O2ImageFileTIFF && !self->_hasImage)
        O2TIFFEncoderBegin(self->_encoder);

    self->_imageCount--;
    self->_hasImage = YES;

    switch (self->_type) {

    case O2ImageFileUnknown:
        break;

    case O2ImageFileTIFF:
        O2TIFFEncoderWriteImage(self->_encoder, image, properties,
                                (self->_imageCount == 0) ? YES : NO);
        break;

    case O2ImageFileBMP:
        O2BMPEncoderWriteImage(self->_encoder, image, properties);
        break;

    case O2ImageFileGIF:
        O2GIFEncoderWriteImage(self->_encoder, image, properties);
        break;

    case O2ImageFileJPEG:
#ifdef LIBJPEG_PRESENT
        O2JPGEncoderWriteImage(self->_encoder, image, properties);
#endif
        break;

    case O2ImageFilePNG:
        O2PNGEncoderWriteImage(self->_encoder, image, properties);
        break;

    case O2ImageFileJPEG2000:
        break;

    case O2ImageFileICNS:
        icnsAppendImage((struct O2ICNSEncoder *)self->_encoder, image, properties);
        break;
    }
}

void O2ImageDestinationAddImageFromSource(O2ImageDestinationRef self,
                                          O2ImageSourceRef imageSource,
                                          size_t index,
                                          CFDictionaryRef properties)
{
    O2ImageRef image =
            O2ImageSourceCreateImageAtIndex(imageSource, index, NULL);
    O2ImageDestinationAddImage(self, image, properties);
    O2ImageRelease(image);
}

bool O2ImageDestinationFinalize(O2ImageDestinationRef self) {
    if (self == NULL)
        return false;

    // A type without an encoder, such as JPEG 2000, was never written, and a file needs an image.
    bool written = self->_encoder != NULL && self->_hasImage;

    // Without an encoder, as on a second call, there is none to end or free.
    switch (self->_encoder != NULL ? self->_type : O2ImageFileUnknown) {

    case O2ImageFileUnknown:
        break;

    case O2ImageFileTIFF:
        O2TIFFEncoderEnd(self->_encoder);
        O2TIFFEncoderDealloc(self->_encoder);
        self->_encoder = NULL;
        break;

    case O2ImageFileBMP:
        O2BMPEncoderDealloc(self->_encoder);
        self->_encoder = NULL;
        break;

    case O2ImageFileGIF:
        O2GIFEncoderDealloc(self->_encoder);
        self->_encoder = NULL;
        break;

    case O2ImageFileJPEG:
#ifdef LIBJPEG_PRESENT
        O2JPGEncoderDealloc(self->_encoder);
        self->_encoder = NULL;
#endif
        break;

    case O2ImageFilePNG:
        written = written && !((O2PNGEncoderRef) self->_encoder)->_failed;
        O2PNGEncoderDealloc(self->_encoder);
        self->_encoder = NULL;
        break;

    case O2ImageFileJPEG2000:
        break;

    case O2ImageFileICNS: {
        struct O2ICNSEncoder *encoder = (struct O2ICNSEncoder *)self->_encoder;
        written = written && !encoder->failed && encoder->data != NULL && CFDataGetLength(encoder->data) > 0;
        if (written) {
            uint32_t total = (uint32_t)(CFDataGetLength(encoder->data) + 8);
            uint8_t header[8] = { 'i', 'c', 'n', 's', (uint8_t)(total >> 24), (uint8_t)(total >> 16),
                                  (uint8_t)(total >> 8), (uint8_t)total };
            size_t length = (size_t)CFDataGetLength(encoder->data);
            if (O2DataConsumerPutBytes(self->_consumer, header, 8) != 8 ||
                O2DataConsumerPutBytes(self->_consumer, CFDataGetBytePtr(encoder->data), length) != length)
                written = false;
        }
        if (encoder->data != NULL)
            CFRelease(encoder->data);
        free(encoder);
        self->_encoder = NULL;
        break;
    }
    }
    [self->_consumer release]; // This is needed so the consumer can finalize
                               // its work before we exit this function
    self->_consumer = nil;
    if (self->_options)
        CFRelease(self->_options);
    self->_options = NULL;

    return written;
}

bool O2ImageDestinationCopyImageSource(O2ImageDestinationRef self,
                                       O2ImageSourceRef imageSource)
{
    // macOS replaces an image added before; here it is in the file already.
    if (self == NULL || self->_encoder == NULL || self->_hasImage ||
        fileTypeForUTI([imageSource type]) != self->_type)
        return false;

    NSData *data = (NSData *) [imageSource copyEncodedData];
    size_t length = [data length];
    bool copied = length != 0 && O2DataConsumerPutBytes(self->_consumer, [data bytes],
                                                        length) == length;
    [data release];

    // The file is complete: this closes it, and a later Finalize returns false, as on macOS.
    if (copied)
        O2ImageDestinationFinalize(self);
    return copied;
}

// Finalize frees the encoder and the consumer, and does nothing the second time.
- (void) dealloc {
    O2ImageDestinationFinalize(self);
    [super dealloc];
}

@end
