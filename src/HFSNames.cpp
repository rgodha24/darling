#include "HFSNames.h"
#include "be.h"
#include <unicode/normalizer2.h>
#include <unicode/unistr.h>
using icu::UnicodeString;

namespace
{
	// Upper case letters first, first + step ... last, and what is added to get the lower case one. Letters that HFS+ stores
	// as a base letter and a combining mark are not in here.
	struct CaseRange
	{
		uint16_t first, last;
		uint8_t step;
		int16_t delta;
	};
}

static const CaseRange caseRanges[] = {
	{ 0x0041, 0x005a, 1, 32 }, { 0x00c6, 0x00c6, 1, 32 }, { 0x00d0, 0x00d0, 1, 32 }, { 0x00d8, 0x00d8, 1, 32 }, { 0x00de, 0x00de, 1, 32 },
	// Latin Extended
	{ 0x0110, 0x0110, 1, 1 }, { 0x0126, 0x0126, 1, 1 }, { 0x0132, 0x0132, 1, 1 }, { 0x013f, 0x0141, 2, 1 }, { 0x014a, 0x014a, 1, 1 },
	{ 0x0152, 0x0152, 1, 1 }, { 0x0166, 0x0166, 1, 1 }, { 0x0181, 0x0181, 1, 210 }, { 0x0182, 0x0184, 2, 1 }, { 0x0186, 0x0186, 1, 206 },
	{ 0x0187, 0x0187, 1, 1 }, { 0x0189, 0x018a, 1, 205 }, { 0x018b, 0x018b, 1, 1 }, { 0x018e, 0x018e, 1, 79 }, { 0x018f, 0x018f, 1, 202 },
	{ 0x0190, 0x0190, 1, 203 }, { 0x0191, 0x0191, 1, 1 }, { 0x0193, 0x0193, 1, 205 }, { 0x0194, 0x0194, 1, 207 }, { 0x0196, 0x0196, 1, 211 },
	{ 0x0197, 0x0197, 1, 209 }, { 0x0198, 0x0198, 1, 1 }, { 0x019c, 0x019c, 1, 211 }, { 0x019d, 0x019d, 1, 213 }, { 0x019f, 0x019f, 1, 214 },
	{ 0x01a2, 0x01a4, 2, 1 }, { 0x01a7, 0x01a7, 1, 1 }, { 0x01a9, 0x01a9, 1, 218 }, { 0x01ac, 0x01ac, 1, 1 }, { 0x01ae, 0x01ae, 1, 218 },
	{ 0x01b1, 0x01b2, 1, 217 }, { 0x01b3, 0x01b5, 2, 1 }, { 0x01b7, 0x01b7, 1, 219 }, { 0x01b8, 0x01b8, 1, 1 }, { 0x01bc, 0x01bc, 1, 1 },
	{ 0x01c4, 0x01c4, 1, 2 }, { 0x01c5, 0x01c5, 1, 1 }, { 0x01c7, 0x01c7, 1, 2 }, { 0x01c8, 0x01c8, 1, 1 }, { 0x01ca, 0x01ca, 1, 2 },
	{ 0x01cb, 0x01cb, 1, 1 }, { 0x01e4, 0x01e4, 1, 1 }, { 0x01f1, 0x01f1, 1, 2 }, { 0x01f2, 0x01f2, 1, 1 },
	// Greek and Coptic
	{ 0x0391, 0x03a1, 1, 32 }, { 0x03a3, 0x03a9, 1, 32 }, { 0x03e2, 0x03ee, 2, 1 },
	// Cyrillic
	{ 0x0402, 0x0404, 2, 80 }, { 0x0405, 0x0406, 1, 80 }, { 0x0408, 0x040b, 1, 80 }, { 0x040f, 0x040f, 1, 80 }, { 0x0410, 0x0418, 1, 32 },
	{ 0x041a, 0x042f, 1, 32 }, { 0x0460, 0x0474, 2, 1 }, { 0x0478, 0x0480, 2, 1 }, { 0x0490, 0x04be, 2, 1 }, { 0x04c3, 0x04c3, 1, 1 },
	{ 0x04c7, 0x04c7, 1, 1 }, { 0x04cb, 0x04cb, 1, 1 },
	// Armenian, Georgian, Roman numerals, full width Latin
	{ 0x0531, 0x0556, 1, 48 }, { 0x10a0, 0x10c5, 1, 48 }, { 0x2160, 0x216f, 1, 16 }, { 0xff21, 0xff3a, 1, 32 },
};

// The unit to compare for c, or 0 if it is ignored. NUL, which begins the names of private folders, comes after everything.
static uint16_t foldCase(uint16_t c)
{
	if (c == 0)
		return 0xffff;
	if ((c >= 0x200c && c <= 0x200f) || (c >= 0x202a && c <= 0x202e) || (c >= 0x206a && c <= 0x206f) || c == 0xfeff)
		return 0;

	size_t low = 0, high = sizeof(caseRanges) / sizeof(caseRanges[0]);
	while (low < high)
	{
		const size_t middle = (low + high) / 2;
		if (caseRanges[middle].last < c)
			low = middle + 1;
		else
			high = middle;
	}
	if (low == sizeof(caseRanges) / sizeof(caseRanges[0]) || c < caseRanges[low].first || (c - caseRanges[low].first) % caseRanges[low].step)
		return c;
	return c + caseRanges[low].delta;
}

// The next unit of the name that is not ignored, or 0 at its end.
static uint32_t nextUnit(const unichar* name, size_t length, size_t& position)
{
	while (position < length)
	{
		const uint16_t unit = foldCase(be(name[position++]));
		if (unit != 0)
			return unit;
	}
	return 0;
}

int CompareHFSNames(const unichar* a, size_t lengthA, const unichar* b, size_t lengthB, bool caseSensitive)
{
	if (caseSensitive)
	{
		for (size_t i = 0; i < lengthA && i < lengthB; i++)
		{
			if (a[i] != b[i])
				return be(a[i]) < be(b[i]) ? -1 : 1;
		}
		return lengthA == lengthB ? 0 : lengthA < lengthB ? -1 : 1;
	}

	size_t positionA = 0, positionB = 0;
	for (;;)
	{
		const uint32_t unitA = nextUnit(a, lengthA, positionA), unitB = nextUnit(b, lengthB, positionB);
		if (unitA != unitB)
			return unitA < unitB ? -1 : 1;
		if (unitA == 0)
			return 0;
	}
}

bool DecomposeHFSName(const std::string& name, std::string& decomposed)
{
	UErrorCode error = U_ZERO_ERROR;
	const icu::Normalizer2* decomposer = icu::Normalizer2::getNFDInstance(error);
	const UnicodeString text = UnicodeString::fromUTF8(name);
	UnicodeString result, run;

	std::string back;
	text.toUTF8String(back);
	if (back != name || U_FAILURE(error))
		return false;
	for (int32_t i = 0; i < text.length(); i = text.moveIndex32(i, 1))
	{
		const UChar32 c = text.char32At(i);
		if ((c >= 0x2000 && c <= 0x2fff) || (c >= 0xf900 && c <= 0xfaff) || (c >= 0x2f800 && c <= 0x2faff))
		{
			result += decomposer->normalize(run, error);
			result += c;
			run.remove();
		}
		else
			run += c;
	}
	result += decomposer->normalize(run, error);
	decomposed.clear();
	result.toUTF8String(decomposed);
	return U_SUCCESS(error);
}
