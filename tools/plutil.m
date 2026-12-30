/*
 * Copyright (C) 2026 Darling Developers
 *
 * plutil(1). Options, output and messages are those of the plutil in
 * swift-corelibs-foundation (Sources/plutil) and its help text. Differences:
 * -replace on an array index overwrites the element, as the help text says,
 * and arguments that stop that program (an invalid -date, -append at an index
 * past the end) are errors here. JSON input is not read as JSON5, which
 * NSJSONSerialization here does not know.
 */

#import <Foundation/Foundation.h>
#include <CoreFoundation/CoreFoundation.h>

#include <errno.h>
#include <mach-o/fat.h>
#include <mach-o/loader.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char* const HELP =
	": [command_option] [other_options] file...\n"
	"The file '-' means stdin\n"
	"Command options are (-lint is the default):\n"
	" -help                         show this message and exit\n"
	" -lint                         check the property list files for syntax errors\n"
	" -convert fmt                  rewrite property list files in format\n"
	"                               fmt is one of: xml1 binary1 json swift objc\n"
	"                               note: objc can additionally create a header by adding -header\n"
	" -insert keypath -type value   insert a value into the property list before writing it out\n"
	"                               keypath components are separated by '.' (write '\\.' for a dot in a key);\n"
	"                               a number applied to an array is an index, and inserts there when it comes last\n"
	"                               type is one of: bool, integer, float, date, string, data, xml, json,\n"
	"                               or dictionary, array (both empty, without a value)\n"
	"                               -append after the value adds it to the end of the array at keypath\n"
	" -replace keypath -type value  same as -insert, but it will overwrite an existing value\n"
	" -remove keypath               removes the value at 'keypath' from the property list before writing it out\n"
	" -extract keypath fmt          outputs the value at 'keypath' as a new property list of type 'fmt'\n"
	"                               fmt is one of: xml1 binary1 json raw\n"
	"                               \"-expect type\" after it fails for a value of another type; type is one of:\n"
	"                               bool, integer, float, string, date, data, dictionary, array\n"
	"                               raw prints strings and numbers as they are, true or false, dates in RFC 3339,\n"
	"                               data in base64, the keys of a dictionary, the number of elements of an array;\n"
	"                               it goes to stdout unless -o is given\n"
	" -type keypath                 outputs the type of the value at 'keypath'; takes -expect too\n"
	" -create fmt                   creates an empty property list of the format; the file may be '-' for stdout\n"
	" -p                            print property list in a human-readable fashion\n"
	"                               (not for machine parsing! this 'format' is not stable)\n"
	"Other options, for -convert, -insert, -remove, -replace and -extract:\n"
	" -s                            be silent on success\n"
	" -o path                       write the result there; '-' means stdout\n"
	" -e extension                  specify alternate extension for converted files\n"
	" -r                            if writing JSON, output in human-readable form\n"
	" -n                            no newline after raw output\n"
	" --                            all further arguments are file names\n";

typedef enum { FormatNone, FormatOpenStep, FormatXML, FormatBinary, FormatJSON, FormatSwift, FormatObjC, FormatRaw, FormatType } Format;

typedef struct {
	NSMutableArray* paths;
	NSString* output;
	NSString* extension;
	bool readable, newline, silent;
} Options;

/* What a function that returns nil or false could not do. */
static NSString* problem;

static id give_up(NSString* message)
{
	problem = message;
	return nil;
}

static void print_to(FILE* stream, NSString* text)
{
	const char* bytes = [text UTF8String];
	fputs(bytes ? bytes : "", stream);
}

static void report(NSString* path, NSString* message)
{
	print_to(stderr, [NSString stringWithFormat:@"%@: %@\n", [path isEqualToString:@"-"] ? @"<stdin>" : path, message]);
}

static NSString* describe(NSError* error)
{
	NSString* detail = [[error userInfo] objectForKey:NSDebugDescriptionErrorKey];
	return detail ? detail : [error localizedDescription];
}

/* ---- values ---- */

static bool is_kind(id value, Class class) { return [value isKindOfClass:class]; }

static bool is_bool(id value)
{
	return is_kind(value, [NSNumber class]) && CFGetTypeID((CFTypeRef) value) == CFBooleanGetTypeID();
}

static NSString* type_name(id value)
{
	if (is_bool(value))
		return @"bool";
	if (is_kind(value, [NSNumber class]))
		return CFNumberIsFloatType((CFNumberRef) value) ? @"float" : @"integer";
	if (is_kind(value, [NSString class]))
		return @"string";
	if (is_kind(value, [NSArray class]))
		return @"array";
	if (is_kind(value, [NSDictionary class]))
		return @"dictionary";
	if (is_kind(value, [NSDate class]))
		return @"date";
	if (is_kind(value, [NSData class]))
		return @"data";
	return @"(any)";
}

