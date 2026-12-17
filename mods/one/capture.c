/* Offline capture core. No loader, shutter hook, flash writer or hardware idle guess. */
#include <stdint.h>
#include <stddef.h>
typedef uint32_t U;
typedef uint8_t B;
enum { ROW=1600, HEIGHT=720, EXTRA=8, SIZE=ROW*(HEIGHT+EXTRA),
       GUARD=65536, NEED=SIZE+2*GUARD, PARK=0xf8500000u };
typedef struct {
    B phase, depth, done, reserved;
    uint16_t width,height;
    U zero, dest, selector, tail;
} Request;
_Static_assert(sizeof(Request)==24 && offsetof(Request,dest)==12 &&
               offsetof(Request,selector)==16,"v008 layout");
enum { EMPTY, ARMED, HELD, VERIFIED, SAVED, FAILED, SUBMITTED };
typedef struct { Request req; volatile B *block; U state; } Shot;
static B marker(U i) { return (B)((i*73u)^(i>>8)^0xa5); }
/* Caller owns a dedicated DMA-visible contiguous allocation. Address is symbolic on host. */
int prepare(Shot *s, volatile B *block,U address,U bytes,U mode,U prior_dest){
    if (!s || s->state || !block || bytes<NEED || (address&31) ||
        address<0x1a0000 || address>0x800000-NEED || mode!=0x50004 || prior_dest!=PARK) return 0;
#ifdef V008_OFFLINE
    if ((U)block!=address)return 0;
#endif
    s->block=block;
    for(U i=0;i<NEED;i++) block[i]=marker(i);
    s->req=(Request){0,10,0,0,1280,HEIGHT,0,address+GUARD,0,0};
    s->state=ARMED;
    return 1;
}
/* Terminal on timeout. Never free or retry a quarantined allocation. */
int observe(Shot *s,U phase,U done,U dest,U idle,U restored,U coherent,U expired){
    if(s->state!=ARMED)return 0;
    if(expired){s->state=HELD;return 0;}
    if(phase || done!=1 || dest!=PARK || idle!=1 || restored!=1 || coherent!=1)return 0;
    volatile B *p=s->block;
    s->state=HELD;
    for(U i=0;i<GUARD;i++)
        if(p[i]!=marker(i)||p[GUARD+SIZE+i]!=marker(GUARD+SIZE+i))return 0;
    /* Reject unchanged 32-byte windows. Extra rows may be unused; preserve as evidence. */
    for(U i=GUARD;i<GUARD+HEIGHT*ROW;i+=32){
        U j=0;
        while(j<32 && p[i+j]==marker(i+j))j++;
        if(j==32)return 0;
    }
    s->state=VERIFIED;
    return 1;
}
typedef int (*Writer)(const volatile B*,U);
int export_frame(Shot *s,Writer write_chunk){
    if(s->state!=VERIFIED || !write_chunk)return 0;
    s->state=FAILED;
    for(U i=0;i<SIZE;i+=ROW)
        if(write_chunk(s->block+GUARD+i,ROW)!=ROW)return 0;
    s->state=SAVED;
    return 1;
}
#if defined(V008_OFFLINE) || defined(MOCK)
/* Deliberately unresolved platform gates. This object cannot be installed or linked alone. */
extern int exclusive_capture_ready(void);

extern int independent_idle(void);


#ifdef MOCK
#ifdef BRIDGE
#include "bridge.h"
#else
#include "mock.h"
#endif
#else
#define BYTE(a) (*(volatile B *)(a))
#define DEST(s) ((U)(s)->block+GUARD)
#define ISSUE(s) ((void (*)(Request*))0x69fc4)(&(s)->req)
#define DONE() ((U (*)(void))0x6a064)()
#define WORD(a) (*(volatile U *)(a))
#endif
#include "cache.h"
#include "route.h"
static int valid_descriptor(U d){
    return d==0x149338;
}
static int unused_record(void){
    U d=WORD(0x107260);
    if(!valid_descriptor(d))return 0;
    for(U i=0;i<24;i+=4)if(WORD(d+i))return 0;
    return WORD(0x107260)==d;
}
static int photo_quiet(void){
    return BYTE(0x11033a)==0 && WORD(0x149304)==0 && WORD(0x149308)==0 &&
           (WORD(0xd0800228)&0x30)==0x20;

}
int submit_v008(Shot *s){
    if(!s || s->state!=ARMED || WORD(0xde760)!=0xda8e5 ||
       DEST(s)!=s->req.dest || !exclusive_capture_ready() ||
       !photo_quiet() || !unused_record() || !normal_route() ||
       !dma_prepare(s->block,NEED))return 0;
    if(!photo_quiet() || !unused_record() || !normal_route())return 0;
    s->state=SUBMITTED; /* submitted, never submit twice */
    SET_MODE(0x50000);
    if(WORD(0x1492ec)!=0x50000){s->state=HELD;return 0;}
    ISSUE(s);
    return 1;
}
int advance_v008(Shot *s,U expired){
    if(!s || s->state!=SUBMITTED)return 0;
    if(expired){s->state=HELD;return 0;}
    U d=WORD(0x107260);
    if(!valid_descriptor(d) ||
       WORD(d)!=0x00010a00 || WORD(d+4)!=0x02d00500 || WORD(d+8) || WORD(d+20) ||
       WORD(d+12)!=s->req.dest || WORD(d+16)!=0x50000 ||
       BYTE(d) || DONE()!=1 ||
       WORD(0xd0800310)!=PARK || !independent_idle())return 0;
    s->state=HELD;
    if(!restore_and_check() || !sync_cpu(s->block,NEED))return 0;
    s->state=ARMED;
    return observe(s,0,1,WORD(0xd0800310),1,1,1,0);
}
#endif
