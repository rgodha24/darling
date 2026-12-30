#ifndef DARLING_CONVERSION_NETWORK_IFNAME_H
#define DARLING_CONVERSION_NETWORK_IFNAME_H

// The names of interfaces. macOS calls the loopback interface lo0, Linux calls it lo; the others keep their names.
// Both sides of a conversion hold 16 bytes (IFNAMSIZ); a name without a terminator is cut.

static inline void interface_name_copy(char out[16], const char* name)
{
	unsigned int i;
	for (i = 0; i < 15 && name[i] != '\0'; i++)
		out[i] = name[i];
	for (; i < 16; i++)
		out[i] = '\0';
}

static inline void interface_name_to_host(char out[16], const char* name)
{
	interface_name_copy(out, name);
	if (out[0] == 'l' && out[1] == 'o' && out[2] == '0' && out[3] == '\0')
		out[2] = '\0';
	else if (out[0] == 'l' && out[1] == 'o' && out[2] == '\0')
		out[2] = '0'; // no interface has this name here, nor lo0 on the host
}

static inline void interface_name_from_host(char out[16], const char* name)
{
	interface_name_copy(out, name);
	if (out[0] == 'l' && out[1] == 'o' && out[2] == '\0')
		out[2] = '0';
}

#endif
