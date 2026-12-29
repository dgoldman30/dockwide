// SPDX-License-Identifier: LGPL-2.1-or-later
//
// Changes the resolution of one specific external monitor.
// usage: modes VENDOR PRODUCT width | wide | normal      (ids in hex, as saved by setup.sh)
//
// macOS leaves the 3840x1080 mode out of its public mode list, so this uses the private "CGS" list.
// Changes last until logout and never touch any other display.
#include <ApplicationServices/ApplicationServices.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint32_t number, flags, width, height, depth;
    uint8_t unknown1[170];
    uint16_t hertz;
    uint8_t unknown2[16];
    float density;
} Mode;
_Static_assert(sizeof(Mode) == 0xD4, "size of the private mode description");

extern CGError CGSGetNumberOfDisplayModes(CGDirectDisplayID, int *);
extern CGError CGSGetDisplayModeDescriptionOfLength(CGDirectDisplayID, int index, Mode *, int length);
extern CGError CGSConfigureDisplayMode(CGDisplayConfigRef, CGDirectDisplayID, int number);

static CGDirectDisplayID find_monitor(uint32_t vendor, uint32_t product) {
    CGDirectDisplayID ids[16];
    uint32_t count = 0;
    if (CGGetOnlineDisplayList(16, ids, &count) != kCGErrorSuccess) return kCGNullDirectDisplay;
    for (uint32_t i = 0; i < count; i++)
        if (!CGDisplayIsBuiltin(ids[i]) && CGDisplayVendorNumber(ids[i]) == vendor && CGDisplayModelNumber(ids[i]) == product) return ids[i];
    return kCGNullDirectDisplay;
}

static int find_mode(CGDirectDisplayID display, uint32_t width) {
    int count = 0;
    if (CGSGetNumberOfDisplayModes(display, &count) != kCGErrorSuccess) return -1;
    for (int i = 0; i < count; i++) {
        Mode m = {0};
        if (CGSGetDisplayModeDescriptionOfLength(display, i, &m, (int)sizeof m) != kCGErrorSuccess) continue;
        if (m.width == width && m.height == 1080 && m.hertz == 60 && m.density > 0.9f && m.density < 1.1f) return (int)m.number;
    }
    return -1;
}

static bool parse_id(const char *text, uint32_t *id) {
    char *end;
    const unsigned long v = strtoul(text, &end, 16);
    *id = (uint32_t)v;
    return *text && !*end && v > 0 && v <= 0xFFFF;
}

int main(int argc, char **argv) {
    uint32_t vendor, product;
    if (argc != 4 || !parse_id(argv[1], &vendor) || !parse_id(argv[2], &product)) return puts("usage: modes VENDOR PRODUCT width | wide | normal"), 64;
    const bool wide = !strcmp(argv[3], "wide"), normal = !strcmp(argv[3], "normal");
    const CGDirectDisplayID display = find_monitor(vendor, product);
    if (display == kCGNullDirectDisplay) return puts("the monitor isn't connected"), 1;
    if (!strcmp(argv[3], "width")) return printf("%zu\n", CGDisplayPixelsWide(display)), 0;
    if (!wide && !normal) return puts("unknown action"), 64;
    if (normal && CGDisplayPixelsWide(display) != 3840) return 0; // not in the wide mode: nothing to undo

    const int mode = find_mode(display, wide ? 3840 : 1920);
    if (mode < 0) return puts("that mode isn't offered"), 2;
    CGDisplayConfigRef config;
    if (CGBeginDisplayConfiguration(&config) != kCGErrorSuccess) return puts("could not change the display"), 1;
    if (CGSConfigureDisplayMode(config, display, mode) != kCGErrorSuccess) {
        CGCancelDisplayConfiguration(config);
        return puts("could not change the display"), 1;
    }
    if (CGCompleteDisplayConfiguration(config, kCGConfigureForSession) != kCGErrorSuccess) return puts("could not change the display"), 1;
    printf("display is now %zux%zu\n", CGDisplayPixelsWide(display), CGDisplayPixelsHigh(display));
    return 0;
}
