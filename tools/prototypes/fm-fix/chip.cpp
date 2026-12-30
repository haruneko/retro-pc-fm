// 直した後の決まりの試作: チップの初期化(保存した状態を読み戻す)、鳴らし直しの待ち、F-Number の書き方、F の下限、EG の時間
#include "ymfm_opn.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <vector>
#include <new>
using namespace ymfm;
static long g_news=0; static bool g_count=false;
void* operator new(size_t n){ if(g_count) g_news++; void*p=malloc(n); if(!p) throw std::bad_alloc(); return p; }
void operator delete(void*p) noexcept { free(p); }
void operator delete(void*p, size_t) noexcept { free(p); }
static const int SL[4]={0,8,4,12};
struct Op{int ar,dr,sr,rr,sl,tl,ks,ml,dt,eg;};
static Op EP[4]={ {31,8,0,7,2,38,1,1,0,0}, {31,7,2,7,2,2,1,1,0,0}, {31,14,0,7,4,45,1,14,0,0}, {31,9,3,7,3,10,1,1,0,0} };
struct Chip { ymfm_interface intf; ym2203 chip{intf}; std::vector<uint8_t> fresh; long clocks=0;
  Chip(){ chip.set_fidelity(OPN_FIDELITY_MIN); chip.reset(); ymfm_saved_state s(fresh,true); chip.save_restore(s); }
  void restoreFresh(){ ymfm_saved_state s(fresh,false); chip.save_restore(s); }
  void w(int r,int d){ chip.write_address(r); chip.write_data(d); }
  int clock(){ ym2203::output_data o[3]; chip.generate(o,3); clocks++; return o[0].data[0]; }
  void tone(int ch,int alg,int fb,const Op*op){ w(0xB0+ch,(fb<<3)|alg);
    for(int o=0;o<4;o++){int a=SL[o]+ch; w(0x30+a,(op[o].dt<<4)|op[o].ml); w(0x40+a,op[o].tl); w(0x50+a,(op[o].ks<<6)|op[o].ar); w(0x60+a,op[o].dr); w(0x70+a,op[o].sr); w(0x80+a,(op[o].sl<<4)|op[o].rr); w(0x90+a,op[o].eg);} }
  void fnum(int ch,int block,int f){ w(0xA4+ch,(block<<3)|(f>>8)); w(0xA0+ch,f&255); }
};
static const int FN[12]={618,655,694,735,779,825,874,926,981,1040,1102,1167};
static double freqOf(Chip&c,int n){ // 上向きの 0 交差の数から周波数
  int prev=c.clock(), cnt=0; int first=-1,last=-1; for(int i=1;i<n;i++){int x=c.clock(); if(prev<0&&x>=0){cnt++; if(first<0)first=i; last=i;} prev=x;} 
  return cnt>1 ? (cnt-1)*55466.6667/(last-first) : 0; }