static NSString* number_text(NSNumber* number)
{
	if (is_bool(number))
		return [number boolValue] ? @"true" : @"false";
	if (CFNumberIsFloatType((CFNumberRef) number))
		return [NSString stringWithFormat:@"%f", [number doubleValue]];
	return [number stringValue];
}

static NSArray* sorted_keys(NSDictionary* dictionary)
{
	return [[dictionary allKeys] sortedArrayUsingComparator:^NSComparisonResult(id a, id b) {
		return [[a description] compare:[b description]
			options:NSNumericSearch | NSCaseInsensitiveSearch | NSForcedOrderingSearch];
	}];
}

static NSString* raw_text(id value)
{
	if (is_kind(value, [NSNumber class]))
		return number_text(value);
	if (is_kind(value, [NSString class]))
		return value;
	if (is_kind(value, [NSArray class]))
		return [NSString stringWithFormat:@"%lu", (unsigned long) [value count]];
	if (is_kind(value, [NSDictionary class]))
		return [sorted_keys(value) componentsJoinedByString:@"\n"];
	if (is_kind(value, [NSDate class]))
		return [[[[NSISO8601DateFormatter alloc] init] autorelease] stringFromDate:value];
	if (is_kind(value, [NSData class]))
		return [value base64EncodedStringWithOptions:0];
	return nil;
}

/* ---- key paths ---- */

static NSArray* split_keypath(NSString* keypath)
{
	NSMutableArray* components = [NSMutableArray array];
	NSMutableString* component = [NSMutableString string];
	const NSUInteger length = [keypath length];
	for (NSUInteger i = 0; i < length; i++) {
		unichar c = [keypath characterAtIndex:i];
		if (c == '.') {
			[components addObject:component];
			component = [NSMutableString string];
			continue;
		}
		if (c == '\\' && i + 1 < length && [keypath characterAtIndex:i + 1] == '.')
			c = [keypath characterAtIndex:++i];
		[component appendString:[NSString stringWithCharacters:&c length:1]];
	}
	[components addObject:component];
	return components;
}

static bool parse_index(NSString* text, NSInteger* index)
{
	const char* bytes = [text UTF8String];
	char* end;
	if (bytes == NULL || !((*bytes >= '0' && *bytes <= '9') || ((*bytes == '-' || *bytes == '+') && bytes[1] >= '0' && bytes[1] <= '9')))
		return false;
	errno = 0;
	*index = strtol(bytes, &end, 10);
	return *end == '\0' && errno == 0;
}

static id value_at(id value, NSArray* keys)
{
	for (NSString* key in keys) {
		NSInteger index;
		if ([key length] == 0)
			return nil;
		if (is_kind(value, [NSDictionary class]))
			value = [value objectForKey:key];
		else if (is_kind(value, [NSArray class]) && parse_index(key, &index) && index >= 0 && index < (NSInteger) [value count])
			value = [value objectAtIndex:index];
		else
			return nil;
		if (value == nil)
			return nil;
	}
	return value;
}

/* A copy of VALUE without what is at KEYS. The whole of it is not removed this way. */
static id removing(id value, NSArray* keys, NSUInteger depth, NSString* keypath)
{
	NSString* key = [keys objectAtIndex:depth];
	const bool last = depth + 1 == [keys count];
	NSString* missing = [NSString stringWithFormat:@"No value to remove at key path %@", keypath];
	id existing = value_at(value, [NSArray arrayWithObject:key]);
	if (existing == nil)
		return give_up(missing);
	id changed = last ? nil : removing(existing, keys, depth + 1, keypath);
	if (!last && changed == nil)
		return nil;

	id copy = [[value mutableCopy] autorelease];
	if (is_kind(value, [NSDictionary class])) {
		if (last)
			[copy removeObjectForKey:key];
		else
			[copy setObject:changed forKey:key];
	} else {
		NSInteger index = 0;
		parse_index(key, &index);
		if (last)
			[copy removeObjectAtIndex:index];
		else
			[copy replaceObjectAtIndex:index withObject:changed];
	}
	return copy;
}

