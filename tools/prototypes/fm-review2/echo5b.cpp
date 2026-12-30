// 第四版の 5b(DESIGN §3.14、§7): Next Note で再生中、Echo Time を過ぎたエコーの声だけが残っている時、
// 「鍵を押してから一度でも 0 でない出力が出た」後に、出力 0 が 8192 サンプル(ホスト)続いたら終わらせる。
// チップのレートで数える(ホスト 96 kHz なら 8192 サンプル = チップの 4733 回)。
#include "ymfm_opn.h"
#include <cstdio>
using namespace ymfm;
struct Sim { ymfm_interface intf; ym2203 chip{intf};
  Sim(){ chip.set_fidelity(OPN_FIDELITY_MIN); chip.reset(); }
  void w(int r,int d){ chip.write_address(r); chip.write_data(d); }
  int clock(){ ym2203::output_data o[3]; chip.generate(o,3); return o[0].data[0]; } };
// 戻り値: 終わらせた時刻(ms)。-1 は終わらない
static double run(int ar,int sr,int tl,bool needHeard,double fsHost,double seconds,double* firstMs){
  Sim s; const int SL[4]={0,8,4,12};
  s.w(0xB0,7); for(int o=0;o<4;o++){ int a=SL[o]; s.w(0x30+a,1); s.w(0x40+a,o==0?tl:127); s.w(0x50+a,ar); s.w(0x60+a,0); s.w(0x70+a,sr); s.w(0x80+a,0x07); s.w(0x90+a,0);} 
  s.w(0xA4,(4<<3)|(618>>8)); s.w(0xA0,618&255); s.w(0x28,0xF0);
  const double FS=55466.6667; long need=(long)(8192*FS/fsHost); long z=0; bool heard=false; *firstMs=-1;
  long echoPast=(long)(0.001*FS);   // 1 ms で離し、Echo Time 1 ms(すぐ過ぎる)とする
  for(long n=0;n<(long)(seconds*FS);n++){ int x=s.clock(); if(x!=0){ if(!heard)*firstMs=n*1000/FS; heard=true; z=0; } else z++;
    if(n>echoPast && z>=need && (heard||!needHeard)) return n*1000/FS; }
  return -1; }
int main(){ bool ok=true; double f;
  for(double fs: {44100.0,96000.0,192000.0}){
    double a=run(3,0,31,false,fs,3,&f), b=run(3,0,31,true,fs,3,&f);
    printf("%.0f Hz、AR 3、TL 31(最初の音が出るのは %.0f ms): 条件なしで切られた時刻 %.0f ms、条件つき %.0f(-1 = 切られない)\n",fs,f,a,b); ok&=(b<0);
    double c=run(31,10,31,true,fs,30,&f); printf("   減って消える音(AR 31、SR 10): 条件つきで終わった時刻 %.0f ms\n",c); ok&=(c>0);
  }
  double d=run(31,0,127,true,96000,3,&f); printf("TL 127(聞こえない音): %.0f(-1 = 終わらない。次の音か停止で終わる)\n",d);
  printf(ok?"全部 OK\n":"NG あり\n"); return !ok; }
