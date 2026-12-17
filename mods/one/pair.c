/* Offline component. A caller must own the same card and exposure through close.
   No hook or boot entry. Existing file and partial file names are never reused. */
#include "capture.c"
typedef struct {
    Shot *shot;
    U generation;
    char jpg[21],raw[16];
    U used;
} Pair;
typedef struct {
    int (*create)(const char *);
    int (*write)(int,const volatile void *,int);
    int (*close)(int);
} IO;
static int exact_name(const volatile char *p,char *copy){
    static const char mask[]="C:\\DCIM\\PICT####.jpg";
    if(!p)return 0;
    for(U i=0;i<sizeof mask;i++){
        char a=p[i],m=mask[i];
        if(m=='#' ? (a<'0'||a>'9') : (a!=m && !(i>=17 && i<20 && a==m-32)))return 0;
        copy[i]=a;
    }
    return 1;
}
int bind_pair(Pair *p,Shot *s,U generation,const volatile char *jpg){
    if(!p||p->used||p->shot||!s||s->state!=VERIFIED||!generation||!exact_name(jpg,p->jpg))return 0;
    static const char name[]="C:\\PICT0000.R10";
    for(U i=0;i<sizeof name;i++)p->raw[i]=name[i];
    for(U i=0;i<4;i++)p->raw[7+i]=p->jpg[12+i];
    p->generation=generation;p->shot=s;
    return 1;
}
int save_pair(Pair *p,U generation,const volatile char *jpg,int jpeg_status,const IO *io){
    char check[21];
    if(!p||p->used||!p->shot||p->shot->state!=VERIFIED)return 0;
    p->used=1;
    Shot *s=p->shot;
    s->state=FAILED;
    if(jpeg_status||generation!=p->generation||!io||!io->create||!io->write||!io->close||!exact_name(jpg,check))return 0;
    for(U i=0;i<sizeof check;i++)if(check[i]!=p->jpg[i])return 0;
    int fd=io->create(p->raw);
    if(fd<0)return 0;
    int ok=1;
    /* Little-endian experimental container. Include all programmed rows. */
    U header[8]={0x30315243,1,1280,HEIGHT,EXTRA,ROW,p->generation,SIZE};
    if(io->write(fd,header,sizeof header)!=sizeof header)ok=0;
    U sum=2166136261u;
    for(U i=0;ok&&i<SIZE;i+=ROW*8){
        const volatile B *data=s->block+GUARD+i;
        for(U j=0;j<ROW*8;j++)sum=(sum^data[j])*16777619u;
        if(io->write(fd,data,ROW*8)!=ROW*8)ok=0;
    }
    U footer[4]={0x21444e45,sum,generation,SIZE};
    if(ok && io->write(fd,footer,sizeof footer)!=sizeof footer)ok=0;
    if(io->close(fd)!=0)ok=0;
    if(ok)s->state=SAVED;
    return ok;
}
#ifdef V008_OFFLINE
/* Mirror the locking and return convention of 0xe2e48, without its open-existing bit. */
static int create_new(const char *name){
    if(!name||WORD(0xde760)!=0xda8e5)return -1;
    ((void (*)(void))0xe331c)();
    int fd=((int (*)(const char*,int,int))0xe6988)(name,0x402,0);
    ((void (*)(void))0xe3344)();
    return ((int (*)(int))0xe2e30)((int16_t)fd);
}
const IO card_io={create_new,(int (*)(int,const volatile void*,int))0xe3130,(int (*)(int))0xe28e0};
#endif
