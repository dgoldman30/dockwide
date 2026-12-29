// SPDX-License-Identifier: LGPL-2.1-or-later
//
// Switches the Synaptics VMM6210 hub in a Razer USB 4 Dock between mirror and split.
// usage: docksplit status | sinks | on | off
//
// Safety rules this file keeps:
//   - Only four hub commands can be sent: open, close, read memory, write memory.
//   - Memory is written in exactly one place: one byte at MODE_ADDR, to mirror or split.
//   - The chip id and settings signature must match before that write.
//   - The hub must echo back the address, length and value before the write is triggered.
//   - Only one copy talks to the hub at a time.
// There is no flash or firmware command here. Unplugging the dock resets the byte.
#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <unistd.h>

enum { // DisplayPort (DPCD) registers
    DPCD_SINK_COUNT = 0x200,
    DPCD_BRANCH_ID = 0x500,
    RC_CAPS = 0x4B0,
    RC_COMMAND = 0x4B2,
    RC_LENGTH = 0x4B8,
    RC_OFFSET = 0x4BC,
    RC_DATA = 0x4C0,
};
enum { CMD_OPEN = 0x01, CMD_CLOSE = 0x02, CMD_WRITE_MEMORY = 0x21, CMD_READ_MEMORY = 0x31, CMD_BUSY = 0x80 };
enum { MODE_SPLIT = 2, MODE_MIRROR = 3 };

static const uint32_t SIGNATURE_ADDR = 0x90000240;
static const uint32_t MODE_ADDR = 0x90000280;
static const uint8_t SIGNATURE[4] = {0x30, 0x00, 0x87, 0x83};

// Transport: read or write DPCD registers. Returns true only if the whole transfer worked.
static bool aux_read(uint32_t reg, uint8_t *buf, uint32_t len);
static bool aux_write(uint32_t reg, const uint8_t *buf, uint32_t len);

static bool hub_command(uint8_t command) {
    if (command != CMD_OPEN && command != CMD_CLOSE && command != CMD_READ_MEMORY && command != CMD_WRITE_MEMORY) return false;
    const uint8_t start = (uint8_t)(command | CMD_BUSY);
    if (!aux_write(RC_COMMAND, &start, 1)) return false;
    for (int i = 0; i < 1000; i++) {
        uint8_t reply[2]; // command, result
        if (!aux_read(RC_COMMAND, reply, sizeof reply)) return false;
        if (!(reply[0] & CMD_BUSY)) return reply[1] == 0;
        usleep(1000);
    }
    return false;
}

// Write a register and make sure the hub really holds the value.
static bool set_checked(uint32_t reg, const uint8_t *value, uint32_t len) {
    uint8_t echo[8];
    return len <= sizeof echo && aux_write(reg, value, len) && aux_read(reg, echo, len) && memcmp(echo, value, len) == 0;
}

