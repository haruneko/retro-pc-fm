// 第三版レビュー: (a) STORE で Slot Detune が消える時の音 (b) Mode 変更の余韻の $27 (c) 5b が遅い立ち上がりのエコーを殺すか
#include "ymfm_opn.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace ymfm;
static const int SL[4]={0,8,4,12};
struct Op{int ar,dr,sr,rr,sl,tl,ks,ml,dt,eg;};
struct C{ ymfm_interface i; ym2203 c{i}; C(){c.set_fidelity(OPN_FIDELITY_MIN);c.reset();}
 void w(int r,int d){c.write_address(r);c.write_data(d);} int clk(){ym2203::output_data o[3];c.generate(o,3);return o[0].data[0];}
 void tone(int ch,int alg,int fb,const Op*p){w(0xB0+ch,fb<<3|alg);for(int o=0;o<4;o++){int a=SL[o]+ch;w(0x30+a,p[o].dt<<4|p[o].ml);w(0x40+a,p[o].tl);w(0x50+a,p[o].ks<<6|p[o].ar);w(0x60+a,p[o].dr);w(0x70+a,p[o].sr);w(0x80+a,p[o].sl<<4|p[o].rr);w(0x90+a,p[o].eg);}}
 void f(int rh,int rl,int b,int fn){w(rh,b<<3|fn>>8);w(rl,fn&255);} };
static double hz(C&c,int n){int p=c.clk(),k=0,a=-1,b=-1;for(int i=1;i<n;i++){int x=c.clk();if(p<0&&x>=0){k++;if(a<0)a=i;b=i;}p=x;}return k>1?(k-1)*55466.6667/(b-a):0;}
int main(){
 Op s[4]={{31,0,0,4,0,127,0,1,0,0},{31,0,0,4,0,127,0,1,0,0},{31,0,0,4,0,127,0,1,0,0},{31,0,0,4,0,0,0,1,0,0}};
 for(int m=0;m<2;m++){ C c; c.tone(2,7,0,s); int sd=200; // OP4 に Slot Detune +200
  c.w(0x27,0x40); c.f(0xAD,0xA9,4,618);c.f(0xAE,0xAA,4,618);c.f(0xAC,0xA8,4,618);c.f(0xA6,0xA2,4,618+sd); c.w(0x28,0xF2); double a=hz(c,8000); c.w(0x28,2);
  if(m){c.w(0x27,0);c.f(0xA6,0xA2,4,618);} double b=hz(c,8000);
  printf("Slot DT +200, 鍵を離した余韻: 前 %.1f Hz -> 後 %.1f Hz (%s)\n",a,b,m?"Mode の変更/STORE で $27=0 にする字面":"cfgTrack に従う");}
 for(int ar=1;ar<=8;ar++) for(int tl:{0,20,40}){ Op q[4]={{ar,0,0,4,0,tl+11,0,1,0,0},s[1],s[1],s[1]}; q[0]=Op{ar,0,0,4,0,tl+11>127?127:tl+11,0,1,0,0};
  C c; c.tone(0,7,0,q); c.f(0xA4,0xA0,4,618); c.w(0x28,0xF0); int z=0,run=0; long first=-1; long lastnz=0,maxz=0; for(long i=0;i<55467L*40;i++){int x=c.clk(); if(x==0){run++;if(run>maxz)maxz=run;}else{if(first<0)first=i;run=0;}}
  if(tl==20||first>8192) printf("AR %d TL %d+11: 最初の 0 でない出力 %.0f ms、出力 0 の最長の連続 %ld サンプル (%s)\n",ar,tl,first/55.4667,maxz,maxz>=8192?"8192 以上":"-");}
}
