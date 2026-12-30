/*
 This file is part of Darling.

 Darling is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 Darling is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with Darling.  If not, see <http://www.gnu.org/licenses/>.
*/

#include <CoreGraphics/CGSession.h>
#include <CoreGraphics/CoreGraphicsPrivate.h>

#include <fcntl.h>
#include <stdbool.h>
#include <pthread.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <elfcalls.h>

extern struct elf_calls *_elfcalls;

// Host libraries (Xlib, libwayland-client) run on the host C library, whose environment is
// separate from the Darwin one: a setenv() here does not reach it.
static void setHostEnvironment(const char *name, const char *value) {
    if (_elfcalls == NULL || _elfcalls->dlsym == NULL)
        return;
    int (*hostSetenv)(const char *, const char *, int) =
        (int (*)(const char *, const char *, int)) _elfcalls->dlsym(NULL, "setenv");
    if (hostSetenv != NULL)
        hostSetenv(name, value, 1);
}

static void setSessionEnvironment(const char *name, const char *value) {
    setenv(name, value, 1);
    setHostEnvironment(name, value);
}

// The display of the process' session, recorded by the session's owner: shellspawn writes
// /private/var/run/.darling-display-<session id> for a `darling shell` session, and launchd
// writes /private/var/run/.darling-display-launchd for the container's jobs. The records are
// NUL-separated NAME=value entries. A shell session's record exists even without a display, so
// it never falls back to launchd's display. A process that sets DISPLAY or WAYLAND_DISPLAY
// itself (including an empty DISPLAY=) keeps its own display choice.
static void applyDisplayRecord(const char *path) {
    char buffer[4096];
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return;
    ssize_t total = read(fd, buffer, sizeof(buffer) - 1);
    close(fd);
    if (total <= 0)
        return;
    buffer[total] = '\0';

    for (ssize_t offset = 0; offset < total;) {
        const char *entry = buffer + offset;
        size_t length = strnlen(entry, (size_t) (total - offset));
        if (length == 0) {
            offset++;
            continue;
        }
        const char *equals = strchr(entry, '=');
        if (equals != NULL) {
            size_t name_length = (size_t) (equals - entry);
            const char *value = equals + 1;
            bool display_variable = (name_length == 7 && strncmp(entry, "DISPLAY", 7) == 0) ||
                (name_length == 15 && strncmp(entry, "WAYLAND_DISPLAY", 15) == 0);
            bool extra_variable = (name_length == 10 && strncmp(entry, "XAUTHORITY", 10) == 0) ||
                (name_length == 15 && strncmp(entry, "XDG_RUNTIME_DIR", 15) == 0);
            if (display_variable) {
                char name[32];
                memcpy(name, entry, name_length);
                name[name_length] = '\0';
                setSessionEnvironment(name, value);
            } else if (extra_variable) {
                char name[32];
                memcpy(name, entry, name_length);
                name[name_length] = '\0';
                if (getenv(name) == NULL)
                    setSessionEnvironment(name, value);
            }
        }
        offset += (ssize_t) length + 1;
    }
}

void DarlingDisplaySessionResolve(void) {
    if (getenv("DISPLAY") != NULL || getenv("WAYLAND_DISPLAY") != NULL)
        return;

    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&lock);
    if (getenv("DISPLAY") != NULL || getenv("WAYLAND_DISPLAY") != NULL) {
        pthread_mutex_unlock(&lock);
        return;
    }

    char path[128];
    pid_t sid = getsid(0);
    if (sid > 0) {
        snprintf(path, sizeof(path), "/private/var/run/.darling-display-%d", (int) sid);
        if (access(path, F_OK) == 0) {
            applyDisplayRecord(path);
            pthread_mutex_unlock(&lock);
            return;
        }
    }

    applyDisplayRecord("/private/var/run/.darling-display-launchd");
    pthread_mutex_unlock(&lock);
}

// Whether the environment names a window server; the X11 and Wayland backends look at the same two
// variables. Asking does not connect to it.
static int inGUISession(void) {
    DarlingDisplaySessionResolve();
    const char *x11 = getenv("DISPLAY"), *wayland = getenv("WAYLAND_DISPLAY");
    return (x11 != NULL && x11[0] != '\0') || (wayland != NULL && wayland[0] != '\0');
}

static void setNumber(CFMutableDictionaryRef dictionary, CFStringRef key, long long value) {
    CFNumberRef number = CFNumberCreate(NULL, kCFNumberLongLongType, &value);
    CFDictionarySetValue(dictionary, key, number);
    CFRelease(number);
}

CFDictionaryRef CGSessionCopyCurrentDictionary(void) {
    if (!inGUISession())
        return NULL;

    CFMutableDictionaryRef session = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
            &kCFTypeDictionaryValueCallBacks);
    uid_t uid = getuid();
    setNumber(session, kCGSessionUserIDKey, uid);

    // Without a passwd entry the key is left out: there is no name to report.
    struct passwd entry, *found = NULL;
    char buffer[4096];
    if (getpwuid_r(uid, &entry, buffer, sizeof(buffer), &found) == 0 && found != NULL) {
        CFStringRef name = CFStringCreateWithCString(NULL, found->pw_name, kCFStringEncodingUTF8);
        if (name != NULL) {
            CFDictionarySetValue(session, kCGSessionUserNameKey, name);
            CFRelease(name);
        }
    }

    // A container has one console and one logged in user, whose session is the one on it.
    // kCGSessionConsoleSetKey is left out: the dictionary of a GUI session on macOS 26.7.3 does not
    // have it, nor does the one macOS 10.14.4 returns. Test: coregraphics-session-dictionary.c.
    CFDictionarySetValue(session, kCGSessionOnConsoleKey, kCFBooleanTrue);
    CFDictionarySetValue(session, kCGSessionLoginDoneKey, kCFBooleanTrue);
    return session;
}