/* A copy of VALUE with NEW at KEYS. */
static id inserting(id value, id new, NSArray* keys, NSUInteger depth, NSString* keypath, bool replace, bool append)
{
	NSString* key = [keys objectAtIndex:depth];
	const bool last = depth + 1 == [keys count];
	id copy = [[value mutableCopy] autorelease];

	if (is_kind(value, [NSDictionary class])) {
		id existing = [value objectForKey:key];
		if (!last) {
			if (existing == nil)
				return give_up([NSString stringWithFormat:@"Key path not found %@", keypath]);
			new = inserting(existing, new, keys, depth + 1, keypath, replace, append);
			if (new == nil)
				return nil;
		} else if (existing && !replace) {
			if (!append)
				return give_up([NSString stringWithFormat:@"Value already exists at key path %@", keypath]);
			if (!is_kind(existing, [NSArray class]))
				return give_up([NSString stringWithFormat:@"Appending to a non-array at key path %@", keypath]);
			new = [existing arrayByAddingObject:new];
		}
		[copy setObject:new forKey:key];
		return copy;
	}
	if (is_kind(value, [NSArray class])) {
		NSInteger index;
		const NSInteger count = [value count];
		if (!parse_index(key, &index))
			return give_up([NSString stringWithFormat:@"Unable to index into array with key path %@", keypath]);
		if (index < 0 || index > count || (index == count && (!last || append)))
			return give_up([NSString stringWithFormat:@"Index %ld out of bounds in array at key path %@", (long) index, keypath]);
		if (!last) {
			new = inserting([value objectAtIndex:index], new, keys, depth + 1, keypath, replace, append);
			if (new == nil)
				return nil;
			[copy replaceObjectAtIndex:index withObject:new];
		} else if (append) {
			id existing = [value objectAtIndex:index];
			if (!is_kind(existing, [NSArray class]))
				return give_up([NSString stringWithFormat:@"Attempt to append value to non-array at key path %@", keypath]);
			[copy replaceObjectAtIndex:index withObject:[existing arrayByAddingObject:new]];
		} else if (replace && index < count) {
			[copy replaceObjectAtIndex:index withObject:new];
		} else {
			[copy insertObject:new atIndex:index];
		}
		return copy;
	}
	return give_up([NSString stringWithFormat:@"Unable to insert value at key path %@", keypath]);
}

/* ---- Swift and Objective-C literals ---- */

static NSString* indentation(NSUInteger spaces)
{
	return [@"" stringByPaddingToLength:spaces withString:@" " startingAtIndex:0];
}

static NSString* stem_of(NSString* path)
{
	return [[path lastPathComponent] stringByDeletingPathExtension];
}

static NSString* variable_name(NSString* path)
{
	NSString* name = [[stem_of(path) stringByReplacingOccurrencesOfString:@"-" withString:@"_"]
		stringByReplacingOccurrencesOfString:@" " withString:@"_"];
	NSMutableCharacterSet* invalid = [[[NSCharacterSet symbolCharacterSet] mutableCopy] autorelease];
	[invalid formUnionWithCharacterSet:[NSCharacterSet controlCharacterSet]];
	return [[name componentsSeparatedByCharactersInSet:invalid] componentsJoinedByString:@""];
}

static NSString* escaped(NSString* text)
{
	for (NSString* escape in [NSArray arrayWithObjects:@"\\b", @"\\s", @"\"", @"\\w", @"\\.", @"\\|", @"\\*", @"\\)", @"\\(", nil])
		text = [text stringByReplacingOccurrencesOfString:escape withString:[@"\\" stringByAppendingString:escape]];
	return text;
}

static bool append_literal(NSMutableString* out, id value, NSUInteger depth, bool swift)
{
	if (is_kind(value, [NSNumber class])) {
		if (swift)
			[out appendString:number_text(value)];
		else
			[out appendFormat:@"@%@", is_bool(value) ? ([value boolValue] ? @"YES" : @"NO") : number_text(value)];
	} else if (is_kind(value, [NSString class])) {
		if (swift)
			[out appendFormat:@"\"%@\"", [escaped(value) stringByReplacingOccurrencesOfString:@"\n" withString:@"\\n"]];
		else
			[out appendFormat:@"@\"%@\"", escaped(value)];
	} else if (is_kind(value, [NSArray class])) {
		[out appendString:swift ? @"[\n" : @"@[\n"];
		for (id element in value) {
			[out appendString:indentation(4 * (depth + 1))];
			if (!append_literal(out, element, depth + 1, swift))
				return false;
			[out appendString:@",\n"];
		}
		[out appendFormat:@"%@]", indentation(4 * depth)];
	} else if (is_kind(value, [NSDictionary class])) {
		[out appendString:swift ? @"[\n" : @"@{\n"];
		for (NSString* key in sorted_keys(value)) {
			[out appendFormat:swift ? @"%@\"%@\" : " : @"%@@\"%@\" : ", indentation(4 * (depth + 1)), key];
			if (!append_literal(out, [value objectForKey:key], depth + 1, swift))
				return false;
			[out appendString:@",\n"];
		}
		[out appendFormat:swift ? @"%@]" : @"%@}", indentation(4 * depth)];
	} else if (swift && is_kind(value, [NSData class])) {
		const uint8_t* bytes = [value bytes];
		[out appendString:@"Data(bytes: ["];
		for (NSUInteger i = 0; i < [value length]; i++)
			[out appendFormat:@"0x%02X,", bytes[i]];
		[out appendString:@"])"];
	} else if (swift && is_kind(value, [NSDate class])) {
		NSString* seconds = [[NSNumber numberWithDouble:[value timeIntervalSinceReferenceDate]] stringValue];
		[out appendFormat:@"Date(timeIntervalSinceReferenceDate: %@%@)", seconds,
			[seconds rangeOfCharacterFromSet:[NSCharacterSet characterSetWithCharactersInString:@".en"]].length ? @"" : @".0"];
	} else {
		return false;
	}
	return true;
}

