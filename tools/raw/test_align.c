#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../mods/align.h"
int main(int c,char**v){
  static unsigned char raw[1164848]; FILE*f=fopen(v[1],"rb"); if(fread(raw,1,sizeof raw,f)!=sizeof raw)return 1;
  const unsigned char *ref=raw+32;
  static unsigned short plane[720*1280]; static unsigned short row[1280],r1[1280];
  for(int y=0;y<720;y++)unpack_row(ref+y*1600,plane+y*1280);
  int shifts[][2]={{0,0},{6,-4},{-14,10},{30,22},{-50,-36},{80,-60},{12,8},{-2,2},{110,-90},{-118,4},{36,-36},{0,-20}};
  int n=sizeof shifts/sizeof shifts[0];
  unsigned char *rf=malloc(AF_W*AF_H),*rc=malloc(AC_W*AC_H),*cf=malloc(AF_W*AF_H),*cc=malloc(AC_W*AC_H),*rv=malloc(AV_W*AV_H),*cv=malloc(AV_W*AV_H);
  int dark=c>2?atoi(v[2]):1, noise=c>3?atoi(v[3]):8;
  static unsigned char fr[720*1600]; static unsigned short acc[720*1280]; memset(acc,0,sizeof acc);
  int dx=0,dy=0, errs=0; srand(1);
  for(int i=0;i<n;i++){
    int sx=shifts[i][0],sy=shifts[i][1];
    /* frame(p)=ref(p - s) + noise, then pack le10 */
    for(int y=0;y<720;y++){ for(int x=0;x<1280;x+=4){ unsigned q[4];
      for(int k=0;k<4;k++){int yy=y-sy,xx=x+k-sx; if(yy<0)yy=y&1; if(yy>719)yy=718+(y&1); if(xx<0)xx=(x+k)&1; if(xx>1279)xx=1278+((x+k)&1);
        int val=plane[yy*1280+xx]/dark+(rand()%(2*noise+1))-noise; q[k]=val<0?0:val>1023?1023:val;}
      unsigned char*p=fr+y*1600+x/4*5; p[0]=q[0]; p[1]=(q[0]>>8)|(q[1]<<2); p[2]=(q[1]>>6)|(q[2]<<4); p[3]=(q[2]>>4)|(q[3]<<6); p[4]=q[3]>>2;}}
    if(i==0){ build_thumbs(fr,rf,rc,rv,r1); dx=dy=0; }
    else { build_thumbs(fr,cf,cc,cv,r1); find_shift(rf,rc,rv,cf,cc,cv,&dx,&dy); }
    printf("true %4d %4d  found %4d %4d\n",sx,sy,2*dx,2*dy); if(2*dx!=sx||2*dy!=sy)errs++;
    accumulate(fr,acc,2*dx,2*dy,0,row);
  }
  FILE*o=fopen("acc.bin","wb");fwrite(acc,2,720*1280,o);fclose(o);
  printf("errors %d of %d\n",errs,n-1); return errs; }
