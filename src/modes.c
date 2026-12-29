// SPDX-License-Identifier: LGPL-2.1-or-later
// Lists ALL display modes, including ones macOS hides, and can hold one for N seconds (then restores).
#include <CoreGraphics/CoreGraphics.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
typedef struct { uint32_t num, flags, w, h, depth; uint8_t pad[170]; uint16_t hz; uint8_t pad2[16]; float density; } Mode; // 0xD4 bytes
extern CGError CGSGetNumberOfDisplayModes(CGDirectDisplayID,int*);
extern CGError CGSGetDisplayModeDescriptionOfLength(CGDirectDisplayID,int,Mode*,int);
extern CGError CGSGetCurrentDisplayMode(CGDirectDisplayID,int*);
extern CGError CGSConfigureDisplayMode(CGDisplayConfigRef,CGDirectDisplayID,int);
int main(int c,char**v){ const char*act=c>1?v[1]:""; int wide=!strcmp(act,"wide"),norm=!strcmp(act,"normal"),quiet=wide||norm; int hold=atoi(act),ok=0; CGDirectDisplayID d[8]; uint32_t n; CGGetOnlineDisplayList(8,d,&n); _Static_assert(sizeof(Mode)==0xD4,"size");
 for(uint32_t i=0;i<n;i++){ if(CGDisplayIsBuiltin(d[i]))continue; if(!strcmp(act,"width")){printf("%zu\n",CGDisplayPixelsWide(d[i]));return 0;} int k=0,cur=0,best=-1; CGSGetNumberOfDisplayModes(d[i],&k); CGSGetCurrentDisplayMode(d[i],&cur);
  if(!quiet)printf("display %u: %d modes incl. hidden, current #%d\n",d[i],k,cur); uint32_t mw=0;
  for(int j=0;j<k;j++){ Mode m; memset(&m,0,sizeof m); if(CGSGetDisplayModeDescriptionOfLength(d[i],j,&m,sizeof m))continue; uint32_t pw=m.w*m.density; if(pw>mw)mw=pw;
   if(!quiet&&(j==cur||pw>2560||m.w>1920))printf("  #%u %ux%u x%.0f %uHz flags %x\n",m.num,m.w,m.h,m.density,m.hz,m.flags); if(norm?(best<0&&m.w==1920&&m.h==1080&&m.density==1&&m.hz==60):(m.w==3840&&m.h==1080&&m.density==1))best=m.num; }
  if(!quiet)printf("  widest %u px, native 3840x1080 mode: %d\n",mw,best);
  if(quiet&&best>=0){ CGDisplayConfigRef cf; CGBeginDisplayConfiguration(&cf); CGSConfigureDisplayMode(cf,d[i],best); CGError e=CGCompleteDisplayConfiguration(cf,kCGConfigureForSession);
   printf("display is now %zux%zu (result %d)\n",CGDisplayPixelsWide(d[i]),CGDisplayPixelsHigh(d[i]),e); return e?1:0; }
  if(hold&&best>=0){ CGDisplayConfigRef cf; CGBeginDisplayConfiguration(&cf); CGSConfigureDisplayMode(cf,d[i],best); CGError e=CGCompleteDisplayConfiguration(cf,kCGConfigureForAppOnly);
   printf("switch %d, now %zux%zu\n",e,CGDisplayPixelsWide(d[i]),CGDisplayPixelsHigh(d[i])); fflush(stdout); if(e)return 1; sleep(hold); return 0; } }
 return hold||quiet?2:0; }