static NSString* swift_literal(id value, NSString* path)
{
	NSMutableString* out = [NSMutableString stringWithFormat:@"/// Generated from %@\nlet %@", [path lastPathComponent], variable_name(path)];
	const bool dictionary = is_kind(value, [NSDictionary class]);
	if (dictionary || is_kind(value, [NSArray class])) {
		NSMutableSet* types = [NSMutableSet set];
		for (id element in dictionary ? [value allValues] : value)
			[types addObject:type_name(element)];
		if ([types count] > 1)
			[out appendString:dictionary ? @" : [String : Any]" : @" : [Any]"];
	}
	[out appendString:@" = "];
	if (!append_literal(out, value, 0, true))
		return give_up(@"Input contains an object that cannot be represented in Swift literal syntax");
	[out appendString:@"\n"];
	return out;
}

static NSString* objc_declaration(id value, NSString* path)
{
	NSString* class = is_kind(value, [NSNumber class]) ? @"NSNumber" : is_kind(value, [NSString class]) ? @"NSString"
		: is_kind(value, [NSArray class]) ? @"NSArray" : @"NSDictionary";
	return [NSString stringWithFormat:@"%@ * const %@", class, variable_name(path)];
}

static NSString* objc_literal(id value, NSString* path, NSString* output)
{
	NSMutableString* out = [NSMutableString string];
	if (![output isEqualToString:@"-"])
		[out appendFormat:@"#import \"%@.h\"\n\n", stem_of(output)];
	[out appendFormat:@"/// Generated from %@\n__attribute__((visibility(\"hidden\")))\n%@ = ", [path lastPathComponent], objc_declaration(value, path)];
	if (!append_literal(out, value, 0, false))
		return give_up(@"Input contains an object that cannot be represented in Obj-C literal syntax");
	[out appendString:@";\n"];
	return out;
}

/* ---- files ---- */

static NSData* read_path(NSString* path)
{
	if ([path isEqualToString:@"-"]) {
		NSMutableData* data = [NSMutableData data];
		char buffer[65536];
		ssize_t got;
		while ((got = read(STDIN_FILENO, buffer, sizeof(buffer))) > 0 || (got < 0 && errno == EINTR)) {
			if (got > 0)
				[data appendBytes:buffer length:got];
		}
		return got < 0 ? give_up(@"Unable to read file from standard input") : data;
	}
	if ([path length] == 0)
		return give_up(@"Empty path specified");
	NSError* error = nil;
	NSData* data = [NSData dataWithContentsOfFile:path options:0 error:&error];
	return data ? data : give_up([NSString stringWithFormat:@"(%@)", describe(error)]);
}

static id parse_json(NSString* text_or_nil, NSData* data, NSJSONReadingOptions options, NSError** error)
{
	if (text_or_nil)
		data = [text_or_nil dataUsingEncoding:NSUTF8StringEncoding];
	return [NSJSONSerialization JSONObjectWithData:data options:options error:error];
}

static id read_plist(NSData* data, Format* format)
{
	NSError* plist_error = nil;
	NSError* json_error = nil;
	NSPropertyListFormat found = NSPropertyListXMLFormat_v1_0;
	id value = [NSPropertyListSerialization propertyListWithData:data options:NSPropertyListImmutable format:&found error:&plist_error];
	if (value) {
		*format = found == NSPropertyListBinaryFormat_v1_0 ? FormatBinary : found == NSPropertyListOpenStepFormat ? FormatOpenStep : FormatXML;
		return value;
	}
	value = parse_json(nil, data, 0, &json_error);
	*format = FormatJSON;
	return value ? value : give_up([NSString stringWithFormat:@"Property List error: %@ / JSON error: %@", describe(plist_error), describe(json_error)]);
}

