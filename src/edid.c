// SPDX-License-Identifier: LGPL-2.1-or-later
//
// Apple silicon only: lends macOS a monitor profile (EDID) that includes the 3840x1080 mode.
// usage: edid read FILE | apply FILE | reset
//
// macOS drops the override by itself when the display is unplugged. Nothing is written to the monitor.
// The private IOAVService calls follow github.com/debakarr/edid-override (MIT).
#include <IOKit/IOKitLib.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef CFTypeRef AVService;
static AVService (*av_create)(CFAllocatorRef, io_service_t);
static IOReturn (*av_copy_edid)(AVService, CFDataRef *);
static IOReturn (*av_set_edid)(AVService, uint32_t *mode, CFDataRef);

static bool load_calls(void) {
    *(void **)&av_create = dlsym(RTLD_DEFAULT, "IOAVServiceCreateWithService");
    *(void **)&av_copy_edid = dlsym(RTLD_DEFAULT, "IOAVServiceCopyEDID");
    *(void **)&av_set_edid = dlsym(RTLD_DEFAULT, "IOAVServiceSetVirtualEDIDMode");
    return av_create && av_copy_edid && av_set_edid;
}

static bool valid(const uint8_t *e, size_t n) {
    static const uint8_t header[8] = {0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0};
    if (n < 128 || n > 512 || n % 128 != 0 || memcmp(e, header, sizeof header) != 0) return false;
    for (size_t block = 0; block < n; block += 128) {
        uint8_t sum = 0;
        for (size_t i = 0; i < 128; i++) sum = (uint8_t)(sum + e[block + i]);
        if (sum != 0) return false;
    }
    return true;
}

// The one external display. Refuses to guess if there are several.
static AVService external_display(CFDataRef *edid) {
    io_iterator_t it;
    if (IOServiceGetMatchingServices(kIOMasterPortDefault, IOServiceMatching("DCPAVServiceProxy"), &it) != KERN_SUCCESS) return NULL;
    AVService found = NULL;
    int count = 0;
    for (io_service_t s; (s = IOIteratorNext(it)); IOObjectRelease(s)) {
        CFTypeRef where = IORegistryEntryCreateCFProperty(s, CFSTR("Location"), kCFAllocatorDefault, 0);
        const bool external = where && CFEqual(where, CFSTR("External"));
        if (where) CFRelease(where);
        if (!external) continue;
        AVService av = av_create(kCFAllocatorDefault, s);
        CFDataRef data = NULL;
        if (av && av_copy_edid(av, &data) == kIOReturnSuccess && data && valid(CFDataGetBytePtr(data), (size_t)CFDataGetLength(data)) && ++count == 1) {
            found = av;
            *edid = data;
            continue;
        }
        if (data) CFRelease(data);
        if (av) CFRelease(av);
    }
    IOObjectRelease(it);
    if (count > 1) fprintf(stderr, "more than one external display, stopping\n");
    return count == 1 ? found : NULL;
}

int main(int argc, char **argv) {
    const bool read_it = argc == 3 && !strcmp(argv[1], "read"), apply = argc == 3 && !strcmp(argv[1], "apply");
    if (!read_it && !apply && !(argc == 2 && !strcmp(argv[1], "reset"))) return puts("usage: edid read FILE | apply FILE | reset"), 64;
    if (!load_calls()) return puts("this macOS version doesn't have the calls needed"), 1;
    CFDataRef current = NULL;
    AVService display = external_display(&current);
    if (!display) return puts("no external display found"), 1;

    if (read_it) {
        const int fd = open(argv[2], O_CREAT | O_WRONLY | O_TRUNC | O_NOFOLLOW, 0600);
        const CFIndex n = CFDataGetLength(current);
        const bool ok = fd >= 0 && fchmod(fd, 0600) == 0 && write(fd, CFDataGetBytePtr(current), (size_t)n) == n;
        if (fd >= 0) close(fd);
        return ok ? 0 : (puts("could not save the monitor data"), 1);
    }
    if (!apply) { // reset
        const IOReturn r = av_set_edid(display, NULL, NULL);
        return r == kIOReturnSuccess ? 0 : (printf("macOS refused the reset (0x%x)\n", (unsigned)r), 1);
    }

    uint8_t bytes[513];
    FILE *f = fopen(argv[2], "rb");
    const size_t n = f ? fread(bytes, 1, sizeof bytes, f) : 0;
    if (f) fclose(f);
    if (!valid(bytes, n)) return puts("the profile is missing or damaged"), 1;
    // Bytes 8-11 name the maker and model. Never give one monitor another monitor's profile.
    if (memcmp(bytes + 8, CFDataGetBytePtr(current) + 8, 4) != 0) return puts("the profile is for a different monitor"), 1;
    CFDataRef data = CFDataCreate(kCFAllocatorDefault, bytes, (CFIndex)n);
    uint32_t mode = 1;
    const IOReturn r = av_set_edid(display, &mode, data);
    return r == kIOReturnSuccess ? 0 : (printf("macOS refused the profile (0x%x)\n", (unsigned)r), 1);
}
