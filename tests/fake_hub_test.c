// SPDX-License-Identifier: LGPL-2.1-or-later
// Runs the real hub code against a simulated dock and breaks it at every possible step.
// The one thing that must always hold: nothing but the mode byte is ever written.
#define DOCKSPLIT_TEST
#include "../src/docksplit.c"
#include <stdlib.h>

static uint8_t regs[0x600], block[0x100]; // hub RAM from 0x90000200
static int step, fail_at, corrupt_at, writes;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAILED line %d: %s (fail_at=%d corrupt_at=%d)\n", __LINE__, #x, fail_at, corrupt_at); exit(1); } } while (0)

static uint32_t reg32(uint32_t r) { return regs[r] | (uint32_t)regs[r + 1] << 8 | (uint32_t)regs[r + 2] << 16 | (uint32_t)regs[r + 3] << 24; }

static bool aux_read(uint32_t reg, uint8_t *buf, uint32_t len) {
    CHECK(reg + len <= sizeof regs && len <= 16);
    if (++step == fail_at) return false;
    memcpy(buf, regs + reg, len);
    return true;
}
static bool aux_write(uint32_t reg, const uint8_t *buf, uint32_t len) {
    CHECK(reg >= RC_COMMAND && reg + len <= RC_DATA + 32);
    if (++step == fail_at) return false;
    memcpy(regs + reg, buf, len);
    // The hub stored something else. (Not simulated for the command register: a garbled command acts at once,
    // so no software can check it first.)
    if (step == corrupt_at && reg != RC_COMMAND) regs[reg] ^= 0x10;
    if (reg != RC_COMMAND) return true;
    const uint8_t c = regs[RC_COMMAND] & 0x7F;
    const uint32_t at = reg32(RC_OFFSET) - 0x90000200u, n = reg32(RC_LENGTH);
    regs[RC_COMMAND] = c;
    regs[RC_COMMAND + 1] = 0;
    if (c == CMD_READ_MEMORY) { CHECK(n == 16 && at + n <= sizeof block); memcpy(regs + RC_DATA, block + at, n); }
    if (c == CMD_WRITE_MEMORY) {
        CHECK(reg32(RC_OFFSET) == MODE_ADDR && n == 1);
        CHECK((regs[RC_DATA] & 0x0F) == MODE_SPLIT || (regs[RC_DATA] & 0x0F) == MODE_MIRROR);
        block[at] = regs[RC_DATA];
        writes++;
    }
    return true;
}
static void reset(uint8_t mode) {
    memset(regs, 0, sizeof regs); memset(block, 0xA5, sizeof block);
    regs[DPCD_SINK_COUNT] = 2; regs[RC_CAPS] = 0xB4;
    memcpy(regs + DPCD_BRANCH_ID, "\x90\xCC\x24SYNA\x62\x10", 9);
    memcpy(block + 0x40, SIGNATURE, 4); block[0x80] = mode;
    step = fail_at = corrupt_at = writes = 0;
}
static void only_mode_changed(void) {
    for (size_t i = 0; i < sizeof block; i++) if (i != 0x80 && (i < 0x40 || i > 0x43)) CHECK(block[i] == 0xA5);
    CHECK(memcmp(block + 0x40, SIGNATURE, 4) == 0);
}

int main(void) {
    freopen("/dev/null", "w", stdout);
    reset(0x03); CHECK(is_vmm6210()); CHECK(run("on") == 0 && block[0x80] == 0x02 && writes == 1); only_mode_changed();
    CHECK(run("on") == 0 && writes == 1);                                 // already on: no write
    CHECK(run("off") == 0 && block[0x80] == 0x03); only_mode_changed();
    reset(0x73); CHECK(run("on") == 0 && block[0x80] == 0x72);           // other bits are kept
    reset(0x03); CHECK(run("status") == 0 && run("sinks") == 0 && writes == 0);
    reset(0x03); CHECK(run("nonsense") == 64 && step == 0);
    reset(0x03); block[0x40] = 0; CHECK(run("on") == 1 && writes == 0);  // unknown layout
    reset(0x07); CHECK(run("on") == 1 && writes == 0);                   // unknown mode
    reset(0x03); regs[DPCD_BRANCH_ID + 8] = 0x11; CHECK(!is_vmm6210()); // different chip
    reset(0x03); regs[RC_CAPS] = 0; CHECK(run("on") == 1 && writes == 0);
    CHECK(!hub_command(0x20) && !hub_command(0x14) && !hub_command(0x30)); // flash commands can't be sent
    reset(0x03); CHECK(run("on") == 0);
    const int steps = step;
    for (int i = 1; i <= steps; i++) { reset(0x03); fail_at = i; run("on"); only_mode_changed(); }
    for (int i = 1; i <= steps; i++) { reset(0x03); corrupt_at = i; run("on"); only_mode_changed(); }
    fprintf(stderr, "ok: %d failure points tested, only the mode byte was ever written\n", 2 * steps);
}