static bool write_file(NSData* data, NSString* path)
{
	NSError* error = nil;
	if ([data writeToFile:path options:0 error:&error])
		return true;
	problem = [NSString stringWithFormat:@"(%@)", describe(error)];
	return false;
}

static bool write_stdout(NSData* data, bool newline)
{
	if (fwrite([data bytes], 1, [data length], stdout) != [data length] || (newline && putchar('\n') == EOF) || fflush(stdout) != 0) {
		problem = [NSString stringWithFormat:@"(%s)", strerror(errno)];
		return false;
	}
	return true;
}

static NSData* encode(id value, Format format, const Options* options, NSString* path, NSString* output, NSString* keypath)
{
	NSError* error = nil;
	NSData* data = nil;
	NSString* text = nil;
	switch (format) {
		case FormatXML:
		case FormatBinary: {
			NSPropertyListFormat kind = format == FormatXML ? NSPropertyListXMLFormat_v1_0 : NSPropertyListBinaryFormat_v1_0;
			if (![NSPropertyListSerialization propertyList:value isValidForFormat:kind])
				return give_up(@"Invalid object in plist for property list format");
			data = [NSPropertyListSerialization dataWithPropertyList:value format:kind options:0 error:&error];
			return data ? data : give_up(describe(error));
		}
		case FormatJSON:
			if (![NSJSONSerialization isValidJSONObject:value])
				return give_up(@"Invalid object in plist for JSON format");
			data = [NSJSONSerialization dataWithJSONObject:value
				options:options->readable ? NSJSONWritingPrettyPrinted | NSJSONWritingSortedKeys : 0 error:&error];
			return data ? data : give_up(describe(error));
		case FormatSwift:
			text = swift_literal(value, path);
			break;
		case FormatObjC:
			text = objc_literal(value, path, output);
			break;
		case FormatRaw:
			text = raw_text(value);
			if (text == nil)
				return give_up([NSString stringWithFormat:@"Value at %@ is a %@ type and cannot be extracted in raw format",
					keypath ? keypath : @"unknown key path", type_name(value)]);
			break;
		case FormatType:
			text = type_name(value);
			break;
		default:
			return give_up(@"Conversion to OpenStep format is not supported");
	}
	return [text dataUsingEncoding:NSUTF8StringEncoding];
}

static NSString* with_extension(NSString* path, NSString* extension)
{
	return [[path pathExtension] length] ? [[path stringByDeletingPathExtension] stringByAppendingPathExtension:extension] : path;
}

static bool write_plist(id value, Format format, const Options* options, NSString* path, NSString* keypath, bool header)
{
	NSString* output = options->output;
	if (output == nil) {
		output = options->extension ? with_extension(path, options->extension) : path;
		if (format == FormatObjC || format == FormatSwift)
			output = with_extension(output, format == FormatObjC ? @"m" : @"swift");
	}
	const bool textual = format == FormatRaw || format == FormatType;
	NSData* data = encode(value, format, options, path, output, keypath);
	if (data == nil)
		return false;
	if ([options->output isEqualToString:@"-"] || (options->output == nil && textual))
		return write_stdout(data, textual && options->newline);
	if (!write_file(data, output))
		return false;
	if (!header)
		return true;
	NSString* text = [NSString stringWithFormat:@"#import <Foundation/Foundation.h>\n\n/// Generated from %@\n"
		"__attribute__((visibility(\"hidden\")))\nextern %@;\n", [path lastPathComponent], objc_declaration(value, path)];
	return write_file([text dataUsingEncoding:NSUTF8StringEncoding], with_extension(output, @"h"));
}

/* ---- arguments ---- */

static NSString* shift(NSMutableArray* arguments)
{
	if ([arguments count] == 0)
		return nil;
	NSString* first = [[[arguments objectAtIndex:0] retain] autorelease];
	[arguments removeObjectAtIndex:0];
	return first;
}

static bool shift_if(NSMutableArray* arguments, NSString* expected)
{
	if ([arguments count] == 0 || ![[arguments objectAtIndex:0] isEqualToString:expected])
		return false;
	shift(arguments);
	return true;
}

