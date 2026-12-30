// -[NSDecimalNumber doubleValue] is the double nearest to the decimal number: the one strtod reads from its text.
// Build: clang nsdecimalnumber-double-value.m -framework Foundation
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    int failures = 0;
    @autoreleasepool
    {
        const char *texts[] = { "0", "1", "-1", "0.1", "-122.25831", "0.30000000000000004", "37.871609", "1e23", "1e-100", "9007199254740993",
            "123456789012345678901234567890", "3.14159265358979323846264338327950288", "5e-120", "1.7e127" };
        for (size_t i = 0; i < sizeof(texts) / sizeof(*texts); i++)
        {
            double found = [[NSDecimalNumber decimalNumberWithString:@(texts[i])] doubleValue];
            double expected = strtod(texts[i], NULL);
            if (found != expected)
            {
                printf("FAIL %s: %.17g, not %.17g\n", texts[i], found, expected);
                failures++;
            }
        }
        srandom(1);
        for (int i = 0; i < 20000; i++)
        {
            char text[64];
            snprintf(text, sizeof(text), "%ld%09lde%ld", random(), random() % 1000000000, random() % 100 - 60);
            double found = [[NSDecimalNumber decimalNumberWithString:@(text)] doubleValue];
            if (found != strtod(text, NULL) && failures++ < 5)
                printf("FAIL %s: %.17g, not %.17g\n", text, found, strtod(text, NULL));
        }
    }
    puts(failures ? "FAIL" : "PASS");
    return failures ? 1 : 0;
}