static bool set_u32(uint32_t reg, uint32_t v) {
    const uint8_t bytes[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
    return set_checked(reg, bytes, sizeof bytes);
}

static bool hub_open(void) {
    uint8_t caps = 0;
    if (!aux_read(RC_CAPS, &caps, 1) || !(caps & 0x04)) return false;
    hub_command(CMD_CLOSE); // clear a session left behind by a crash; may fail harmlessly
    return aux_write(RC_DATA, (const uint8_t *)"PRIUS", 5) && set_u32(RC_OFFSET, 0) && set_u32(RC_LENGTH, 5) && hub_command(CMD_OPEN);
}

static bool hub_close(void) { return set_u32(RC_LENGTH, 0) && hub_command(CMD_CLOSE); }

static bool hub_read16(uint32_t addr, uint8_t out[16]) {
    return set_u32(RC_OFFSET, addr) && set_u32(RC_LENGTH, 16) && hub_command(CMD_READ_MEMORY) && aux_read(RC_DATA, out, 16);
}

// The current mode byte, or -1 if this isn't the settings layout we know.
static int read_mode(void) {
    uint8_t block[16];
    if (!hub_read16(SIGNATURE_ADDR, block) || memcmp(block, SIGNATURE, sizeof SIGNATURE) != 0) return -1;
    if (!hub_read16(MODE_ADDR, block)) return -1;
    const int mode = block[0] & 0x0F;
    return mode == MODE_SPLIT || mode == MODE_MIRROR ? block[0] : -1;
}

static bool write_mode(int current, int mode) {
    if (current < 0 || (mode != MODE_SPLIT && mode != MODE_MIRROR)) return false;
    const uint8_t value = (uint8_t)((current & 0xF0) | mode);
    return set_checked(RC_DATA, &value, 1) && set_u32(RC_OFFSET, MODE_ADDR) && set_u32(RC_LENGTH, 1) && hub_command(CMD_WRITE_MEMORY) &&
           read_mode() == value;
}

static bool is_vmm6210(void) {
    uint8_t id[9]; // OUI (3), device id (6, of which the last two are the chip number)
    return aux_read(DPCD_BRANCH_ID, id, sizeof id) && id[0] == 0x90 && id[1] == 0xCC && id[2] == 0x24 && id[7] == 0x62 && id[8] == 0x10;
}

static int run(const char *action) {
    const bool sinks = !strcmp(action, "sinks"), on = !strcmp(action, "on"), off = !strcmp(action, "off");
    if (!sinks && !on && !off && strcmp(action, "status") != 0) return puts("usage: docksplit status | sinks | on | off"), 64;

    uint8_t count = 0;
    if (!aux_read(DPCD_SINK_COUNT, &count, 1)) return puts("could not read the dock"), 1;
    count &= 0x3F;
    if (sinks) return printf("%d\n", count), 0;

    if (!hub_open()) return hub_close(), puts("the dock refused the control channel"), 1;
    int mode = read_mode();
    bool ok = mode >= 0;
    if (!ok) puts("unknown dock settings, leaving them alone");
    const int wanted = on ? MODE_SPLIT : MODE_MIRROR;
    if (ok && (on || off) && (mode & 0x0F) != wanted) {
        ok = write_mode(mode, wanted);
        if (!ok) puts("the dock did not accept the change");
        mode = read_mode();
    }
    hub_close();
    if (mode >= 0) printf("dock mode: %s\nmonitors on dock: %d\n", (mode & 0x0F) == MODE_SPLIT ? "split" : "mirror", count);
    return ok ? 0 : 1;
}

#ifndef DOCKSPLIT_TEST
#include <IOKit/IOKitLib.h>

#if defined(__arm64__)
#include <dlfcn.h>
// Apple silicon: private IOKit calls, as used by github.com/chdominguez/DockDesk (LGPL-2.1-or-later).
static CFTypeRef bus;
static CFTypeRef (*dp_create)(CFAllocatorRef, io_service_t);
static IOReturn (*dp_read)(CFTypeRef, uint32_t, void *, uint32_t);
static IOReturn (*dp_write)(CFTypeRef, uint32_t, const void *, uint32_t);

static bool aux_read(uint32_t reg, uint8_t *buf, uint32_t len) { return dp_read(bus, reg, buf, len) == kIOReturnSuccess; }
static bool aux_write(uint32_t reg, const uint8_t *buf, uint32_t len) { return dp_write(bus, reg, buf, len) == kIOReturnSuccess; }

static bool connect_to_dock(void) {
    *(void **)&dp_create = dlsym(RTLD_DEFAULT, "IODPDeviceCreateWithService");
    *(void **)&dp_read = dlsym(RTLD_DEFAULT, "IODPDeviceReadDPCD");
    *(void **)&dp_write = dlsym(RTLD_DEFAULT, "IODPDeviceWriteDPCD");
    if (!dp_create || !dp_read || !dp_write) return puts("this macOS version doesn't have the calls needed"), false;
    io_iterator_t devices;
    if (IOServiceGetMatchingServices(kIOMasterPortDefault, IOServiceMatching("DCPDPDeviceProxy"), &devices) != KERN_SUCCESS) return false;
    bool found = false;
    for (io_service_t device; !found && (device = IOIteratorNext(devices)); IOObjectRelease(device)) {
        CFTypeRef where = IORegistryEntryCreateCFProperty(device, CFSTR("Location"), kCFAllocatorDefault, 0);
        const bool external = where && CFEqual(where, CFSTR("External"));
        if (where) CFRelease(where);
        if (!external || !(bus = dp_create(kCFAllocatorDefault, device))) continue;
        found = is_vmm6210();
        if (!found) CFRelease(bus);
    }
    IOObjectRelease(devices);
    return found;
}
static void disconnect(void) { CFRelease(bus); }

#else // Intel
#include <IOKit/graphics/IOGraphicsLib.h>
#include <IOKit/i2c/IOI2CInterface.h>

static IOI2CConnectRef bus;

static bool send_request(IOI2CRequest *r) { return IOI2CSendRequest(bus, 0, r) == kIOReturnSuccess && r->result == kIOReturnSuccess; }

static bool aux_read(uint32_t reg, uint8_t *buf, uint32_t len) {
    IOI2CRequest r = {0};
    r.sendTransactionType = kIOI2CNoTransactionType;
    r.replyTransactionType = kIOI2CDisplayPortNativeTransactionType;
    r.replyAddress = reg;
    r.replyBuffer = (vm_address_t)buf;
    r.replyBytes = len;
    return send_request(&r) && r.replyBytes == len;
}

static bool aux_write(uint32_t reg, const uint8_t *buf, uint32_t len) {
    IOI2CRequest r = {0};
    r.replyTransactionType = kIOI2CNoTransactionType;
    r.sendTransactionType = kIOI2CDisplayPortNativeTransactionType;
    r.sendAddress = reg;
    r.sendBuffer = (vm_address_t)buf;
    r.sendBytes = len;
    return send_request(&r);
}

// Find the external video port that has our hub on it. Other displays are only asked for their id.
static bool connect_to_dock(void) {
    io_iterator_t ports;
    if (IOServiceGetMatchingServices(kIOMasterPortDefault, IOServiceMatching("IOFramebuffer"), &ports) != KERN_SUCCESS) return false;
    bool found = false;
    for (io_service_t port; !found && (port = IOIteratorNext(ports)); IOObjectRelease(port)) {
        io_name_t location = "";
        io_service_t interface;
        IORegistryEntryGetLocationInPlane(port, kIOServicePlane, location);
        if (!strcmp(location, "0") || IOFBCopyI2CInterfaceForBus(port, 0, &interface) != KERN_SUCCESS) continue; // 0 = built-in screen
        if (IOI2CInterfaceOpen(interface, 0, &bus) == KERN_SUCCESS) {
            found = is_vmm6210();
            if (!found) IOI2CInterfaceClose(bus, 0);
        }
        IOObjectRelease(interface);
    }
    IOObjectRelease(ports);
    return found;
}
static void disconnect(void) { IOI2CInterfaceClose(bus, 0); }
#endif

// One process at a time. The lock lives in this user's private temp folder.
static bool take_lock(void) {
    char path[PATH_MAX];
    const size_t n = confstr(_CS_DARWIN_USER_TEMP_DIR, path, sizeof path);
    if (n == 0 || n > sizeof path || strlcat(path, "dockwide.lock", sizeof path) >= sizeof path) return false;
    const int fd = open(path, O_CREAT | O_RDWR | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0) return false;
    for (int i = 0; i < 100; i++) { // up to 10 s; released when this process exits
        if (flock(fd, LOCK_EX | LOCK_NB) == 0) return true;
        usleep(100000);
    }
    return false;
}

int main(int argc, char **argv) {
    if (!take_lock()) return puts("another copy is using the dock"), 1;
    if (!connect_to_dock()) return puts("no supported dock found"), 1;
    const int result = run(argc > 1 ? argv[1] : "status");
    disconnect();
    return result;
}
#endif