static bool parse_options(NSMutableArray* arguments, Options* options)
{
	*options = (Options) { .paths = [NSMutableArray array], .newline = true };
	NSString* argument;
	while ((argument = shift(arguments))) {
		if ([argument isEqualToString:@"--"]) {
			[options->paths addObjectsFromArray:arguments];
			break;
		} else if ([argument isEqualToString:@"-n"]) {
			options->newline = false;
		} else if ([argument isEqualToString:@"-s"]) {
			options->silent = true;
		} else if ([argument isEqualToString:@"-r"]) {
			options->readable = true;
		} else if ([argument isEqualToString:@"-o"]) {
			if (!(options->output = shift(arguments)))
				return give_up(@"Missing argument for -o.") != nil;
		} else if ([argument isEqualToString:@"-e"]) {
			if (!(options->extension = shift(arguments)))
				return give_up(@"Missing argument for -e.") != nil;
		} else if ([argument hasPrefix:@"-"] && [argument length] > 1) {
			return give_up([@"unrecognized option: " stringByAppendingString:argument]) != nil;
		} else {
			[options->paths addObject:argument];
		}
	}
	if ([options->paths count] == 0)
		return give_up(@"No files specified.") != nil;
	return true;
}

static bool parse_format(NSString* name, Format* format)
{
	static const struct { const char* name; Format format; } formats[] = {
		{ "NoConversion", FormatNone }, { "openStep", FormatOpenStep }, { "xml1", FormatXML }, { "binary1", FormatBinary },
		{ "json", FormatJSON }, { "swift", FormatSwift }, { "objc", FormatObjC }, { "raw", FormatRaw }, { "type", FormatType },
	};
	for (size_t i = 0; i < sizeof(formats) / sizeof(*formats); i++) {
		if (strcmp(formats[i].name, [name UTF8String]) == 0) {
			*format = formats[i].format;
			return true;
		}
	}
	problem = [@"Unknown format specifier: " stringByAppendingString:name];
	return false;
}

/* The value that "-type value" names; both are taken from ARGUMENTS. */
static id parse_value(NSMutableArray* arguments)
{
	NSString* const usage = @"'Insert' and 'Replace' require a key path, a type, and a value.";
	NSString* type = shift(arguments);
	if (type == nil)
		return give_up(usage);
	if ([type isEqualToString:@"-dictionary"])
		return [NSDictionary dictionary];
	if ([type isEqualToString:@"-array"])
		return [NSArray array];
	if (![[NSArray arrayWithObjects:@"-bool", @"-integer", @"-float", @"-string", @"-date", @"-data", @"-xml", @"-json", nil] containsObject:type])
		return give_up([@"Unknown insert or replace type " stringByAppendingString:type]);

	NSString* text = shift(arguments);
	NSError* error = nil;
	if (text == nil)
		return give_up(usage);
	if ([type isEqualToString:@"-bool"])
		return [NSNumber numberWithBool:[text caseInsensitiveCompare:@"true"] == NSOrderedSame || [text caseInsensitiveCompare:@"yes"] == NSOrderedSame];
	if ([type isEqualToString:@"-integer"])
		return [NSNumber numberWithLongLong:[text longLongValue]];
	if ([type isEqualToString:@"-float"])
		return [NSNumber numberWithDouble:[text doubleValue]];
	if ([type isEqualToString:@"-string"])
		return text;
	if ([type isEqualToString:@"-data"]) {
		NSData* data = [[[NSData alloc] initWithBase64EncodedString:text options:NSDataBase64DecodingIgnoreUnknownCharacters] autorelease];
		return data ? data : give_up(@"Invalid base64 data in argument");
	}
	if ([type isEqualToString:@"-json"]) {
		id value = parse_json(text, nil, NSJSONReadingAllowFragments, &error);
		return value ? value : give_up([@"Unable to parse JSON: " stringByAppendingString:describe(error)]);
	}
	const bool date = [type isEqualToString:@"-date"];
	if (date)
		text = [NSString stringWithFormat:@"<?xml version=\"1.0\" encoding=\"UTF-8\"?><plist version=\"1.0\"><date>%@</date></plist>", text];
	id value = [NSPropertyListSerialization propertyListWithData:[text dataUsingEncoding:NSUTF8StringEncoding]
		options:NSPropertyListImmutable format:NULL error:&error];
	if (value == nil || (date && !is_kind(value, [NSDate class])))
		return give_up([NSString stringWithFormat:@"Unable to parse %@: %@", date ? @"date" : @"xml property list", describe(error)]);
	return value;
}

/* ---- -p ---- */

