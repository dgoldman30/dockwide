// SPDX-License-Identifier: LGPL-2.1-or-later
// Read-only probe: display modes + DisplayPort (DPCD) registers of the attached dock.
#include <stdio.h>
#include <string.h>
#include <CoreGraphics/CoreGraphics.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/graphics/IOGraphicsLib.h>
#include <IOKit/i2c/IOI2CInterface.h>

static int dpcd(IOI2CConnectRef c, uint32_t addr, uint8_t *buf, int n) {
    IOI2CRequest r; memset(&r, 0, sizeof r);
    r.sendTransactionType = kIOI2CNoTransactionType;
    r.replyTransactionType = kIOI2CDisplayPortNativeTransactionType;
    r.replyAddress = addr; r.replyBuffer = (vm_address_t)buf; r.replyBytes = n;
    IOReturn k = IOI2CSendRequest(c, 0, &r);
    if (k || r.result) { printf("  read 0x%05x failed: call=0x%x result=0x%x\n", addr, k, r.result); return 0; }
    printf("  0x%05x:", addr); for (int i=0;i<n;i++) printf(" %02x", buf[i]); puts("");
    return 1;
}
int main(void) {
    CGDirectDisplayID ids[8]; uint32_t n=0; CGGetOnlineDisplayList(8, ids, &n);
    printf("Online displays: %u\n", n);
    for (uint32_t i=0;i<n;i++) {
        if (CGDisplayIsBuiltin(ids[i])) continue;
        const void *k[]={kCGDisplayShowDuplicateLowResolutionModes}, *v[]={kCFBooleanTrue};
        CFDictionaryRef o=CFDictionaryCreate(0,k,v,1,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
        CFArrayRef a=CGDisplayCopyAllDisplayModes(ids[i],o); int wide=0; size_t mw=0;
        for (CFIndex j=0;a&&j<CFArrayGetCount(a);j++){ CGDisplayModeRef m=(void*)CFArrayGetValueAtIndex(a,j);
            size_t w=CGDisplayModeGetPixelWidth(m),h=CGDisplayModeGetPixelHeight(m); if(w>mw)mw=w; if(w==3840&&h==1080)wide=1; }
        printf("External display %u: %ld modes, widest %zu, 3840x1080 offered: %s\n", ids[i], a?CFArrayGetCount(a):0, mw, wide?"YES":"no");
    }
    io_iterator_t it; IOServiceGetMatchingServices(0, IOServiceMatching("IOFramebuffer"), &it);
    io_service_t s;
    while ((s=IOIteratorNext(it))) {
        io_name_t loc=""; IORegistryEntryGetLocationInPlane(s,kIOServicePlane,loc);
        IOItemCount buses=0; IOFBGetI2CInterfaceCount(s,&buses);
        printf("Framebuffer @%s: %u bus(es)\n", loc, (unsigned)buses);
        if (strcmp(loc,"0")) for (IOOptionBits b=0;b<buses;b++) {
            io_service_t p; IOI2CConnectRef c;
            if (IOFBCopyI2CInterfaceForBus(s,b,&p)) continue;
            CFTypeRef t=IORegistryEntryCreateCFProperty(p,CFSTR(kIOI2CTransactionTypesKey),0,0);
            long long tv=0; if(t)CFNumberGetValue(t,kCFNumberLongLongType,&tv);
            printf(" bus %u transaction types 0x%llx\n",(unsigned)b,tv);
            if (!IOI2CInterfaceOpen(p,0,&c)) {
                uint8_t x[16];
                if (dpcd(c,0x0,x,16)) printf("   DP rev %x.%x, max rate 0x%02x, max lanes %d, branch device: %s\n",x[0]>>4,x[0]&15,x[1],x[2]&31,(x[5]&1)?"yes":"no");
                if (dpcd(c,0x21,x,1)) printf("   MST capable: %s\n",(x[0]&1)?"YES":"no");
                if (dpcd(c,0x100,x,2)) printf("   link in use: rate 0x%02x, lanes %d\n",x[0],x[1]&31);
                if (dpcd(c,0x111,x,1)) printf("   MST turned on by Mac: %s\n",(x[0]&1)?"YES":"no");
                if (dpcd(c,0x200,x,1)) printf("   sink count: %d\n",x[0]&63);
                if (dpcd(c,0x500,x,12)) printf("   branch chip id: %.6s\n",(char*)x+3);
                IOI2CInterfaceClose(c,0);
            }
            IOObjectRelease(p);
        }
        IOObjectRelease(s);
    }
}
