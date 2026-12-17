/* Test-only bridge to the instruction interpreter. */
typedef U (*Step)(U,U,U,const Request*);
static Step step;
void bind_step(Step f){step=f;}
#define WORD(a) step(0,a,4,0)
#define BYTE(a) step(0,a,1,0)
#define DEST(s) 0x400000
#define ISSUE(s) ((void)step(0x69fc4,0x230000,0,&(s)->req))
#define DONE() step(0x6a064,0,0,0)
#define SET_MODE(x) ((void)step(0x69fac,x,0,0))
#define CALL1(a,x) ((void)step(a,x,0,0))
#define CALL2(a,x,y) ((void)step(a,x,y,0))
#define CLEAR_GEOMETRY() CALL1(0x97a48,0)
#define DRAIN(p,n) 0
#define CACHE_STATUS() 0
#define BARRIER() ((void)0)
#define INVALIDATE(p,n) 0
int exclusive_capture_ready(void){return step(1,0,0,0)==1;}
int independent_idle(void){return step(2,0,0,0)==1;}