static void append_pretty(NSMutableString* out, id value, NSUInteger indent)
{
	if (is_kind(value, [NSDictionary class])) {
		[out appendString:@"{\n"];
		for (NSString* key in sorted_keys(value)) {
			[out appendFormat:@"%@\"%@\" => ", indentation(indent), key];
			append_pretty(out, [value objectForKey:key], indent + 2);
		}
		[out appendFormat:@"%@}\n", indentation(indent - 2)];
	} else if (is_kind(value, [NSArray class])) {
		NSUInteger index = 0;
		[out appendString:@"[\n"];
		for (id element in value) {
			[out appendFormat:@"%@%lu => ", indentation(indent), (unsigned long) index++];
			append_pretty(out, element, indent + 2);
		}
		[out appendFormat:@"%@]\n", indentation(indent - 2)];
	} else if (is_kind(value, [NSString class])) {
		[out appendFormat:@"\"%@\"\n", value];
	} else if (is_kind(value, [NSData class])) {
		const uint8_t* bytes = [value bytes];
		const NSUInteger length = [value length];
		[out appendFormat:@"{length = %lu, bytes = 0x", (unsigned long) length];
		for (NSUInteger i = 0; i < length; i++) {
			if (length > 24 && i == 16) {
				[out appendString:@" ... "];
				i = length - 8;
			}
			[out appendFormat:@"%02x", bytes[i]];
		}
		[out appendString:@"}\n"];
	} else if (is_bool(value)) {
		[out appendFormat:@"%@\n", number_text(value)];
	} else {
		[out appendFormat:@"%@\n", [value description]];
	}
}

static bool is_mach_o(NSData* data)
{
	uint32_t magic = 0;
	if ([data length] < sizeof(magic))
		return false;
	memcpy(&magic, [data bytes], sizeof(magic));
	return magic == MH_MAGIC || magic == MH_CIGAM || magic == MH_MAGIC_64 || magic == MH_CIGAM_64
		|| magic == FAT_MAGIC || magic == FAT_CIGAM || magic == FAT_MAGIC_64 || magic == FAT_CIGAM_64;
}

/* The Info.plist in the __TEXT,__info_plist section of a program. */
static id embedded_plist(NSString* path)
{
	id value = [(id) CFBundleCopyInfoDictionaryForURL((CFURLRef) [NSURL fileURLWithPath:path]) autorelease];
	return [value count] ? value : give_up(@"file was executable or library type but did not contain an embedded Info.plist");
}

/* ---- commands ---- */

typedef enum { Lint, Convert, Insert, Remove, Extract, Print, Create } Command;

typedef struct {
	Command command;
	Format format;
	NSString* keypath;
	NSString* expect;
	id value;
	bool replace, append, header;
} Request;

static bool run_on(NSString* path, const Request* request, const Options* options)
{
	if (request->command == Create) {
		id empty = [NSDictionary dictionary];
		Options to_path = *options;
		to_path.output = path;
		NSString* name = [path isEqualToString:@"-"] ? @"-" : path;
		return write_plist(empty, request->format == FormatNone ? FormatXML : request->format, &to_path, name, nil, false);
	}

	NSData* data = read_path(path);
	if (data == nil)
		return false;

	if (request->command == Lint) {
		NSError* error = nil;
		if (![NSPropertyListSerialization propertyListWithData:data options:NSPropertyListImmutable format:NULL error:&error])
			return give_up([NSString stringWithFormat:@"(%@)", describe(error)]) != nil;
		if (!options->silent)
			print_to(stdout, [NSString stringWithFormat:@"%@: OK\n", [path isEqualToString:@"-"] ? @"<stdin>" : path]);
		return true;
	}

	Format existing = FormatXML;
	id plist = request->command == Print && ![path isEqualToString:@"-"] && is_mach_o(data) ? embedded_plist(path) : read_plist(data, &existing);
	if (plist == nil)
		return false;
	Format format = request->format == FormatNone ? existing : request->format;

	switch (request->command) {
		case Print: {
			NSMutableString* text = [NSMutableString string];
			append_pretty(text, plist, 2);
			return write_stdout([text dataUsingEncoding:NSUTF8StringEncoding], false);
		}
		case Insert:
			plist = inserting(plist, request->value, split_keypath(request->keypath), 0, request->keypath, request->replace, request->append);
			break;
		case Remove:
			plist = removing(plist, split_keypath(request->keypath), 0, request->keypath);
			break;
		case Extract:
			plist = value_at(plist, split_keypath(request->keypath));
			if (plist == nil)
				return give_up([@"Could not extract value, error: No value at that key path or invalid key path: "
					stringByAppendingString:request->keypath]) != nil;
			if (request->expect && ![type_name(plist) isEqualToString:request->expect])
				return give_up([NSString stringWithFormat:@"Value at [%@] expected to be %@ but is %@",
					request->keypath, request->expect, type_name(plist)]) != nil;
			break;
		default:
			break;
	}
	return plist && write_plist(plist, format, options, path, request->keypath, request->header);
}

