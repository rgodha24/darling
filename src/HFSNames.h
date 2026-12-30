#ifndef HFSNAMES_H
#define HFSNAMES_H
#include <stddef.h>
#include <stdint.h>
#include <string>
#include "hfsplus.h"

// The order of names in the catalog of an HFS+ volume (negative, 0 or positive): that of Apple's Technical Note TN1150, "Case-Insensitive
// String Comparison Algorithm", in which letters are equal to their lower case ones and some characters are ignored.
// Case-sensitive (HFSX) volumes order them by code unit. The names are big-endian, lengths are in units.
int CompareHFSNames(const unichar* a, size_t lengthA, const unichar* b, size_t lengthB, bool caseSensitive);

// Takes the composed characters of a UTF-8 name apart, as the names in the catalog are, except those that TN1150 leaves alone. Returns false if the
// name is not valid UTF-8.
bool DecomposeHFSName(const std::string& name, std::string& decomposed);

#endif
