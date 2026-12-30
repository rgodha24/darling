/* uuidgen(1): prints a new random UUID. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <uuid/uuid.h>

int main(int argc, char** argv)
{
	uuid_t uuid;
	uuid_string_t text;
	int header = argc == 2 && strcmp(argv[1], "-hdr") == 0;

	if (argc > 1 && !header)
	{
		fprintf(stderr, "usage: uuidgen [-hdr]\n");
		return EXIT_FAILURE;
	}

	uuid_generate_random(uuid);
	uuid_unparse_upper(uuid, text);
	if (!header)
	{
		puts(text);
		return EXIT_SUCCESS;
	}

	/* CoreFoundation source for a constant with this value */
	printf("// %s\n#define <#Constant Name#> CFUUIDGetConstantUUIDWithBytes(kCFAllocatorSystemDefault", text);
	for (size_t i = 0; i < sizeof(uuid); i++)
		printf(", 0x%02x", uuid[i]);
	puts(")");
	return EXIT_SUCCESS;
}
