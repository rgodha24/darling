// MAP_JIT is for private anonymous memory at an address the system picks: mmap() refuses it with EINVAL together with
// MAP_FIXED, MAP_SHARED, a file or MAP_RESILIENT_* (bsd/kern/kern_mman.c, mmap()).
// Prints PASS.
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static int failures;

static void refused(const char *what, void *start, int flags, int fd) {
    errno = 0;
    void *p = mmap(start, (size_t)getpagesize(), PROT_READ | PROT_WRITE, flags | MAP_JIT, fd, 0);
    if (p != MAP_FAILED || errno != EINVAL) {
        printf("FAIL %s: address %p, errno %d\n", what, p, errno);
        failures++;
    }
}

int main(void) {
    const size_t page = (size_t)getpagesize();
    FILE *file = tmpfile();
    char *kept = mmap(NULL, page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (file == NULL || ftruncate(fileno(file), (off_t)page) != 0 || kept == MAP_FAILED) {
        perror("setup");
        return 1;
    }
    strcpy(kept, "kept");

    refused("shared", NULL, MAP_SHARED | MAP_ANON, -1);
    refused("fixed", kept, MAP_PRIVATE | MAP_ANON | MAP_FIXED, -1);
    refused("file", NULL, MAP_PRIVATE, fileno(file));
    refused("resilient codesign", NULL, MAP_PRIVATE | MAP_ANON | MAP_RESILIENT_CODESIGN, -1);
    refused("resilient media", NULL, MAP_PRIVATE | MAP_ANON | MAP_RESILIENT_MEDIA, -1);
    if (strcmp(kept, "kept") != 0) {
        printf("FAIL: a refused MAP_FIXED replaced the old mapping\n");
        failures++;
    }

    void *code = mmap(NULL, page, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON | MAP_JIT, -1, 0);
    if (code == MAP_FAILED) {
        printf("FAIL: a plain MAP_JIT mapping, errno %d\n", errno);
        failures++;
    }
    puts(failures ? "FAIL" : "PASS");
    return failures != 0;
}
