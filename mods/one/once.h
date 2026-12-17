/* Single attempt, no reuse. Two matching readbacks are evidence of stability,
   never a claim of hardware idle. The caller never frees this allocation. */
static U digest(const volatile B *p,U n){
    U h=2166136261u;
    while(n--)h=(h^*p++)*16777619u;
    return h;
}
static int calibration_ok(void){
    U ctx=WORD(0x1492e8);
    return ctx>=0x1a0000 && ctx<=0x800000-0x1784 && !(ctx&3)
        && WORD(ctx+0xebc)==0xf71e0 && WORD(0x10725c)==1;
}
static int ready_once(void){
    return calibration_ok() && photo_quiet() && unused_record() && normal_route()
        && REG(0x308)==PARK && REG(0x324)==0 &&
        REG(0xd8)==1 && REG(0xdc)==160 && REG(0xe0)==960 &&
        !REG(0xe4) && REG(0xe8)==720;
}
static int wait_frames(U count,U limit){
    U first=WORD(0x1492f0);
    while(limit--){
        PAUSE_ONE();
        U delta=WORD(0x1492f0)-first;
        if(delta>=count && delta<1000)return 1;
    }
    return 0;
}
static int finished_once(Shot *s){
    U d=WORD(0x107260);
    return valid_descriptor(d) && WORD(d)==0x10a00 && WORD(d+4)==0x2d00500 &&
        !WORD(d+8) && WORD(d+12)==s->req.dest && WORD(d+16)==0x50000 &&
        !WORD(d+20) && DONE()==1 && REG(0x310)==PARK;
}
static int once(Shot *s,U *checksum){
    if(!s || !checksum || s->state!=ARMED || !s->block ||
        DEST(s)!=s->req.dest || WORD(0xde760)!=0xda8e5 || !ready_once())return 1;
    if(!wait_frames(2,60) || !ready_once())return 2;
    if(!dma_prepare(s->block,NEED))return 3;
    if(!ready_once())return 4;
    U clamp=REG(0x208),threshold=REG(0x230);
    if((clamp & 0x1fff)!=0x1320 || (threshold & 0x9ff)!=0x8a0)return 14;
    s->state=HELD;
    SET_MODE(0x50000);
    if(WORD(0x1492ec)!=0x50000)return 5;
    ISSUE(s);
    U tries=200;
    while(tries-- && !finished_once(s)) PAUSE_ONE();
    if(!finished_once(s))return 6;
    if(!photo_quiet() || !restore_and_check())return 7;
    if(!wait_frames(2,60)||!finished_once(s)||!normal_route() ||
       REG(0x208)!=clamp || REG(0x230)!=threshold || REG(0x308)!=PARK ||
       REG(0x324)!=0 || !calibration_ok())return 8;
    if(!sync_cpu(s->block,NEED))return 9;
    U hash=digest(s->block,NEED);
    if(!wait_frames(2,60)||!finished_once(s)||!normal_route()||!photo_quiet())return 10;
    if(!sync_cpu(s->block,NEED)||digest(s->block,NEED)!=hash)return 11;
    for(U i=0;i<GUARD;i++)
        if(s->block[i]!=marker(i)||s->block[GUARD+SIZE+i]!=marker(GUARD+SIZE+i))return 12;
    for(U i=GUARD;i<GUARD+HEIGHT*ROW;i+=32){
        U j=0;
        while(j<32 && s->block[i+j]==marker(i+j))j++;
        if(j==32)return 13;
    }
    *checksum=digest(s->block+GUARD,SIZE);
    return 0;
}