/* Takes the command and its own arguments from ARGUMENTS. */
static bool parse_request(NSMutableArray* arguments, Request* request)
{
	NSString* command = shift(arguments);
	NSString* format = nil;
	if (command == nil)
		return give_up(@"No files specified.") != nil;

	if ([command isEqualToString:@"-lint"]) {
		request->command = Lint;
	} else if ([command isEqualToString:@"-p"]) {
		request->command = Print;
	} else if ([command isEqualToString:@"-convert"]) {
		request->command = Convert;
		if (!(format = shift(arguments)))
			return give_up(@"Missing format specifier for command.") != nil;
		if (!parse_format(format, &request->format))
			return false;
		request->header = shift_if(arguments, @"-header");
		if (request->header && request->format != FormatObjC)
			return give_up(@"-header is only valid for objc literal conversions.") != nil;
	} else if ([command isEqualToString:@"-create"]) {
		request->command = Create;
		if (!(format = shift(arguments)))
			return give_up(@"'Create' requires a plist format.") != nil;
		if (!parse_format(format, &request->format))
			return false;
	} else if ([command isEqualToString:@"-insert"] || [command isEqualToString:@"-replace"]) {
		request->command = Insert;
		request->replace = [command isEqualToString:@"-replace"];
		if (!(request->keypath = shift(arguments)))
			return give_up(@"'Insert' and 'Replace' require a key path, a type, and a value.") != nil;
		if (!(request->value = parse_value(arguments)))
			return false;
		request->append = shift_if(arguments, @"-append") && !request->replace;
	} else if ([command isEqualToString:@"-remove"]) {
		request->command = Remove;
		if (!(request->keypath = shift(arguments)))
			return give_up(@"'Remove' requires a key path.") != nil;
	} else if ([command isEqualToString:@"-extract"] || [command isEqualToString:@"-type"]) {
		request->command = Extract;
		request->format = FormatType;
		request->keypath = shift(arguments);
		if (!request->keypath || ([command isEqualToString:@"-extract"] && !(format = shift(arguments))))
			return give_up(@"'Extract' requires a key path and a plist format.") != nil;
		if (format && !parse_format(format, &request->format))
			return false;
		if (shift_if(arguments, @"-expect")) {
			if (!(request->expect = shift(arguments)))
				return give_up(@"-expect requires a type argument.") != nil;
			if (![[NSArray arrayWithObjects:@"bool", @"integer", @"float", @"string", @"array", @"dictionary", @"date", @"data", nil]
					containsObject:request->expect])
				return give_up([NSString stringWithFormat:@"-expect type [%@] not valid.", request->expect]) != nil;
		}
	} else {
		/* no command: the argument is a file or an option */
		request->command = Lint;
		[arguments insertObject:command atIndex:0];
	}
	return true;
}

int main(int argc, const char* argv[])
{
	@autoreleasepool {
		if (argc > 1 && strcmp(argv[1], "-help") == 0) {
			const char* name = strrchr(argv[0], '/');
			printf("%s%s", name ? name + 1 : argv[0], HELP);
			return 0;
		}

		NSMutableArray* arguments = [NSMutableArray array];
		for (int i = 1; i < argc; i++) {
			NSString* argument = [[NSFileManager defaultManager] stringWithFileSystemRepresentation:argv[i] length:strlen(argv[i])];
			[arguments addObject:argument ? argument : @""];
		}

		Request request = { .command = Lint };
		Options options;
		bool ok = parse_request(arguments, &request) && parse_options(arguments, &options);
		if (ok && (request.command == Lint || request.command == Print)) {
			NSString* name = request.command == Lint ? @"-lint" : @"-p";
			if (options.output || options.extension)
				ok = give_up([NSString stringWithFormat:@"%@ is not used with %@.", options.output ? @"-o" : @"-e", name]) != nil;
			else if (options.silent && request.command == Print)
				fputs("-s doesn't make a lot of sense with -p.\n", stderr);
		}
		if (!ok) {
			print_to(stderr, [problem stringByAppendingString:@"\n"]);
			return 1;
		}

		int status = 0;
		for (NSString* path in options.paths) {
			if (!run_on(path, &request, &options)) {
				report(path, problem);
				status = 1;
			}
		}
		return fflush(stdout) == 0 ? status : 1;
	}
}