int main(){
  // 1. 無音からの鳴り始めが毎回同じか: reset() と、保存した状態の読み戻しを比べる
  for(int mode=0; mode<2; mode++){
    long maxdiff=0, ndiff=0; std::vector<int> ref;
    for(int trial=0; trial<4; trial++){
      static Chip* c=nullptr; if(trial==0){ delete c; c=new Chip; }
      else { // 前に trial ごとに違う長さだけ鳴らしてから無音にする
        if(mode==0) c->chip.reset(); else { g_count=true; long b=g_news; c->restoreFresh(); g_count=false; if(g_news!=b) printf("  読み戻しで確保 %ld 回\n",g_news-b); } }
      c->tone(0,4,5,EP); c->fnum(0,4,FN[0]); c->w(0x28,0xF0);
      std::vector<int> out; for(int i=0;i<30000;i++) out.push_back(c->clock());
      if(trial==0) ref=out; else for(int i=0;i<30000;i++){ long d=labs(out[i]-ref[i]); if(d){ndiff++; if(d>maxdiff)maxdiff=d;} }
      // 次の回のために、違う長さだけ鳴らして離し、無音まで進める
      for(int i=0;i<1000+trial*777;i++) c->clock(); c->w(0x28,0); int z=0; while(z<8192){ if(c->clock()==0)z++; else z=0; }
    }
    printf("1. %s: 初回と違うサンプル %ld 個(3 回 x 30000)、差の最大 %ld\n", mode==0?"reset()":"保存した状態の読み戻し", ndiff, maxdiff);
  }
  { Chip c; printf("   保存した状態の大きさ %zu バイト\n", c.fresh.size()); }
  // 2. 鳴らし直し: 「離すと書いた後にチップが 1 回以上進んだか」で待つ
  for(int gap=0; gap<=1; gap++){
    Chip c; c.tone(0,4,5,EP); c.fnum(0,4,FN[0]); c.w(0x28,0xF0); for(int i=0;i<40000;i++) c.clock();
    c.w(0x28,0x00); for(int i=0;i<gap;i++) c.clock(); c.w(0x28,0xF0);
    int pk=0; for(int i=0;i<3000;i++){int x=abs(c.clock()); if(x>pk)pk=x;} 
    printf("2. 離す -> チップ %d 回 -> 押す: 直後の山 %d (%s)\n",gap,pk, pk>9000?"鳴らし直し":"鳴らし直しにならない");
  }
  { // 前から離れている鍵は待たずに押せる
    Chip c; c.tone(0,4,5,EP); c.fnum(0,4,FN[0]); c.w(0x28,0x00); c.w(0x28,0xF0); int pk=0; for(int i=0;i<3000;i++){int x=abs(c.clock()); if(x>pk)pk=x;} printf("   ずっと離れていた鍵に 離す->押す(間なし): 山 %d\n",pk); }
  // 3. F-Number は上位と下位の組で書く
  { Op sine[4]={{31,0,0,15,0,0,0,1,0,0},{31,0,0,15,0,127,0,1,0,0},{31,0,0,15,0,127,0,1,0,0},{31,0,0,15,0,127,0,1,0,0}};
    for(int mode=0;mode<3;mode++){ Chip c; c.tone(0,7,0,sine); c.tone(1,7,0,sine); c.fnum(0,4,FN[0]); c.w(0x28,0xF0); for(int i=0;i<2000;i++)c.clock();
      if(mode==0){ c.fnum(0,5,FN[0]); }
      if(mode==1){ c.w(0xA4,(5<<3)|(FN[0]>>8)); }              // 上位だけ
      if(mode==2){ c.w(0xA5,(2<<3)|(FN[5]>>8)); c.w(0xA0,FN[0]&255); } // 別のチャンネルの上位の後に下位だけ
      printf("3. C4 -> C5 %s: %.1f Hz\n", mode==0?"上位と下位を両方":mode==1?"上位だけ":"ch2 の上位の後、ch1 の下位だけ", freqOf(c,20000)); } }
  // 4. F の下限: DT が負の時の回り込み
  { Op sine[4]={{31,0,0,15,0,0,0,1,7,0},{31,0,0,15,0,127,0,1,0,0},{31,0,0,15,0,127,0,1,0,0},{31,0,0,15,0,127,0,1,0,0}};
    int worst=-1;
    for(int dt=5;dt<=7;dt++) for(int block=0;block<8;block++) for(int f=0;f<=40;f++){ sine[0].dt=dt; Chip c; c.tone(0,7,0,sine); c.fnum(0,block,f); c.w(0x28,0xF0);
      double hz=freqOf(c,60000); double ideal=f*pow(2.0,block-1)*55466.6667/1048576; if(hz>ideal*2+50){ if(f>worst)worst=f; } }
    printf("4. DT 5-7、BLOCK 0-7、F 0-40: 高い音に回り込む F の最大 = %d\n",worst); }
  // 5. EG の時間(Simple の端を決める材料)。正弦 1 つ、BLOCK 4、KS 0 と 1
  { for(int ks=0;ks<=1;ks++){ printf("5. KS %d  AR: 山の 90%% まで[ms]:",ks);
      for(int ar: {12,10,8,6,5,4}){ Op s[4]={{ar,0,0,15,0,0,ks,1,0,0},{31,0,0,15,0,127,0,1,0,0},{31,0,0,15,0,127,0,1,0,0},{31,0,0,15,0,127,0,1,0,0}};
        Chip c; c.tone(0,7,0,s); c.fnum(0,4,FN[0]); c.w(0x28,0xF0); long n=0; while(n<55467L*30){ if(abs(c.clock())>=7358) break; n++; } printf(" AR%d=%.0f",ar,n*1000.0/55466.67); }
      printf("\n          RR: 離してから -48 dB まで[ms]:");
      for(int rr: {15,7,5,4,3,2,1}){ Op s[4]={{31,0,0,rr,0,0,ks,1,0,0},{31,0,0,15,0,127,0,1,0,0},{31,0,0,15,0,127,0,1,0,0},{31,0,0,15,0,127,0,1,0,0}};
        Chip c; c.tone(0,7,0,s); c.fnum(0,4,FN[0]); c.w(0x28,0xF0); for(int i=0;i<3000;i++)c.clock(); c.w(0x28,0); long n=0,last=0; while(n<55467L*120){ if(abs(c.clock())>=33) last=n; else if(n-last>600) break; n++; } printf(" RR%d=%.0f",rr,last*1000.0/55466.67); }
      printf("\n          DR: 押してから -48 dB まで[ms] (SL 15):");
      for(int dr: {31,28,24,20,16,12,8}){ Op s[4]={{31,dr,dr,15,15,0,ks,1,0,0},{31,0,0,15,0,127,0,1,0,0},{31,0,0,15,0,127,0,1,0,0},{31,0,0,15,0,127,0,1,0,0}};
        Chip c; c.tone(0,7,0,s); c.fnum(0,4,FN[0]); c.w(0x28,0xF0); long n=0,last=0; while(n<55467L*120){ if(abs(c.clock())>=33) last=n; else if(n-last>600) break; n++; } printf(" DR%d=%.0f",dr,last*1000.0/55466.67); }
      printf("\n"); } }
}
