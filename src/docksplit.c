// SPDX-License-Identifier: LGPL-2.1-or-later
// Switches the Synaptics VMM6210 hub in a Razer USB 4 Dock between mirror and split. usage: docksplit status|sinks|on|off|combined
// Writes exactly ONE byte of volatile hub RAM (0x90000280, low nibble 3=mirror 2=split).
// Never touches flash/firmware. Unplugging the dock resets it.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <CoreGraphics/CoreGraphics.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/graphics/IOGraphicsLib.h>
#include <IOKit/i2c/IOI2CInterface.h>
static IOI2CConnectRef C;
static int xfer(uint32_t a, uint8_t *b, int n, int wr) {
    IOI2CRequest r; memset(&r,0,sizeof r);
    r.sendTransactionType=kIOI2CNoTransactionType; r.replyTransactionType=kIOI2CNoTransactionType;
    if (wr) { r.sendTransactionType=kIOI2CDisplayPortNativeTransactionType; r.sendAddress=a; r.sendBuffer=(vm_address_t)b; r.sendBytes=n; }
    else { r.replyTransactionType=kIOI2CDisplayPortNativeTransactionType; r.replyAddress=a; r.replyBuffer=(vm_address_t)b; r.replyBytes=n; }
    IOReturn k=IOI2CSendRequest(C,0,&r); return k?k:r.result;
}
static int cmd(uint8_t c) {
    if (c!=1&&c!=2&&c!=0x31&&c!=0x21) return -100;
    c|=0x80; if (xfer(0x4B2,&c,1,1)) return -1;
    for (int i=0;i<1000;i++){ uint8_t s[2]; if(xfer(0x4B2,s,2,0))return -1; if(!(s[0]&0x80))return s[1]; usleep(1000);} return -2;
}
static void le(uint32_t a, uint32_t v){ uint8_t b[4]={v,v>>8,v>>16,v>>24}; xfer(a,b,4,1); }
static int rd(uint32_t a, uint8_t *o, int n){ for(int i=0;i<n;i+=16){ le(0x4BC,a+i); le(0x4B8,16); int r=cmd(0x31); if(r)return r; if(xfer(0x4C0,o+i,16,0))return -1;} return 0; }
static void dump(uint32_t a,int n){ uint8_t b[1024]; int r=rd(a,b,n); if(r){printf("%06x: read error %d\n",a,r);return;}
    for(int i=0;i<n;i+=16){ int z=1; for(int j=0;j<16;j++) if(b[i+j])z=0; if(z)continue; printf("%06x:",a+i); for(int j=0;j<16;j++)printf(" %02x",b[i+j]); puts(""); } }
#define SIG 0x90000240u
#define MODE 0x90000280u
static int open_rc(void){ cmd(2); uint8_t k[5]={'P','R','I','U','S'}; xfer(0x4C0,k,5,1); le(0x4BC,0); le(0x4B8,5); return cmd(1); }
static void close_rc(void){ le(0x4B8,0); cmd(2); }
static int hub_getmode(void){ uint8_t a[16],b[16]; if(rd(SIG,a,16)||memcmp(a,"\x30\x00\x87\x83",4)||rd(MODE,b,16))return -1; return b[0]; }
static int hub_setmode(uint8_t v){ if((v&15)!=0&&(v&15)!=2&&(v&15)!=3)return -100; xfer(0x4C0,&v,1,1); le(0x4BC,MODE); le(0x4B8,1); return cmd(0x21); }
static int ext(size_t *widest){ CGDirectDisplayID d[8]; uint32_t n=0; int e=0; *widest=0; CGGetOnlineDisplayList(8,d,&n);
    for(uint32_t i=0;i<n;i++){ if(CGDisplayIsBuiltin(d[i]))continue; e++; CFArrayRef a=CGDisplayCopyAllDisplayModes(d[i],0);
        for(CFIndex j=0;a&&j<CFArrayGetCount(a);j++){size_t w=CGDisplayModeGetPixelWidth((CGDisplayModeRef)CFArrayGetValueAtIndex(a,j)); if(w>*widest)*widest=w;} if(a)CFRelease(a);} return e; }
int main(int argc,char**argv){
    const char *act=argc>1?argv[1]:"status";
    io_iterator_t it; IOServiceGetMatchingServices(0,IOServiceMatching("IOFramebuffer"),&it); io_service_t s,p; int ok=0;
    while(!ok&&(s=IOIteratorNext(it))){ io_name_t l=""; IORegistryEntryGetLocationInPlane(s,kIOServicePlane,l); if(!strcmp(l,"0"))continue;
        if(IOFBCopyI2CInterfaceForBus(s,0,&p)||IOI2CInterfaceOpen(p,0,&C))continue; uint8_t o[3]; if(!xfer(0x500,o,3,0)&&o[0]==0x90&&o[1]==0xcc&&o[2]==0x24)ok=1; }
    if(!ok){puts("Synaptics hub not found");return 1;}
    uint8_t id[16]; if(xfer(0x500,id,16,0)||id[7]!=0x62||id[8]!=0x10){puts("Not a VMM6210, stopping");return 1;}
    if(!strcmp(act,"sinks")){uint8_t k=0; if(xfer(0x200,&k,1,0))return 1; printf("%d\n",k&63); return 0;}
    if(open_rc()){puts("vendor channel refused");close_rc();return 1;}
    int m=hub_getmode(); size_t w; int e=ext(&w); printf("mode byte %02x | external displays %d, widest mode %zu\n",m,e,w);
    if(m<0||((m&15)!=3&&(m&15)!=2&&(m&15)!=0)){puts("Settings do not match what is expected, stopping");close_rc();return 1;}
    int want=!strcmp(act,"on")?2:!strcmp(act,"off")?3:!strcmp(act,"combined")?0:-1;
    if(want>=0&&(m&15)!=want){ int r=hub_setmode((m&0xf0)|want); printf("write result %d, reads back %02x\n",r,hub_getmode()); 
        int gone=0; for(int i=0;i<(argc>2?atoi(argv[2]):15);i++){ CFRunLoopRunInMode(kCFRunLoopDefaultMode,1,0); e=ext(&w); gone=e?0:gone+1; if(gone>=8){puts("monitor lost, undoing");hub_setmode(m);break;} }
        printf("after wait: mode byte %02x | external displays %d, widest mode %zu\n",hub_getmode(),e,w); }
    uint8_t c; xfer(0x200,&c,1,0); printf("monitors seen by dock: %d\n",c&63);
    close_rc();
}
