/* Offline candidate. Caller must own this entire aligned region. */
#ifndef MOCK
#define DRAIN(p,n) ((int (*)(volatile B*,U))0x32808)(p,n)
#define INVALIDATE(p,n) ((int (*)(volatile B*,U))0x32898)(p,n)
#define BARRIER() ((void (*)(void))0x32610)()
#define CACHE_STATUS() (*(volatile U*)0xff000000u)
#endif
static int cache_region(volatile B *p,U n){
    return p && !((uintptr_t)p&31) && n==NEED && !(n&31);
}
static int dma_prepare(volatile B*p,U n){
    if(!cache_region(p,n))return 0;
    if(DRAIN(p,n)!=0 && (CACHE_STATUS()&4))return 0;
    BARRIER();
    return INVALIDATE(p,n)==0;
}
static int sync_cpu(volatile B*p,U n){
    return cache_region(p,n) && INVALIDATE(p,n)==0;
}
