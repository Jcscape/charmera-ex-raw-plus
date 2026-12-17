/* Offline only. No direct hardware writes outside the native routines. */
#ifndef MOCK
#define SET_MODE(x) ((void (*)(U))0x69fac)(x)
#define CALL1(a,x) ((void (*)(U))(a))(x)
#define CALL2(a,x,y) ((void (*)(U,U))(a))(x,y)
#define CLEAR_GEOMETRY() ((void (*)(U,U,U,U))0x97a48)(0,0,0,0)
#endif
#define REG(k) WORD(0xd0800000u+(k))
static int normal_route(void){
    return WORD(0x1492ec)==0x50004 && REG(0x018)==0x8040 &&
      REG(0xd0)==0x1d3 && REG(0x180)==0x3001e0 && REG(0x194)==0x8f &&
      REG(0x228)==0xa0 && REG(0x240)==0xc320 && REG(0x300)==PARK &&
      REG(0x304)==0x258320 && REG(0x30c)==0x258320 &&
      REG(0x310)==PARK && !REG(0x314) && !REG(0x318) && REG(0x600)==16;
}
static int restore_and_check(void){
    if(WORD(0x1492ec)!=0x50000 || REG(0xd0)!=0x53 || REG(0x194) ||
       REG(0x180)!=0x300180 || REG(0x240)!=0x4320 || REG(0x304)!=0x2d0500 ||
       REG(0x314)!=0x2d8320 || REG(0x310)!=PARK || REG(0x300)!=PARK ||
       REG(0x018)!=0x8040 || REG(0x228)!=0xa0 || REG(0x30c)!=0x258320 ||
       REG(0x318) || REG(0x600)!=16)return 0;
    CALL2(0x98324,1,15); CALL1(0x983cc,1); CALL1(0x98790,1);
    SET_MODE(0x50004);
    CALL2(0x979b8,800,600); CALL2(0x97a30,800,600);
    CALL2(0x993d4,1,0); CALL1(0x99534,1); CALL1(0x9a570,3);
    CALL2(0x97c38,1,800); CALL2(0x97690,1,160);
    CLEAR_GEOMETRY();
    return normal_route();
}
